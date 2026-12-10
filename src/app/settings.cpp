#include "app/settings.h"
#include "app/chart_mode.h"
#include "app/display_time.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace bear {
namespace {
constexpr const char* ranges[] = {"1D", "1W", "3M", "1Y"};

int rangeIndex(const char* value) {
    for (int i = 0; i < 4; ++i) {
        if (value && std::strcmp(ranges[i], value) == 0) return i;
    }
    return -1;
}

bool flag(JsonObjectConst obj, const char* key, bool& value) {
    if (obj[key].isNull()) return true;
    if (!obj[key].is<bool>()) return false;
    value = obj[key].as<bool>();
    return true;
}

bool text(JsonObjectConst obj, const char* key, size_t max, std::string& value) {
    if (obj[key].isNull()) return true;
    JsonString source = obj[key].as<JsonString>();
    if (!source || source.size() > max || std::strlen(source.c_str()) != source.size()) return false;
    value.assign(source.c_str(), source.size());
    return true;
}

double luminance(uint32_t rgb) {
    const auto component = [](uint32_t value) {
        const double n = value / 255.0;
        return n <= .04045 ? n / 12.92 : std::pow((n + .055) / 1.055, 2.4);
    };
    return .2126 * component((rgb >> 16) & 255) +
           .7152 * component((rgb >> 8) & 255) + .0722 * component(rgb & 255);
}

bool color(JsonObjectConst obj, const char* key, uint32_t& value, bool contrast) {
    if (obj[key].isNull()) return true;
    const char* hex = obj[key].as<const char*>();
    if (!hex || std::strlen(hex) != 7 || *hex++ != '#') return false;
    uint32_t result = 0;
    for (size_t i = 0; i < 6; ++i) {
        const char next = hex[i];
        int digit = next >= '0' && next <= '9' ? next - '0' :
                    next >= 'A' && next <= 'F' ? next - 'A' + 10 :
                    next >= 'a' && next <= 'f' ? next - 'a' + 10 : -1;
        if (digit < 0) return false;
        result = result * 16 + static_cast<uint32_t>(digit);
    }
    if (contrast && (luminance(result) + .05) / (luminance(0x080B10) + .05) < 4.5)
        return false;
    value = result;
    return true;
}

bool charInSymbol(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '/';
}

bool validListing(const Listing& item) {
    if (item.symbol.empty() || item.symbol.size() > 16 ||
        !std::all_of(item.symbol.begin(), item.symbol.end(), charInSymbol)) return false;
    if (item.venue == "INDEXDB") return item.symbol == "DAX";
    if (item.venue == "XFRA") return item.symbol == "ABEC" || item.symbol == "AMZ";
    const auto separator = item.symbol.find('/');
    if (item.venue == "AGG") {
        return separator > 0 && separator < item.symbol.size() - 1 &&
               item.symbol.find('/', separator + 1) == std::string::npos;
    }
    return separator == std::string::npos &&
           (item.venue == "XNAS" || item.venue == "XNGS" || item.venue == "XNYS" ||
            item.venue == "XASE" || item.venue == "BATS" || item.venue == "ARCX");
}

bool readListing(JsonObjectConst data, Listing& item) {
    return text(data, "symbol", 16, item.symbol) && text(data, "venue", 8, item.venue)
        && validListing(item);
}

bool secret(JsonObjectConst obj, const char* entry, const char* clearEntry,
            size_t limit, std::string& value, bool replaceBlank) {
    bool clear = false;
    std::string incoming;
    if (!flag(obj, clearEntry, clear) || !text(obj, entry, limit, incoming)) return false;
    if (clear) value.clear();
    else if (!incoming.empty() || (replaceBlank && !obj[entry].isNull())) value = incoming;
    return true;
}
}  // namespace

Config defaultConfig() {
    Config result;
    result.watchlist = {{"AAPL", "XNGS"}, {"IBM", "XNYS"}, {"BTC/USD", "AGG"},
        {"ETH/USD", "AGG"}, {"DAX", "INDEXDB"}, {"ABEC", "XFRA"}, {"AMZ", "XFRA"}};
    return result;
}

