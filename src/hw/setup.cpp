#include "hw/setup.h"
#include "hw/settings_storage.h"
#include "bear_companion_html.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <array>
#include <cstring>

namespace bear::device {
namespace {
constexpr size_t kMaxRequest = 4096;
constexpr size_t kMaxEvents = 16;
constexpr char kSerialPrefix[] = "@JSON ";
#ifdef BEAR_WATCH_QA
constexpr char kNamespace[] = "bearwatchqa";
#elif defined(BEAR_WATCH_LIVE_QA)
constexpr char kNamespace[] = "bearwatchlqa";
#else
constexpr char kNamespace[] = "bearwatch";
#endif
WebServer server(80);
DNSServer dns;
Hotspot access;
const Config* settings = nullptr;
SettingsHandler updateSettings = nullptr;
QaHandler qaHandler = nullptr;
DeviceTestHandler testHandler = nullptr;
DeviceDiagnostics deviceStatus;
struct LogEntry {
    uint32_t uptimeSeconds;
    DeviceEvent event;
};
// The application loop records and reads events. Only fixed labels enter this ring.
std::array<LogEntry, kMaxEvents> deviceLog = {};
size_t nextEvent = 0;
size_t eventCount = 0;
bool active = false;
bool isOnline = false;
bool isConfigured = false;
std::string line;
bool discardSerialLine = false;
storage::SettingsStorage settingsStorage;

uint32_t uptimeSeconds() { return static_cast<uint32_t>(esp_timer_get_time() / 1000000); }

const char* eventLabel(DeviceEvent event) {
    switch (event) {
        case DeviceEvent::Boot: return "Watch started";
        case DeviceEvent::HotspotStarted: return "Setup Wi-Fi started";
        case DeviceEvent::HotspotStopped: return "Setup Wi-Fi stopped";
        case DeviceEvent::HotspotFailed: return "Setup Wi-Fi could not start";
        case DeviceEvent::MarketOnline: return "Market connection became available";
        case DeviceEvent::MarketOffline: return "Market connection went offline";
        case DeviceEvent::SettingsSaved: return "Settings saved";
        case DeviceEvent::SettingsSaveFailed: return "Settings could not be saved";
        case DeviceEvent::SettingsLoadFailed: return "Saved settings could not be restored";
        case DeviceEvent::ResumeSaveFailed: return "Watch session could not be saved";
        case DeviceEvent::DisplayTest: return "Display test started";
        case DeviceEvent::HapticTest: return "Vibration test started";
        case DeviceEvent::SpeakerTest: return "Speaker test started";
    }
    return "Unknown event";
}

void writeLogs(JsonArray logs) {
    const size_t oldest = (nextEvent + kMaxEvents - eventCount) % kMaxEvents;
    for (size_t offset = 0; offset < eventCount; ++offset) {
        const auto& entry = deviceLog[(oldest + offset) % kMaxEvents];
        auto item = logs.add<JsonObject>();
        item["uptimeSeconds"] = entry.uptimeSeconds;
        item["event"] = eventLabel(entry.event);
    }
}

const char* runDeviceTest(JsonObjectConst body) {
    const char* name = body["name"] | "";
    DeviceTest test;
    DeviceEvent event;
    if (strcmp(name, "display") == 0) {
        test = DeviceTest::Display;
        event = DeviceEvent::DisplayTest;
    } else if (strcmp(name, "haptic") == 0) {
        test = DeviceTest::Haptic;
        event = DeviceEvent::HapticTest;
    } else if (strcmp(name, "speaker") == 0) {
        test = DeviceTest::Speaker;
        event = DeviceEvent::SpeakerTest;
    } else {
        return "invalid_test";
    }
    if (!testHandler) return "test_unavailable";
    switch (testHandler(test)) {
        case DeviceTestResult::Started:
            logDeviceEvent(event);
            return nullptr;
        case DeviceTestResult::Busy: return "test_busy";
        case DeviceTestResult::Unavailable: return "test_unavailable";
    }
    return "test_unavailable";
}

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
        status["firmware"] = kBearFirmwareVersion;
        status["mode"] = active ? "setup" : "watch";
        status["online"] = isOnline;
        status["configured"] = isConfigured;
        status["settingsRecoveryPending"] = settingsStorage.recoveryPending();
        status["deviceTools"] = true;
        status["deviceTests"] = testHandler != nullptr;
        status["uptimeSeconds"] = uptimeSeconds();
        status["heapFreeBytes"] = ESP.getFreeHeap();
        status["imuAvailable"] = deviceStatus.imuAvailable;
        if (deviceStatus.orientationKnown) status["upright"] = deviceStatus.upright;
        status["brightness"] = deviceStatus.brightness;
        status["shakeWakes"] = deviceStatus.shakeWakes;
        if (deviceStatus.batteryPercent >= 0 && deviceStatus.batteryPercent <= 100)
            status["batteryPercent"] = deviceStatus.batteryPercent;
        if (deviceStatus.feed) status["feed"] = deviceStatus.feed;
        status["quoteCount"] = deviceStatus.quoteCount;
        if (deviceStatus.latestQuoteUtc > 0) status["latestQuoteUtc"] = deviceStatus.latestQuoteUtc;
        const auto& startup = deviceStatus.startup;
        if (startup.elapsedMs) {
            auto opening = status["startup"].to<JsonObject>();
            opening["elapsedMs"] = startup.elapsedMs;
            opening["view"] = startup.ticker ? "ticker" : "chart";
            opening["chartLoaded"] = startup.chartLoaded;
            opening["quoteCount"] = startup.quoteCount;
            opening["visibleSparklines"] = startup.visibleSparklines;
            opening["pending"] = startup.pending;
        }
    } else if (strcmp(command, "get_logs") == 0) {
        writeLogs(output["logs"].to<JsonArray>());
    } else if (strcmp(command, "device_test") == 0) {
        if (const char* error = runDeviceTest(body)) {
            output["error"] = error;
            return;
        }
    } else if (strcmp(command, "set_config") == 0) {
        std::string error;
        Config next;
        if (!applySettings(body["config"].as<JsonObjectConst>(), *settings, next, error)) {
            output["error"] = error;
            return;
        }
        if (!updateSettings(std::move(next), error)) {
            logDeviceEvent(DeviceEvent::SettingsSaveFailed);
            output["error"] = error;
            return;
        }
        logDeviceEvent(DeviceEvent::SettingsSaved);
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
        if (!readSetupRequest(input, {body.c_str(), body.length()})) {
            server.send(400, "application/json", R"({"ok":false,"error":"invalid_json"})");
            return;
        }
    }
    JsonDocument output;
    respond(command, input.as<JsonObjectConst>(), output.to<JsonObject>());
    String payload;
    serializeJson(output, payload);
    server.sendHeader("Cache-Control", "no-store");
    server.send(output["ok"].as<bool>() ? 200 : 400, "application/json", payload);
}

