#pragma once

#include "market/market.h"

#include <ctime>
#include <string_view>

namespace bear::device::coinbase {

// Coinbase Exchange reports its last trade as an ISO 8601 UTC timestamp, including subsecond precision.
// The firmware runs in UTC and the market model tracks whole seconds.
inline Timestamp tradeTime(std::string_view text) {
    if (text.size() < 20 || text[4] != '-' || text[7] != '-' ||
        text[10] != 'T' || text[13] != ':' || text[16] != ':' ||
        text.back() != 'Z') return 0;
    if (text.size() > 20) {
        if (text.size() == 21 || text[19] != '.') return 0;
        for (const char digit : text.substr(20, text.size() - 21))
            if (digit < '0' || digit > '9') return 0;
    }

    const auto digits = [text](std::size_t offset, std::size_t count) {
        int value = 0;
        for (const char digit : text.substr(offset, count)) {
            if (digit < '0' || digit > '9') return -1;
            value = value * 10 + (digit - '0');
        }
        return value;
    };

    std::tm trade{};
    trade.tm_year = digits(0, 4) - 1900;
    trade.tm_mon = digits(5, 2) - 1;
    trade.tm_mday = digits(8, 2);
    trade.tm_hour = digits(11, 2);
    trade.tm_min = digits(14, 2);
    trade.tm_sec = digits(17, 2);
    if (trade.tm_year < 70 || trade.tm_mon < 0 || trade.tm_mday < 1 ||
        trade.tm_hour < 0 || trade.tm_min < 0 || trade.tm_sec < 0) return 0;

    const auto expected = trade;
    const auto utc = std::mktime(&trade);
    if (expected.tm_year != trade.tm_year || expected.tm_mon != trade.tm_mon ||
        expected.tm_mday != trade.tm_mday || expected.tm_hour != trade.tm_hour ||
        expected.tm_min != trade.tm_min || expected.tm_sec != trade.tm_sec) return 0;
    return utc > 0 ? static_cast<Timestamp>(utc) : 0;
}

}  // namespace bear::device::coinbase
