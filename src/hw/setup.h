#pragma once

#include "app/settings.h"
#include <cstdint>

namespace bear::device {
struct Hotspot {
    char ssid[24] = {};
    char password[16] = {};
    char token[12] = {};
};
using SettingsHandler = bool (*)(Config, std::string& error);
using QaHandler = bool (*)(JsonObjectConst, JsonObject);
void beginSetup(const Config* config, SettingsHandler handler, QaHandler qa = nullptr);
void serviceSetup(bool online, bool configured);
bool startHotspot();
void stopHotspot();
bool hotspotActive();
const Hotspot& hotspot();
bool loadSettings(Config& config);
bool saveSettings(const Config& config);
bool loadResume(Resume& resume);
bool saveResume(const Resume& resume);
}  // namespace bear::device
