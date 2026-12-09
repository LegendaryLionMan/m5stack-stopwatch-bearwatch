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
enum class DeviceTest { Display, Haptic, Speaker };
enum class DeviceTestResult { Started, Busy, Unavailable };
using DeviceTestHandler = DeviceTestResult (*)(DeviceTest);
struct StartupDiagnostics {
    uint32_t elapsedMs = 0;
    bool ticker = false;
    bool chartLoaded = false;
    unsigned quoteCount = 0;
    unsigned visibleSparklines = 0;
    bool pending = false;
};
struct DeviceDiagnostics {
    int batteryPercent = -1;
    bool imuAvailable = false;
    bool orientationKnown = false;
    bool upright = false;
    uint8_t brightness = 0;
    uint32_t shakeWakes = 0;
    const char* feed = nullptr;
    unsigned quoteCount = 0;
    int64_t latestQuoteUtc = 0;
    StartupDiagnostics startup;
};
enum class DeviceEvent {
    Boot, HotspotStarted, HotspotStopped, HotspotFailed, MarketOnline, MarketOffline,
    SettingsSaved, SettingsSaveFailed, SettingsLoadFailed, ResumeSaveFailed,
    DisplayTest, HapticTest, SpeakerTest
};
void beginSetup(const Config* config, SettingsHandler handler, QaHandler qa = nullptr,
                DeviceTestHandler test = nullptr);
void setDeviceDiagnostics(const DeviceDiagnostics& diagnostics);
void logDeviceEvent(DeviceEvent event);
void serviceSetup(bool online, bool configured);
bool startHotspot();
void stopHotspot();
bool hotspotActive();
const Hotspot& hotspot();
enum class SettingsLoad { Missing, Loaded, Failed };
SettingsLoad loadSettings(Config& config);
bool saveSettings(const Config& config, bool allowRecovery = false);
bool loadResume(Resume& resume);
bool saveResume(const Resume& resume);
}  // namespace bear::device
