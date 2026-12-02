#include "hw/setup.h"
#include "bear_companion_html.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
#include <cstring>

namespace bear::device {
namespace {
constexpr size_t kMaxRequest = 4096;
constexpr char kSerialPrefix[] = "@JSON ";
#ifdef BEAR_WATCH_QA
constexpr char kNamespace[] = "bearwatchqa";
#else
constexpr char kNamespace[] = "bearwatch";
#endif
WebServer server(80);
DNSServer dns;
Hotspot access;
const Config* settings = nullptr;
SettingsHandler updateSettings = nullptr;
QaHandler qaHandler = nullptr;
bool active = false;
bool isOnline = false;
bool isConfigured = false;
std::string line;
bool discardSerialLine = false;

void randomCode(char* out, size_t length) {
    constexpr char alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    for (size_t i = 0; i < length; ++i) out[i] = alphabet[esp_random() % (sizeof(alphabet) - 1)];
    out[length] = '\0';
}

bool authorized() {
    if (!active || server.client().localIP() != WiFi.softAPIP()) {
        server.send(403, "application/json", R"({"ok":false,"error":"ap_only"})");
        return false;
    }
    if (server.header("X-Setup-Token") != access.token) {
        server.send(401, "application/json", R"({"ok":false,"error":"invalid_setup_key"})");
        return false;
    }
    return true;
}

void respond(const char* command, JsonObjectConst body, JsonObject output) {
    output["ok"] = false;
    if (strcmp(command, "qa") == 0 && qaHandler) {
        if (!qaHandler(body, output)) { output["error"] = "invalid_qa_step"; return; }
    } else if (strcmp(command, "get_config") == 0) {
        encodeSettings(output["config"].to<JsonObject>(), *settings);
    } else if (strcmp(command, "get_status") == 0) {
        auto status = output["status"].to<JsonObject>();
        status["version"] = 1;
        status["mode"] = active ? "setup" : "watch";
        status["online"] = isOnline;
        status["configured"] = isConfigured;
    } else if (strcmp(command, "set_config") == 0) {
        std::string error;
        Config next;
        if (!applySettings(body["config"].as<JsonObjectConst>(), *settings, next, error) ||
            !updateSettings(std::move(next), error)) {
            output["error"] = error;
            return;
        }
        encodeSettings(output["config"].to<JsonObject>(), *settings);
    } else {
        output["error"] = "unknown_command";
        return;
    }
    output["ok"] = true;
}

void api(const char* command, bool write = false) {
    if (!authorized()) return;
    JsonDocument input;
    if (write) {
        const String body = server.arg("plain");
        if (body.length() > kMaxRequest) {
            server.send(413, "application/json", R"({"ok":false,"error":"request_too_large"})");
            return;
        }
        if (deserializeJson(input, body, DeserializationOption::NestingLimit(8))) {
            server.send(400, "application/json", R"({"ok":false,"error":"invalid_json"})");
            return;
        }
    }
    JsonDocument output;
    respond(command, input.as<JsonObjectConst>(), output.to<JsonObject>());
    String payload;
    serializeJson(output, payload);
    server.send(output["ok"].as<bool>() ? 200 : 400, "application/json", payload);
}

void processLine() {
    if (line.compare(0, sizeof(kSerialPrefix) - 1, kSerialPrefix) != 0) return;
    JsonDocument input, output;
    if (deserializeJson(input, line.c_str() + sizeof(kSerialPrefix) - 1,
                        DeserializationOption::NestingLimit(8))) return;
    auto result = output.to<JsonObject>();
    if (input["id"].is<int>()) result["id"] = input["id"].as<int>();
    respond(input["cmd"] | "", input.as<JsonObjectConst>(), result);
    std::string frame;
    serializeJson(output, frame);
    frame.insert(0, kSerialPrefix);
    frame.insert(0, 1, '\n');
    frame.push_back('\n');
    const auto* bytes = reinterpret_cast<const uint8_t*>(frame.data());
    size_t sent = 0;
    const auto started = millis();
    while (sent < frame.size() && millis() - started < 100) {
        const auto written = Serial.write(bytes + sent, frame.size() - sent);
        sent += written;
        if (!written) {
            if (Serial) Serial.flush();
            delay(1);
        }
    }
    if (Serial) Serial.flush();
}

bool readBlob(const char* key, JsonDocument& data) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, true)) return false;
    const auto size = prefs.getBytesLength(key);
    if (!size || size > kMaxRequest) return false;
    std::string bytes(size, '\0');
    return prefs.getBytes(key, bytes.data(), size) == size &&
        !deserializeJson(data, bytes, DeserializationOption::NestingLimit(8));
}

