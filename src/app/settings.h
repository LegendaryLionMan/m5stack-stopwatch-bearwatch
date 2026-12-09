#pragma once

#include "app/appearance.h"

#include <ArduinoJson.h>
#include <cstdint>
#include <string>
#include <vector>

namespace bear {
struct Listing {
    std::string symbol;
    std::string venue;
    bool operator==(const Listing& other) const {
        return symbol == other.symbol && venue == other.venue;
    }
};
struct Config {
    std::vector<Listing> watchlist;
    int defaultRange = 0;
    std::string chartStyle = "line";
    std::string displayMode = "always";
    bool shakeToWake = false;
    std::string timeZone = "Etc/UTC";
    bool autoTimeZone = false;
    std::string palette = "classic";
    uint32_t upColor = kGainColor;
    uint32_t downColor = kLossColor;
    bool absoluteChange = false;
    bool venue = true;
    bool sparklines = true;
    bool alarmEnabled = true;
    double threshold = 3;
    unsigned windowMinutes = 15;
    bool sound = false;
    std::string ssid;
    std::string password;
    std::string twelveData;
    std::string eodhd;
    std::string alpacaKey;
    std::string alpacaSecret;
};
struct Resume {
    bool ticker = false;
    Listing selected;
    int range = 0;
};

Config defaultConfig();
const char* rangeName(int index);
bool applySettings(JsonObjectConst patch, const Config& current, Config& output,
                   std::string& error, bool fromStorage = false);
void encodeSettings(JsonObject target, const Config& config, bool includeSecrets = false);
void encodeResume(JsonObject target, const Resume& resume);
bool decodeResume(JsonObjectConst data, Resume& resume);
}  // namespace bear
