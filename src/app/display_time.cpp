#include "app/display_time.h"

namespace bear {
namespace {
enum class Summer { None, Europe, NorthAmerica };
struct Zone {
    std::string_view name;
    int minutes;
    const char* standard;
    const char* daylight;
    Summer summer = Summer::None;
};

constexpr Zone zones[] = {
    {"Etc/UTC", 0, "UTC", ""},
    {"Europe/Zurich", 60, "CET", "CEST", Summer::Europe},
    {"Europe/London", 0, "GMT", "BST", Summer::Europe},
    {"Europe/Athens", 120, "EET", "EEST", Summer::Europe},
    {"America/New_York", -300, "EST", "EDT", Summer::NorthAmerica},
    {"America/Chicago", -360, "CST", "CDT", Summer::NorthAmerica},
    {"America/Denver", -420, "MST", "MDT", Summer::NorthAmerica},
    {"America/Los_Angeles", -480, "PST", "PDT", Summer::NorthAmerica},
    {"America/Phoenix", -420, "MST", ""},
    {"America/Sao_Paulo", -180, "BRT", ""},
    {"Asia/Dubai", 240, "GST", ""},
    {"Asia/Kolkata", 330, "IST", ""},
    {"Asia/Singapore", 480, "SGT", ""},
    {"Asia/Tokyo", 540, "JST", ""},
    {"Australia/Brisbane", 600, "AEST", ""},
};

const Zone* lookup(std::string_view name) {
    for (const auto& zone : zones) if (zone.name == name) return &zone;
    return nullptr;
}

std::tm calendar(int64_t stamp) {
    const std::time_t time = static_cast<std::time_t>(stamp);
    std::tm result{};
#ifdef _WIN32
    gmtime_s(&result, &time);
#else
    gmtime_r(&time, &result);
#endif
    return result;
}

bool dst(int64_t utc, const Zone& zone) {
    if (zone.summer == Summer::None) return false;
    if (zone.summer == Summer::Europe) {
        const auto day = calendar(utc);
        const bool afterChange = day.tm_mday - day.tm_wday >= 25 &&
                                (day.tm_wday != 0 || day.tm_hour >= 1);
        if (day.tm_mon == 2) return afterChange;
        if (day.tm_mon == 9) return !afterChange;
        return day.tm_mon > 2 && day.tm_mon < 9;
    }
    const auto day = calendar(utc + zone.minutes * 60);
    const int latestSunday = day.tm_mday - day.tm_wday;
    if (day.tm_mon == 2)
        return latestSunday >= 8 && (day.tm_wday != 0 || day.tm_hour >= 2 || latestSunday >= 15);
    if (day.tm_mon == 10)
        return latestSunday < 1 || (day.tm_wday == 0 && latestSunday <= 7 && day.tm_hour < 1);
    return day.tm_mon > 2 && day.tm_mon < 10;
}

const Zone& selected(std::string_view name) {
    const auto* zone = lookup(name);
    return zone ? *zone : zones[0];
}
}

bool validTimeZone(std::string_view name) { return lookup(name) != nullptr; }

int displayOffset(int64_t utc, std::string_view name) {
    const auto& zone = selected(name);
    return zone.minutes * 60 + (dst(utc, zone) ? 3600 : 0);
}

std::tm displayCalendar(int64_t utc, std::string_view name) {
    return calendar(utc + displayOffset(utc, name));
}

std::string displayTime(int64_t utc, std::string_view name, const char* format, bool withZone) {
    if (utc <= 0) return {};
    const auto day = displayCalendar(utc, name);
    char buffer[32];
    if (!std::strftime(buffer, sizeof(buffer), format, &day)) return {};
    std::string result(buffer);
    if (withZone) {
        const auto& zone = selected(name);
        result += ' ';
        result += dst(utc, zone) ? zone.daylight : zone.standard;
    }
    return result;
}
}