bool writeBlob(const char* key, const JsonDocument& data) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    std::string bytes;
    serializeJson(data, bytes);
    return bytes.size() <= kMaxRequest && prefs.putBytes(key, bytes.data(), bytes.size()) == bytes.size();
}
}  // namespace

void beginSetup(const Config* config, SettingsHandler handler, QaHandler qa) {
    qaHandler = qa;
    settings = config;
    updateSettings = handler;
    const char* headers[] = {"X-Setup-Token"};
    server.collectHeaders(headers, 1);
    server.on("/", HTTP_GET, [] {
        if (active && server.client().localIP() == WiFi.softAPIP())
            server.send_P(200, "text/html; charset=utf-8", kBearCompanionHtml);
        else server.send(403, "text/plain", "Setup hotspot only.");
    });
    server.on("/api/status", HTTP_GET, [] { api("get_status"); });
    server.on("/api/config", HTTP_GET, [] { api("get_config"); });
    server.on("/api/config", HTTP_POST, [] { api("set_config", true); });
    server.onNotFound([] {
        if (server.uri().startsWith("/api/")) server.send(404, "text/plain", "Unknown setup request");
        else {
            server.sendHeader("Location", "http://192.168.4.1/", true);
            server.send(302, "text/plain", "");
        }
    });
}

void serviceSetup(bool online, bool configured) {
    isOnline = online;
    isConfigured = configured;
    if (active) { dns.processNextRequest(); server.handleClient(); }
    for (int budget = 256; budget > 0 && Serial.available(); --budget) {
        const int next = Serial.read();
        if (next == '\n') {
            if (!discardSerialLine) processLine();
            line.clear();
            discardSerialLine = false;
        } else if (next != '\r' && !discardSerialLine) {
            if (line.size() < kMaxRequest) line.push_back(static_cast<char>(next));
            else { discardSerialLine = true; line.clear(); }
        }
    }
}

bool startHotspot() {
    if (active) return true;
    snprintf(access.ssid, sizeof(access.ssid), "BEAR-WATCH-%04X",
             static_cast<unsigned>(esp_random() & 0xffff));
    randomCode(access.password, 12);
    randomCode(access.token, 8);
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(access.ssid, access.password)) {
        WiFi.mode(WIFI_OFF);
        access = {};
        return false;
    }
    dns.start(53, "*", WiFi.softAPIP());
    server.begin();
    active = true;
    return true;
}

void stopHotspot() {
    if (!active) return;
    server.stop();
    dns.stop();
    WiFi.mode(WIFI_OFF);
    access = {};
    active = false;
}

bool hotspotActive() { return active; }
const Hotspot& hotspot() { return access; }

bool loadSettings(Config& config) {
    JsonDocument data;
    std::string error;
    return readBlob("config", data) && applySettings(data.as<JsonObjectConst>(), defaultConfig(), config, error, true);
}

bool saveSettings(const Config& config) {
    JsonDocument data;
    encodeSettings(data.to<JsonObject>(), config, true);
    return writeBlob("config", data);
}

bool loadResume(Resume& resume) {
    JsonDocument data;
    return readBlob("resume", data) && decodeResume(data.as<JsonObjectConst>(), resume);
}

bool saveResume(const Resume& resume) {
    JsonDocument data;
    encodeResume(data.to<JsonObject>(), resume);
    return writeBlob("resume", data);
}
}  // namespace bear::device
