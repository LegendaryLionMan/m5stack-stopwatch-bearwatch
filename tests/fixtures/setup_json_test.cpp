#include "hw/setup_json.h"
#include "hw/settings_storage.h"
#include "hw/display_motion.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace {
void testRequestFraming() {
    using bear::device::readSetupRequest;
    JsonDocument request;
    const std::string body = R"({"id":9,"cmd":"set_config","config":{"watchlist":[{"symbol":"BTC/USD","venue":"AGG"}],"wifi":{"ssid":"Example {desk}"}}})";
    assert(readSetupRequest(request, "\t" + body + " \r\n"));
    assert(request["id"] == 9);
    assert(request["config"]["watchlist"][0]["symbol"] == "BTC/USD");
    assert(request["config"]["wifi"]["ssid"] == "Example {desk}");

    // The earlier parser accepted the first JSON document and ignored the suffix.
    assert(!deserializeJson(request, body + "diagnostic output"));
    assert(!readSetupRequest(request, body + "diagnostic output"));
    assert(!readSetupRequest(request, body + " {}"));
    assert(!readSetupRequest(request, body + std::string(1, '\0')));
    assert(!readSetupRequest(request, "{\"cmd\":\"get_\rstatus\"}"));
    assert(!readSetupRequest(request, "{\"config\":{\"wifi\":{\"ssid\":\"desk\twifi\"}}}"));
    assert(readSetupRequest(request, "\r{\"id\":9,\r\"cmd\":\"get_status\"}\r\n"));
    assert(readSetupRequest(request, R"({"note":"escaped \"quote\", slash \\, and \r"})"));
    assert(request["note"] == "escaped \"quote\", slash \\, and \r");
    assert(!readSetupRequest(request, body.substr(0, body.size() - 1)));
    assert(!readSetupRequest(request, "[{}]"));
    assert(!readSetupRequest(request, R"({"deep":[[[[[[[[[]]]]]]]]]})"));
    assert(readSetupRequest(request, R"({"name":"haptic"})"));
    assert(request["name"] == "haptic");
}

struct SettingsFixture {
    std::map<std::string, std::string> records;
    std::string rejectedWrite;

    bool isKey(const char* key) const { return records.count(key) != 0; }
    size_t getBytesLength(const char* key) const { return isKey(key) ? records.at(key).size() : 0; }
    size_t getBytes(const char* key, void* output, size_t size) const {
        if (!isKey(key) || size != records.at(key).size()) return 0;
        std::memcpy(output, records.at(key).data(), size);
        return size;
    }
    size_t putBytes(const char* key, const void* input, size_t size) {
        if (key == rejectedWrite) return 0;
        records[key].assign(static_cast<const char*>(input), size);
        return size;
    }
};