void processLine() {
    if (line.compare(0, sizeof(kSerialPrefix) - 1, kSerialPrefix) != 0) return;
    JsonDocument input, output;
    if (!readSetupRequest(input, std::string_view(line).substr(sizeof(kSerialPrefix) - 1))) return;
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
    std::string bytes;
    return prefs.begin(kNamespace, true) && storage::readBytes(prefs, key, bytes) &&
        readSetupRequest(data, bytes);
}
}  // namespace

void beginSetup(const Config* config, SettingsHandler handler, QaHandler qa, DeviceTestHandler test) {
    qaHandler = qa;
    testHandler = test;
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
    server.on("/api/logs", HTTP_GET, [] { api("get_logs"); });
    server.on("/api/test", HTTP_POST, [] { api("device_test", true); });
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

void setDeviceDiagnostics(const DeviceDiagnostics& diagnostics) {
    deviceStatus = diagnostics;
    deviceStatus.feed = nullptr;
    if (!diagnostics.feed) return;
    for (const char* label : {"Coinbase spot", "Twelve Data", "EODHD", "Alpaca IEX", "Multiple feeds", "No live feed"}) {
        if (strcmp(diagnostics.feed, label) == 0) {
            deviceStatus.feed = label;
            return;
        }
    }
}

void logDeviceEvent(DeviceEvent event) {
    deviceLog[nextEvent] = {uptimeSeconds(), event};
    nextEvent = (nextEvent + 1) % kMaxEvents;
    if (eventCount < kMaxEvents) ++eventCount;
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
        } else if (!discardSerialLine) {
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
        logDeviceEvent(DeviceEvent::HotspotFailed);
        return false;
    }
    dns.start(53, "*", WiFi.softAPIP());
    server.begin();
    active = true;
    logDeviceEvent(DeviceEvent::HotspotStarted);
    return true;
}

void stopHotspot() {
    if (!active) return;
    server.stop();
    dns.stop();
    WiFi.mode(WIFI_OFF);
    access = {};
    active = false;
    logDeviceEvent(DeviceEvent::HotspotStopped);
}

bool hotspotActive() { return active; }
const Hotspot& hotspot() { return access; }

SettingsLoad loadSettings(Config& config) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return SettingsLoad::Failed;
    return settingsStorage.load(prefs, config);
}

bool saveSettings(const Config& config, bool allowRecovery) {
    Preferences prefs;
    return prefs.begin(kNamespace, false) && settingsStorage.save(prefs, config, allowRecovery);
}

bool loadResume(Resume& resume) {
    JsonDocument data;
    return readBlob("resume", data) && decodeResume(data.as<JsonObjectConst>(), resume);
}

bool saveResume(const Resume& resume) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    JsonDocument data;
    encodeResume(data.to<JsonObject>(), resume);
    return storage::writeBlob(prefs, "resume", data);
}
}  // namespace bear::device
