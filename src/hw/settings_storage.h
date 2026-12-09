#pragma once

#include "hw/setup.h"
#include "hw/setup_json.h"

namespace bear::device {
namespace storage {
constexpr size_t kMaxBlob = 4096;
constexpr char kConfigKey[] = "config";
constexpr char kRecoveryKey[] = "config_recovery";

template <typename Store>
bool readBytes(Store& store, const char* key, std::string& bytes) {
    const auto size = store.getBytesLength(key);
    if (!size || size > kMaxBlob) return false;
    bytes.resize(size);
    return store.getBytes(key, bytes.data(), size) == size;
}

template <typename Store>
bool writeBlob(Store& store, const char* key, const JsonDocument& data) {
    std::string bytes;
    serializeJson(data, bytes);
    return bytes.size() <= kMaxBlob && store.putBytes(key, bytes.data(), bytes.size()) == bytes.size();
}

class SettingsStorage {
public:
    bool recoveryPending() const { return recoveryPending_; }

    template <typename Store>
    SettingsLoad load(Store& store, Config& config) {
        if (!store.isKey(kConfigKey)) {
            recoveryPending_ = false;
            return SettingsLoad::Missing;
        }
        JsonDocument doc;
        std::string bytes;
        std::string error;
        recoveryPending_ = !readBytes(store, kConfigKey, bytes) || !readSetupRequest(doc, bytes) ||
            !applySettings(doc.as<JsonObjectConst>(), defaultConfig(), config, error, true);
        return recoveryPending_ ? SettingsLoad::Failed : SettingsLoad::Loaded;
    }

    template <typename Store>
    bool save(Store& store, const Config& config, bool allowRecovery) {
        if (recoveryPending_) {
            if (!allowRecovery) return false;
            std::string original;
            if (!readBytes(store, kConfigKey, original) ||
                store.putBytes(kRecoveryKey, original.data(), original.size()) != original.size()) return false;
        }
        JsonDocument doc;
        encodeSettings(doc.to<JsonObject>(), config, true);
        if (!writeBlob(store, kConfigKey, doc)) return false;
        recoveryPending_ = false;
        return true;
    }

private:
    bool recoveryPending_ = false;
};
}  // namespace storage
}  // namespace bear::device
