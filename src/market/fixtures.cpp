#include "fixtures.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace bear::fixtures {
namespace {

constexpr Timestamp kMinute = 60;
constexpr Timestamp kHour = 60 * kMinute;
constexpr Timestamp kDay = 24 * kHour;
constexpr std::array<double, 7> kReferencePrices{225, 250, 67450, 3530, 23300, 173, 194};

bool isFixture(AssetId id) {
    return static_cast<std::size_t>(id) < kReferencePrices.size();
}

Timestamp latestQuoteTime(AssetId id, Timestamp now) {
    if (marketSession(id, now) != SessionState::Closed) return now;
    // The fixture venues open and close on half-hour boundaries.
    const Timestamp end = now - now % (30 * kMinute);
    for (Timestamp time = end; time > 0 && time > end - 7 * kDay; time -= 30 * kMinute) {
        if (marketSession(id, time) == SessionState::Open) return time + 25 * kMinute;
    }
    return 0;
}

double priceAt(AssetId id, Timestamp time) {
    constexpr double kTau = 6.283185307179586;
    const auto offset = static_cast<std::size_t>(id);
    const double phase = static_cast<double>(offset);
    const auto wave = [time](Timestamp period) {
        return kTau * static_cast<double>(time % period) / static_cast<double>(period);
    };
    const double units = 1 + 0.095 * std::sin(wave(261 * kDay) + phase) +
                         0.034 * std::sin(wave(41 * kDay) + phase * 2) +
                         0.014 * std::sin(wave(121 * kHour) + phase) +
                         0.006 * std::sin(wave(19 * kHour) + phase) +
                         0.0019 * std::sin(wave(47 * kMinute) + phase) +
                         0.0008 * std::sin(wave(17 * kMinute) + phase * 2);
    return kReferencePrices[offset] * units;
}

Candle candleAt(AssetId id, Timestamp time, Timestamp step) {
    const double open = priceAt(id, time - step);
    const double close = priceAt(id, time);
    const double padding = (open + close) * 0.0005;
    return {time, open, std::max(open, close) + padding, std::min(open, close) - padding, close};
}

}  // namespace

Quote quote(AssetId id, Timestamp now) {
    if (!isFixture(id) || now <= 0) return {};
    Quote result;
    result.session = marketSession(id, now);
    result.timestamp = latestQuoteTime(id, now);
    if (result.timestamp <= 0) return {};
    result.price = priceAt(id, result.timestamp);
    result.sessionId = marketSessionId(instrument(id), result.timestamp);
    const Timestamp priorClose = result.session == SessionState::AlwaysOpen
        ? (now - now % kDay) - 1
        : latestQuoteTime(id, result.sessionId - 1);
    if (priorClose > 0) {
        result.hasPreviousClose = true;
        result.previousClose = priceAt(id, priorClose);
        result.hasDailyChange = true;
        result.dailyChangePercent = 100 * (result.price / result.previousClose - 1);
    }
    return result;
}

CandleSeries history(AssetId id, HistoryRange range, Timestamp now) {
    if (!isFixture(id) || now <= 0) return {};
    const Timestamp end = latestQuoteTime(id, now);
    if (end <= 0) return {};

    const bool crypto = instrument(id).type == AssetType::Crypto;
    Timestamp step = 0;
    Timestamp start = 0;
    switch (range) {
    case HistoryRange::Day:
        step = (crypto ? 15 : 5) * kMinute;
        start = crypto ? end - kDay : marketSessionId(instrument(id), end);
        break;
    case HistoryRange::Week:
        step = crypto ? 2 * kHour : kHour;
        start = end - 7 * kDay;
        break;
    case HistoryRange::ThreeMonths:
        step = kDay;
        start = end - 91 * kDay;
        break;
    case HistoryRange::Year:
        step = 2 * kDay;
        start = end - 364 * kDay;
        break;
    case HistoryRange::Count:
        return {};
    }

    CandleSeries candles;
    candles.reserve(static_cast<std::size_t>((end - start) / step) + 2);
    if (!crypto && step >= kDay) {
        const Timestamp today = end - end % kDay;
        for (Timestamp date = start - start % kDay; date < today; date += step) {
            const Timestamp close = latestQuoteTime(id, date + kDay - 1);
            if (close >= date && close > 0) candles.push_back(candleAt(id, close, step));
        }
        candles.push_back(candleAt(id, end, step));
        return candles;
    }
    for (Timestamp time = start; time <= end; time += step) {
        if (time <= 0) continue;
        if (crypto || marketSession(id, time) == SessionState::Open) {
            candles.push_back(candleAt(id, time, step));
        }
    }
    if (candles.empty() || candles.back().time < end) candles.push_back(candleAt(id, end, step));
    return candles;
}

}  // namespace bear::fixtures