void testSettingsRecovery() {
    using bear::device::SettingsLoad;
    using namespace bear::device::storage;
    SettingsFixture store;
    SettingsStorage storage;
    auto config = bear::defaultConfig();
    assert(storage.load(store, config) == SettingsLoad::Missing);
    assert(!storage.recoveryPending());

    store.records[kConfigKey] = R"({"version":1,"palette":"alternate","wifi":{"ssid":"fixture","password":"fixture-password"}})";
    assert(storage.load(store, config) == SettingsLoad::Loaded);
    assert(config.palette == "alternate" && config.password == "fixture-password");
    assert(config.displayMode == "always" && !config.shakeToWake);
    config.chartStyle = "candles";
    config.displayMode = "upright";
    config.shakeToWake = true;
    assert(storage.save(store, config, false));
    assert(!store.isKey(kRecoveryKey));
    assert(storage.load(store, config) == SettingsLoad::Loaded && config.chartStyle == "candles");
    assert(config.displayMode == "upright" && config.shakeToWake);
    JsonDocument patch;
    std::string error;
    assert(!deserializeJson(patch, R"({"displayMode":"other"})"));
    assert(!bear::applySettings(patch.as<JsonObjectConst>(), config, config, error));
    assert(error == "invalid_display_mode");
    assert(!deserializeJson(patch, R"({"shakeToWake":"true"})"));
    assert(!bear::applySettings(patch.as<JsonObjectConst>(), config, config, error));
    assert(error == "invalid_shake_to_wake" && config.shakeToWake);

    const std::string original = R"({"version":2,"palette":"classic","wifi":{"ssid":"old-fixture"}})";
    store.records[kConfigKey] = original;
    auto replacement = bear::defaultConfig();
    replacement.palette = "alternate";
    assert(storage.load(store, replacement) == SettingsLoad::Failed && storage.recoveryPending());
    assert(replacement.palette == "alternate" && replacement.ssid.empty());
    assert(!storage.save(store, replacement, false));
    assert(store.records.at(kConfigKey) == original && !store.isKey(kRecoveryKey));
    store.rejectedWrite = kRecoveryKey;
    assert(!storage.save(store, replacement, true) && storage.recoveryPending());
    assert(store.records.at(kConfigKey) == original && !store.isKey(kRecoveryKey));
    store.rejectedWrite = kConfigKey;
    assert(!storage.save(store, replacement, true) && storage.recoveryPending());
    assert(store.records.at(kConfigKey) == original && store.records.at(kRecoveryKey) == original);

    store.rejectedWrite.clear();
    SettingsStorage rebooted;
    assert(rebooted.load(store, replacement) == SettingsLoad::Failed && rebooted.recoveryPending());
    assert(rebooted.save(store, replacement, true) && !rebooted.recoveryPending());
    assert(store.records.at(kRecoveryKey) == original);
    SettingsStorage restored;
    auto actual = bear::defaultConfig();
    assert(restored.load(store, actual) == SettingsLoad::Loaded && actual.palette == "alternate");

    for (const auto& invalid : {std::string("{"), std::string(), std::string(kMaxBlob + 1, 'a')}) {
        store.records[kConfigKey] = invalid;
        assert(restored.load(store, actual) == SettingsLoad::Failed && restored.recoveryPending());
        if (invalid.size() == 1) {
            assert(restored.save(store, actual, true));
            assert(store.records.at(kRecoveryKey) == invalid);
        } else {
            assert(!restored.save(store, actual, true) && restored.recoveryPending());
            assert(store.records.at(kConfigKey) == invalid);
        }
    }
}

void testDisplayMotion() {
    using namespace watch::hw;
    assert(displayBrightness(false, true, true, false) == kActiveBrightness);
    assert(displayBrightness(true, false, true, false) == kStandbyBrightness);
    assert(displayBrightness(true, true, false, false) == kStandbyBrightness);
    assert(displayBrightness(true, true, true, true) == kStandbyBrightness);
    assert(displayBrightness(true, true, true, false) == 0);

    UprightDetector orientation;
    orientation.sample(20, 0.05f, 1.f);
    orientation.sample(300, 0.03f, 1.f);
    assert(!orientation.known(300));
    orientation.sample(410, 0.05f, 1.f);
    assert(orientation.known(410) && orientation.upright());
    orientation.sample(600, 0.51f, 1.f);
    orientation.sample(1000, 0.51f, 1.f);
    assert(orientation.upright());
    orientation.sample(1100, 0.98f, 1.f);
    orientation.sample(1350, 1.8f, 2.f);
    orientation.sample(1510, 0.98f, 1.f);
    assert(orientation.upright());
    orientation.sample(1900, 0.98f, 1.f);
    assert(orientation.known(1900) && !orientation.upright() && !orientation.known(4000));
    orientation.sample(4010, -0.16f, 1.f);
    assert(!orientation.known(4010));
    orientation.sample(4390, -0.12f, 1.f);
    assert(orientation.known(4390) && orientation.upright());

    ShakeDetector shake;
    assert(!shake.sample(100, 1.5f));
    assert(!shake.sample(210, 1.6f));
    assert(!shake.sample(250, .2f));
    assert(shake.sample(280, -1.5f));
    assert(!shake.sample(300, 0));
    assert(!shake.sample(500, 1.7f));
    assert(!shake.sample(2100, 0));
    assert(!shake.sample(2150, 1.5f));
    assert(!shake.sample(2600, 0));
    assert(!shake.sample(2670, 1.5f));
}
}  // namespace

int main() {
    testRequestFraming();
    testSettingsRecovery();
    testDisplayMotion();
    std::puts("Setup JSON framing, settings recovery, and display motion passed.");
}