const char* rangeName(int index) {
    return index >= 0 && index < 4 ? ranges[index] : ranges[0];
}

bool applySettings(JsonObjectConst patch, const Config& current, Config& output,
                   std::string& error, bool fromStorage) {
    const auto invalid = [&](const char* why) { error = why; return false; };
    if (patch.isNull()) return invalid("config_required");
    if (!patch["version"].isNull() && (!patch["version"].is<int>() || patch["version"].as<int>() != 1))
        return invalid("unsupported_version");
    Config next = current;
    if (!patch["watchlist"].isNull()) {
        const auto list = patch["watchlist"].as<JsonArrayConst>();
        if (list.isNull() || list.size() == 0 || list.size() > 12) return invalid("watchlist_size");
        next.watchlist.clear();
        for (JsonObjectConst row : list) {
            Listing item;
            if (!readListing(row, item)) return invalid("unverified_venue");
            if (std::find(next.watchlist.begin(), next.watchlist.end(), item) != next.watchlist.end())
                return invalid("duplicate_listing");
            next.watchlist.push_back(item);
        }
    }
    if (!patch["defaultRange"].isNull()) {
        next.defaultRange = rangeIndex(patch["defaultRange"].as<const char*>());
        if (next.defaultRange < 0) return invalid("invalid_range");
    }
    if (!text(patch, "palette", 10, next.palette) ||
        (next.palette != "classic" && next.palette != "alternate" && next.palette != "custom") ||
        !color(patch, "upColor", next.upColor, next.palette == "custom") ||
        !color(patch, "downColor", next.downColor, next.palette == "custom") ||
        (next.palette == "custom" && ((luminance(next.upColor) + .05) / (luminance(0x080B10) + .05) < 4.5 ||
                                      (luminance(next.downColor) + .05) / (luminance(0x080B10) + .05) < 4.5)))
        return invalid("invalid_palette");
    for (const char* name : {"fields", "alarm", "wifi", "credentials"}) {
        if (!patch[name].isNull() && !patch[name].is<JsonObjectConst>()) return invalid("invalid_section");
    }
    const auto fields = patch["fields"].as<JsonObjectConst>();
    if (!flag(fields, "absoluteChange", next.absoluteChange) || !flag(fields, "venue", next.venue) ||
        !flag(fields, "sparklines", next.sparklines)) return invalid("invalid_fields");
    const auto alarm = patch["alarm"].as<JsonObjectConst>();
    if (!flag(alarm, "enabled", next.alarmEnabled) || !flag(alarm, "sound", next.sound))
        return invalid("invalid_alarm");
    if (!alarm["thresholdPercent"].isNull()) {
        if (!alarm["thresholdPercent"].is<double>()) return invalid("invalid_threshold");
        next.threshold = alarm["thresholdPercent"].as<double>();
        if (!std::isfinite(next.threshold) || next.threshold < .1 || next.threshold > 50)
            return invalid("invalid_threshold");
    }
    if (!alarm["windowMinutes"].isNull()) {
        if (!alarm["windowMinutes"].is<unsigned>()) return invalid("invalid_window");
        next.windowMinutes = alarm["windowMinutes"].as<unsigned>();
        if (next.windowMinutes < 10 || next.windowMinutes > 60) return invalid("invalid_window");
    }
    if (!text(patch, "chartStyle", 8, next.chartStyle) ||
        (next.chartStyle != "line" && next.chartStyle != "candles"))
        return invalid("invalid_chart_style");
    if (!text(patch, "displayMode", 7, next.displayMode) ||
        (next.displayMode != "always" && next.displayMode != "upright"))
        return invalid("invalid_display_mode");
    if (!flag(patch, "shakeToWake", next.shakeToWake)) return invalid("invalid_shake_to_wake");
    if (!text(patch, "timeZone", 40, next.timeZone) || !validTimeZone(next.timeZone) ||
        !flag(patch, "autoTimeZone", next.autoTimeZone))
        return invalid("invalid_time_zone");

    const auto wifi = patch["wifi"].as<JsonObjectConst>();
    if (!text(wifi, "ssid", 32, next.ssid)) return invalid("invalid_ssid");
    if (next.ssid != current.ssid) next.password.clear();
    if (!secret(wifi, "password", "clearPassword", 64, next.password, fromStorage))
        return invalid("invalid_wifi_password");
    const auto keys = patch["credentials"].as<JsonObjectConst>();
    if (!secret(keys, "twelveData", "clearTwelveData", 128, next.twelveData, fromStorage) ||
        !secret(keys, "eodhd", "clearEodhd", 128, next.eodhd, fromStorage) ||
        !secret(keys, "alpacaKey", "clearAlpacaKey", 128, next.alpacaKey, fromStorage) ||
        !secret(keys, "alpacaSecret", "clearAlpacaSecret", 128, next.alpacaSecret, fromStorage))
        return invalid("invalid_provider_key");
    const auto safeKey = [](const std::string& key) {
        return std::all_of(key.begin(), key.end(), [](char c) {
            return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                   (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
        });
    };
    if (!safeKey(next.twelveData) || !safeKey(next.eodhd) ||
        !safeKey(next.alpacaKey) || !safeKey(next.alpacaSecret)) return invalid("invalid_provider_key");
    output = std::move(next);
    return true;
}

void encodeSettings(JsonObject target, const Config& config, bool includeSecrets) {
    target["version"] = 1;
    auto list = target["watchlist"].to<JsonArray>();
    for (const auto& item : config.watchlist) {
        auto row = list.add<JsonObject>();
        row["symbol"] = item.symbol;
        row["venue"] = item.venue;
    }
    target["defaultRange"] = rangeName(config.defaultRange);
    if (!includeSecrets) target["dailyChartOnly"] = kDailyChartOnly;
    target["chartStyle"] = config.chartStyle;
    target["displayMode"] = config.displayMode;
    target["shakeToWake"] = config.shakeToWake;
    target["timeZone"] = config.timeZone;
    target["autoTimeZone"] = config.autoTimeZone;
    target["palette"] = config.palette;
    char hex[10];
    std::snprintf(hex, sizeof(hex), "#%06lX", static_cast<unsigned long>(config.upColor) & 0xFFFFFFUL);
    target["upColor"] = std::string(hex);
    std::snprintf(hex, sizeof(hex), "#%06lX", static_cast<unsigned long>(config.downColor) & 0xFFFFFFUL);
    target["downColor"] = std::string(hex);
    auto fields = target["fields"].to<JsonObject>();
    fields["absoluteChange"] = config.absoluteChange;
    fields["venue"] = config.venue;
    fields["sparklines"] = config.sparklines;
    auto wifi = target["wifi"].to<JsonObject>();
    wifi["ssid"] = config.ssid;
    wifi["passwordSet"] = !config.password.empty();
    auto keys = target["credentials"].to<JsonObject>();
    keys["twelveDataSet"] = !config.twelveData.empty();
    keys["eodhdSet"] = !config.eodhd.empty();
    keys["alpacaKeySet"] = !config.alpacaKey.empty();
    keys["alpacaSecretSet"] = !config.alpacaSecret.empty();
    if (includeSecrets) {
        wifi["password"] = config.password;
        keys["twelveData"] = config.twelveData;
        keys["eodhd"] = config.eodhd;
        keys["alpacaKey"] = config.alpacaKey;
        keys["alpacaSecret"] = config.alpacaSecret;
    }
    auto alarm = target["alarm"].to<JsonObject>();
    alarm["enabled"] = config.alarmEnabled;
    alarm["thresholdPercent"] = config.threshold;
    alarm["windowMinutes"] = config.windowMinutes;
    alarm["sound"] = config.sound;
}

void encodeResume(JsonObject target, const Resume& resume) {
    target["ticker"] = resume.ticker;
    target["symbol"] = resume.selected.symbol;
    target["venue"] = resume.selected.venue;
    target["range"] = rangeName(resume.range);
}

bool decodeResume(JsonObjectConst data, Resume& resume) {
    Resume candidate;
    candidate.range = rangeIndex(data["range"].as<const char*>());
    if (candidate.range < 0 || !readListing(data, candidate.selected)
        || !flag(data, "ticker", candidate.ticker)) return false;
    resume = std::move(candidate);
    return true;
}
}  // namespace bear
