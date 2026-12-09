#include "market.h"

#include <ctime>

namespace bear {
namespace {

constexpr Timestamp kMinute = 60;
constexpr Timestamp kHour = 60 * kMinute;
constexpr Timestamp kDay = 24 * kHour;

enum class Market { Unknown, UsEquities, Frankfurt, Xetra };

struct CalendarOverride {
    Market market;
    int year;
    int month;
    int day;
    int closingHour;
};

// Exceptional dates from the January 2025 Nasdaq/NYSE closure and the 2025–2026
// Deutsche Börse final-session circulars. Hours are local to the venue.
constexpr CalendarOverride kCalendarOverrides[] = {
    {Market::UsEquities, 2025, 1, 9, 0},
    {Market::Frankfurt, 2025, 12, 30, 14},
    {Market::Xetra, 2025, 12, 30, 14},
    {Market::Frankfurt, 2026, 12, 30, 14},
    {Market::Xetra, 2026, 12, 30, 14},
};

struct Session {
    SessionState state = SessionState::Unknown;
    Timestamp opening = 0;
};

std::tm calendarTime(Timestamp time) {
    const std::time_t seconds = static_cast<std::time_t>(time);
    std::tm calendar{};
#ifdef _WIN32
    gmtime_s(&calendar, &seconds);
#else
    gmtime_r(&seconds, &calendar);
#endif
    return calendar;
}

bool isDate(const std::tm& calendar, int month, int day) {
    return calendar.tm_mon + 1 == month && calendar.tm_mday == day;
}

bool weekday(const std::tm& calendar) {
    return calendar.tm_wday >= 1 && calendar.tm_wday <= 5;
}

bool inNewYorkSummerTime(const std::tm& utc) {
    const int month = utc.tm_mon + 1;
    const int lastSunday = utc.tm_mday - utc.tm_wday;
    if (month == 3) {
        return lastSunday >= 8 && (utc.tm_wday != 0 || utc.tm_hour >= 7
                                  || lastSunday >= 15);
    }
    if (month == 11) {
        return lastSunday < 1 || (utc.tm_wday == 0 && lastSunday <= 7 && utc.tm_hour < 6);
    }
    return month > 3 && month < 11;
}

bool inEuropeanSummerTime(const std::tm& utc) {
    const int month = utc.tm_mon + 1;
    const int lastSunday = utc.tm_mday - utc.tm_wday;
    const bool afterChange = lastSunday >= 25 && (utc.tm_wday != 0 || utc.tm_hour >= 1);
    if (month == 3) return afterChange;
    if (month == 10) return !afterChange;
    return month > 3 && month < 10;
}

bool isEasterSunday(const std::tm& calendar) {
    // Gregorian computus (Meeus/Jones/Butcher).
    const int year = calendar.tm_year + 1900;
    const int goldenNumber = year % 19;
    const int century = year / 100;
    const int yearOfCentury = year % 100;
    const int corrections = (century - (century + 8) / 25 + 1) / 3;
    const int epact = (19 * goldenNumber + century - century / 4 - corrections + 15) % 30;
    const int weekdayOffset = (32 + 2 * (century % 4) + 2 * (yearOfCentury / 4)
                               - epact - yearOfCentury % 4) % 7;
    const int zodiac = (goldenNumber + 11 * epact + 22 * weekdayOffset) / 451;
    const int date = epact + weekdayOffset - 7 * zodiac + 114;
    return isDate(calendar, date / 31, date % 31 + 1);
}

bool observed(const std::tm& calendar, Timestamp local, int month, int day) {
    return isDate(calendar, month, day) ||
           (calendar.tm_wday == 5 && isDate(calendarTime(local + kDay), month, day)) ||
           (calendar.tm_wday == 1 && isDate(calendarTime(local - kDay), month, day));
}

bool nthWeekdayOfMonth(const std::tm& calendar, int month, int weekdayIndex, int n) {
    return calendar.tm_mon + 1 == month && calendar.tm_wday == weekdayIndex &&
           (calendar.tm_mday - 1) / 7 + 1 == n;
}

bool usHoliday(const std::tm& date, Timestamp local) {
    // NYSE Holidays & Trading Hours. Saturday New Year's Day is not observed early.
    return isDate(date, 1, 1) ||
           (date.tm_wday == 1 && isDate(date, 1, 2)) ||
           nthWeekdayOfMonth(date, 1, 1, 3) ||
           nthWeekdayOfMonth(date, 2, 1, 3) ||
           (date.tm_wday == 5 && isEasterSunday(calendarTime(local + 2 * kDay))) ||
           (date.tm_mon == 4 && date.tm_wday == 1 && date.tm_mday >= 25) ||
           (date.tm_year >= 122 && observed(date, local, 6, 19)) ||
           observed(date, local, 7, 4) ||
           nthWeekdayOfMonth(date, 9, 1, 1) ||
           nthWeekdayOfMonth(date, 11, 4, 4) ||
           observed(date, local, 12, 25);
}

bool germanMarketHoliday(const std::tm& date, Timestamp local) {
    // Deutsche Börse Xetra and Frankfurt Trading Calendar.
    return isDate(date, 1, 1) || isDate(date, 5, 1) || isDate(date, 12, 24) ||
           isDate(date, 12, 25) || isDate(date, 12, 26) || isDate(date, 12, 31) ||
           (date.tm_wday == 5 && isEasterSunday(calendarTime(local + 2 * kDay))) ||
           (date.tm_wday == 1 && isEasterSunday(calendarTime(local - kDay)));
}

bool frankfurtEarlyClose(const std::tm& date, Timestamp local) {
    return isDate(date, 10, 3) ||
           (date.tm_wday == 4 &&
            (isEasterSunday(calendarTime(local - 39 * kDay)) ||
             isEasterSunday(calendarTime(local - 60 * kDay)))) ||
           (date.tm_wday == 1 && isEasterSunday(calendarTime(local - 50 * kDay)));
}

Market marketFor(const std::string& venue) {
    if (venue == "XNGS" || venue == "XNMS" || venue == "XNCM" || venue == "XNAS" ||
        venue == "XNYS" || venue == "NASDAQ" || venue == "NYSE" ||
        venue == "NYSEARCA" || venue == "ARCX" || venue == "NYSEAMERICAN" ||
        venue == "XASE" || venue == "BATS" || venue == "BZX") {
        return Market::UsEquities;
    }
    if (venue == "XFRA" || venue == "FRA") return Market::Frankfurt;
    if (venue == "XETR" || venue == "ETR" || venue == "INDEXDB") return Market::Xetra;
    return Market::Unknown;
}

Session regularSession(const Instrument& asset, Timestamp now) {
    if (now <= 0 || asset.ticker.empty()) return {};
    if (asset.type == AssetType::Crypto) return {SessionState::AlwaysOpen, 1};

    const Market market = marketFor(asset.venue);
    if (market == Market::Unknown) return {};
    const std::tm utc = calendarTime(now);
    const Timestamp offset = market == Market::UsEquities
        ? (inNewYorkSummerTime(utc) ? -4 * kHour : -5 * kHour)
        : (inEuropeanSummerTime(utc) ? 2 * kHour : kHour);
    const Timestamp local = now + offset;
    const std::tm date = calendarTime(local);
    if (!weekday(date)) return {SessionState::Closed};

    Timestamp open = 0;
    Timestamp close = 0;
    if (market == Market::UsEquities) {
        if (usHoliday(date, local)) return {SessionState::Closed};
        open = 9 * kHour + 30 * kMinute;
        const bool early = isDate(date, 7, 3) || isDate(date, 12, 24) ||
                           nthWeekdayOfMonth(calendarTime(local - kDay), 11, 4, 4);
        close = (early ? 13 : 16) * kHour;
    } else {
        if (germanMarketHoliday(date, local)) return {SessionState::Closed};
        if (market == Market::Frankfurt) {
            open = 8 * kHour;
            close = (frankfurtEarlyClose(date, local) ? 20 : 22) * kHour;
        } else {
            open = 9 * kHour;
            close = 17 * kHour + 30 * kMinute;
        }
    }

    for (const auto& exception : kCalendarOverrides) {
        if (market == exception.market && date.tm_year + 1900 == exception.year &&
            isDate(date, exception.month, exception.day)) {
            close = exception.closingHour * kHour;
            break;
        }
    }
    const Timestamp localTime = date.tm_hour * kHour + date.tm_min * kMinute + date.tm_sec;
    if (localTime < open || localTime >= close) return {SessionState::Closed};
    return {SessionState::Open, now - localTime + open};
}

}  // namespace

SessionState marketSession(const Instrument& asset, Timestamp now) {
    return regularSession(asset, now).state;
}

SessionState marketSession(AssetId id, Timestamp now) {
    return marketSession(instrument(id), now);
}

Timestamp marketSessionId(const Instrument& asset, Timestamp now) {
    return regularSession(asset, now).opening;
}

Timestamp latestMarketSessionId(const Instrument& asset, Timestamp now) {
    const Session current = regularSession(asset, now);
    if (current.state != SessionState::Closed) return current.opening;

    constexpr Timestamp kProbeInterval = 30 * kMinute;
    const Timestamp start = now - now % kProbeInterval;
    const Timestamp end = start - 8 * kDay;
    for (Timestamp time = start; time > end && time > 0; time -= kProbeInterval) {
        const auto opening = marketSessionId(asset, time);
        if (opening != 0) return opening;
    }
    return 0;
}

Timestamp previousCloseDay(const Instrument& asset, Timestamp quoteTime) {
    const Timestamp quoteDay = quoteTime - quoteTime % kDay;
    if (asset.type == AssetType::Crypto) return quoteDay - kDay;

    // Supported equity venues have a previous trading session on an earlier UTC date.
    const Timestamp previousSession = latestMarketSessionId(asset, quoteDay - 1);
    return previousSession - previousSession % kDay;
}

bool eligibleForPolling(const Instrument& asset, Timestamp now) {
    return now > 0 && !asset.ticker.empty() && marketSession(asset, now) != SessionState::Closed;
}

bool eligibleForPolling(AssetId id, Timestamp now) {
    return eligibleForPolling(instrument(id), now);
}

}  // namespace bear
