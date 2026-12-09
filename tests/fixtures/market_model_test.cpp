#include "hw/provider_time.h"
#include "hw/twelve_quote.h"
#include "market/fixtures.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <utility>

namespace {

using namespace bear;

constexpr Timestamp kOpen = 1796223600;  // Wed Dec 2, 2026, 15:00 UTC.
constexpr AssetId kBitcoin = AssetId::BtcUsd;
constexpr AssetId kEther = AssetId::EthUsd;

Quote sample(double price, Timestamp time, Timestamp session = 1) {
    return {price, 0, time, SessionState::AlwaysOpen, session, false};
}

std::optional<AlarmEvent> poll(MarketModel& model, AssetId id, double price, Timestamp time,
                               Timestamp age = 0, Timestamp session = 1) {
    model.beginCycle(time);
    assert(model.acceptQuote(id, sample(price, time - age, session), time));
    return model.finishCycle();
}

void scheduleAndVenues() {
    PollSchedule cadence;
    assert(!cadence.takeDue(0));
    assert(cadence.takeDue(kOpen));
    assert(!cadence.takeDue(kOpen + 299));
    assert(cadence.takeDue(kOpen + 300));
    assert(cadence.takeDue(kOpen + 1207));
    assert(cadence.nextDue() == kOpen + 1500);
    assert(!cadence.takeDue(kOpen + 1207));

    assert(instrument(AssetId::Abec).isin == "US02079K1079");
    assert(instrument(AssetId::Abec).venue == "XFRA");
    assert(instrument(AssetId::Amz).isin == "US0231351067");
    assert(instrument(AssetId::Dax).isin == "DE0008469008");
    assert(!eligibleForPolling(AssetId::Aapl, 1796221740));  // Dec 2, 14:29 UTC.
    assert(eligibleForPolling(AssetId::Aapl, 1796221800));   // Dec 2, 14:30 UTC.
    assert(!eligibleForPolling(AssetId::Aapl, 1783344540));  // Jul 6, 13:29 UTC.
    assert(eligibleForPolling(AssetId::Aapl, 1783344600));   // Jul 6, 13:30 UTC.
    assert(eligibleForPolling(AssetId::Ibm, 1795802340));    // Nov 27, 17:59 UTC.
    assert(!eligibleForPolling(AssetId::Ibm, 1795802400));   // Black Friday early close.
    assert(!eligibleForPolling(AssetId::Dax, 1775228400));   // Good Friday.
    assert(eligibleForPolling(AssetId::Dax, 1796228940));    // Dec 2, 16:29 UTC.
    assert(!eligibleForPolling(AssetId::Dax, 1796229000));   // Dec 2, 16:30 UTC.
    assert(eligibleForPolling(AssetId::Abec, 1796245140));   // Dec 2, 20:59 UTC.
    assert(!eligibleForPolling(AssetId::Abec, 1796245200));   // Dec 2, 21:00 UTC.
    assert(eligibleForPolling(AssetId::BtcUsd, 1796482800));  // Saturday.
    assert(latestMarketSessionId(instrument(AssetId::Aapl), kOpen - 31 * 60) == 1796135400);
    assert(eligibleForPolling(AssetId::Amz, 1798635540));  // Dec 30, 12:59 UTC.
    assert(!eligibleForPolling(AssetId::Amz, 1798635600)); // Frankfurt final-session close.
    assert(!eligibleForPolling(AssetId::Ibm, 1736434800)); // Jan 9, 2025 US mourning closure.
}

void quoteAndHistoryCache() {
    MarketModel model;
    Quote quote = sample(110, kOpen);
    quote.previousClose = 100;
    quote.hasPreviousClose = true;
    assert(model.acceptQuote(kBitcoin, quote, kOpen));
    assert(model.state(kBitcoin).quote->hasDailyChange);
    assert(model.state(kBitcoin).quote->dailyChangePercent == 10);
    assert(model.quoteState(kBitcoin, kOpen + 599) == QuoteState::Fresh);
    assert(model.quoteState(kBitcoin, kOpen + 600) == QuoteState::Stale);
    assert(!model.acceptQuote(kBitcoin, sample(120, kOpen + 20), kOpen + 19));
    assert(model.state(kBitcoin).quote->price == 110);
    assert(model.quoteState(kBitcoin, kOpen) == QuoteState::Failed);

    auto imported = model.instrument(kBitcoin);
    imported.feed = FeedType::Delayed;
    model.setInstrument(kBitcoin, imported);
    assert(model.acceptQuote(kBitcoin, quote, kOpen));
    assert(model.quoteState(kBitcoin, kOpen) == QuoteState::Delayed);
    assert(!poll(model, kBitcoin, 150, kOpen + 300));

    const Candle older{kOpen - 60, 100, 105, 99, 101};
    const Candle younger{kOpen, 101, 108, 99, 103};
    const Candle invalid{kOpen + 60, 100, 95, 99, 105};
    assert(model.setHistory(kBitcoin, HistoryRange::Day, {younger, invalid, older, younger}, kOpen));
    const auto& history = model.history(kBitcoin, HistoryRange::Day);
    assert(history.size() == 2 && history.front().time == older.time && history.back().time == younger.time);
    assert(!model.setHistory(kBitcoin, HistoryRange::Day, {invalid}, kOpen + 60));
    assert(model.historyState(kBitcoin, HistoryRange::Day).lastRequestFailed && history.size() == 2);

    imported.ticker = "LTC/USD";
    imported.identity.clear();
    model.setInstrument(kBitcoin, imported);
    assert(!model.state(kBitcoin).quote && history.empty());
}

void alarmExtremesAndCooldown() {
    MarketModel model;
    assert(!poll(model, kBitcoin, 100, kOpen));
    assert(!poll(model, kBitcoin, 102.9, kOpen + 300));
    assert(!poll(model, kBitcoin, 101.5, kOpen + 600));
    const auto fall = poll(model, kBitcoin, 98.9, kOpen + 900);
    assert(fall && fall->fromTime == kOpen + 300 && fall->toTime == kOpen + 900);
    assert(fall->fromPrice == 102.9 && fall->toPrice == 98.9 && fall->changePercent < -3.8);
    assert(!poll(model, kBitcoin, 115, kOpen + 1200));
    assert(!poll(model, kBitcoin, 115, kOpen + 1500));
    const auto rise = poll(model, kBitcoin, 120, kOpen + 1800);
    assert(rise && rise->changePercent > 21);

    MarketModel cycle;
    cycle.beginCycle(kOpen);
    assert(cycle.acceptQuote(kBitcoin, sample(100, kOpen), kOpen));
    assert(cycle.acceptQuote(kEther, sample(100, kOpen), kOpen));
    assert(!cycle.finishCycle());
    cycle.beginCycle(kOpen + 300);
    assert(cycle.acceptQuote(kEther, sample(96, kOpen + 300), kOpen + 300));
    assert(cycle.acceptQuote(kBitcoin, sample(104, kOpen + 300), kOpen + 300));
    const auto tie = cycle.finishCycle();
    assert(tie && tie->asset == kBitcoin);
    assert(!cycle.finishCycle());
}

void dailyCloseFallback() {
    MarketModel model;
    constexpr Timestamp day = 24 * 60 * 60;
    const Timestamp today = kOpen - kOpen % day;
    Quote price{108, 0, kOpen};
    assert(model.acceptQuote(AssetId::Aapl, price, kOpen));
    assert(!model.state(AssetId::Aapl).quote->hasPreviousClose);
    assert(model.setHistory(AssetId::Aapl, HistoryRange::Year,
                            {{today - 2 * day, 80, 80, 80, 80}, {today, 106, 108, 105, 108}}, kOpen));
    assert(!model.state(AssetId::Aapl).quote->hasDailyChange);
    assert(model.setHistory(AssetId::Aapl, HistoryRange::ThreeMonths,
                            {{today - day, 98, 102, 98, 100}}, kOpen));
    assert(model.state(AssetId::Aapl).quote->previousClose == 100);
    assert(model.state(AssetId::Aapl).quote->dailyChangePercent == 8);

    const Timestamp blackFriday = 1795802340;
    const Timestamp thanksgiving = blackFriday - blackFriday % day - day;
    price.timestamp = blackFriday;
    assert(model.setHistory(AssetId::Ibm, HistoryRange::Year,
                            {{thanksgiving - day, 90, 100, 90, 100}}, blackFriday));
    assert(model.acceptQuote(AssetId::Ibm, price, blackFriday));
    assert(model.state(AssetId::Ibm).quote->previousClose == 100);

    std::vector<Candle> days;
    for (int age = 365; age >= 0; --age) {
        const double close = 100 + age;
        days.push_back({today - age * day, close, close, close, close});
    }
    assert(model.setHistory(kBitcoin, HistoryRange::Year, std::move(days), kOpen));
    assert(model.acceptQuote(kBitcoin, sample(100, kOpen), kOpen));
    assert(model.state(kBitcoin).quote->previousClose == 101);
    assert(model.history(kBitcoin, HistoryRange::Year).front().time == today - 365 * day);
    assert(model.history(kBitcoin, HistoryRange::Year).back().time == today);
}

void alarmQuoteCorrections() {
    MarketModel model;
    assert(!poll(model, kBitcoin, 100, kOpen));
    assert(!poll(model, kBitcoin, 102, kOpen + 300));

    model.beginCycle(kOpen + 301);
    assert(model.acceptQuote(kBitcoin, sample(105, kOpen + 300), kOpen + 301));
    assert(model.acceptQuote(kBitcoin, sample(102, kOpen + 300), kOpen + 301));
    assert(!model.finishCycle());

    model.beginCycle(kOpen + 302);
    assert(model.acceptQuote(kBitcoin, sample(105, kOpen + 300), kOpen + 302));
    assert(model.acceptQuote(kBitcoin, sample(105, kOpen + 300), kOpen + 302));
    const auto alarm = model.finishCycle();
    assert(alarm && alarm->fromPrice == 100 && alarm->toPrice == 105);
    assert(alarm->fromTime == kOpen && alarm->toTime == kOpen + 300);

    assert(!poll(model, kBitcoin, 110, kOpen + 303, 3));
    assert(!poll(model, kBitcoin, 115, kOpen + 600));
}

void alarmFreshnessAndSessionBreaks() {
    MarketModel freshness;
    assert(!poll(freshness, kBitcoin, 100, kOpen, 300));
    assert(poll(freshness, kBitcoin, 103, kOpen + 299, 300));

    MarketModel resets;
    assert(!poll(resets, kBitcoin, 100, kOpen));
    assert(!poll(resets, kBitcoin, 110, kOpen + 400, 301));
    assert(!poll(resets, kBitcoin, 125, kOpen + 500));
    resets.beginCycle(kOpen + 550);
    resets.failQuote(kBitcoin);
    assert(!poll(resets, kBitcoin, 100, kOpen + 600));
    assert(!poll(resets, kBitcoin, 114, kOpen + 900, 0, 2));
    assert(!poll(resets, kBitcoin, 80, kOpen + 1500, 0, 2));

    MarketModel closed;
    constexpr auto stock = AssetId::Aapl;
    closed.beginCycle(kOpen);
    assert(closed.acceptQuote(stock, {100, 0, kOpen, SessionState::Open}, kOpen));
    assert(!closed.finishCycle());
    closed.beginCycle(kOpen + 300);
    assert(closed.acceptQuote(stock, {110, 0, kOpen + 300, SessionState::Closed}, kOpen + 300));
    assert(closed.quoteState(stock, kOpen + 300) == QuoteState::Closed);
    assert(!closed.finishCycle());
    closed.beginCycle(kOpen + 600);
    assert(closed.acceptQuote(stock, {120, 0, kOpen + 600, SessionState::Open}, kOpen + 600));
    assert(!closed.finishCycle());

    MarketModel decimals;
    decimals.setAlarmSettings({.1, 15, true});
    assert(!poll(decimals, kBitcoin, 100, kOpen));
    assert(poll(decimals, kBitcoin, 100.1, kOpen + 300));
    decimals.setAlarmSettings({std::numeric_limits<double>::infinity(), 2, false});
    assert(decimals.alarmSettings().thresholdPercent == 3);
    assert(decimals.alarmSettings().windowMinutes == AlarmSettings::kMinWindowMinutes);
}

void coinbaseTradeTime() {
#ifdef _WIN32
    const auto configuredTimeZone = _putenv_s("TZ", "UTC0");
    _tzset();
#else
    const auto configuredTimeZone = setenv("TZ", "UTC0", 1);
    tzset();
#endif
    assert(configuredTimeZone == 0);

    using device::parseIsoUtc;
    assert(parseIsoUtc("2026-12-02T15:00:00Z") == kOpen);
    assert(parseIsoUtc("2026-12-02T15:00:00.123456789Z") == kOpen);
    assert(parseIsoUtc("2024-02-29T00:00:00Z") == 1709164800);
    for (const auto* malformed : {"", "2026-12-02T15:00:00", "2026-12-02T15:00:00.Z",
                                  "2026-12-02T15:00:00.1xZ", "2026-12-02T15:00:00+00:00",
                                  "2026-02-29T15:00:00Z", "2026-12-02T15:00:60Z",
                                  "2026-12-02T24:00:00Z"}) {
        assert(parseIsoUtc(malformed) == 0);
    }
}

void twelveBarTime() {
    const auto& stock = instrument(AssetId::Aapl);
    constexpr Timestamp close = 1796245200;  // Dec 2, 21:00 UTC.
    const auto current = device::twelveQuote(stock, 100, close - 60, true, close - 55);
    assert(current && current->timestamp == close - 60);
    assert(current->session == SessionState::Open);
    assert(current->sessionId == marketSessionId(stock, close - 1));
    const auto finalBar = device::twelveQuote(stock, 100, close - 60, false, close);
    assert(finalBar && finalBar->timestamp == current->timestamp);
    assert(finalBar->sessionId == current->sessionId && finalBar->session == SessionState::Closed);
    assert(!device::twelveQuote(stock, 100, kOpen, true, kOpen - 1));
}

void liveDisplayOnly() {
    MarketModel model;
    auto asset = model.instrument(kBitcoin);
    asset.feed = FeedType::LiveDisplayOnly;
    asset.sourceLabel = "Coinbase spot";
    model.setInstrument(kBitcoin, asset);
    assert(!poll(model, kBitcoin, 100, kOpen));
    assert(!poll(model, kBitcoin, 120, kOpen + 300));
    assert(!model.lastAlarm());
    assert(model.quoteState(kBitcoin, kOpen + 300) == QuoteState::Fresh);
    assert(model.quoteState(kBitcoin, kOpen + 900) == QuoteState::Stale);
    assert(model.setHistory(kBitcoin, HistoryRange::Day,
                            {{kOpen, 100, 120, 98, 118}}, kOpen + 300));

    asset.sourceLabel = "Twelve Data";
    model.setInstrument(kBitcoin, asset);
    assert(!model.state(kBitcoin).quote);
    assert(model.history(kBitcoin, HistoryRange::Day).empty());
}

void endOfDaySessionSummary() {
    MarketModel model;
    const CandleSeries days{{kOpen, 101, 114, 99, 111},
                            {kOpen - 86400, 95, 105, 92, 100},
                            {kOpen + 86400, 111, 115, 109, 112}};
    for (const auto id : {AssetId::Dax, AssetId::Abec, AssetId::Amz}) {
        auto asset = model.instrument(id);
        asset.feed = FeedType::EndOfDay;
        model.setInstrument(id, asset);
        assert(model.setHistory(id, HistoryRange::Day, days, kOpen + 1));
        const auto& current = model.history(id, HistoryRange::Day);
        assert(current.size() == 1 && current.front().time == kOpen);
        assert(current.front().open == 101 && current.front().high == 114 &&
               current.front().low == 99 && current.front().close == 111);
        assert(model.setHistory(id, HistoryRange::Week, days, kOpen + 1));
        assert(model.history(id, HistoryRange::Week).size() == 2);
    }
}

void fixtureCoverage() {
    for (unsigned raw = 0; raw < static_cast<unsigned>(AssetId::Extra1); ++raw) {
        const auto id = static_cast<AssetId>(raw);
        const auto quote = fixtures::quote(id, kOpen);
        assert(quote.price > 0 && quote.timestamp <= kOpen && quote.hasPreviousClose);
        for (unsigned mode = 0; mode < kHistoryRangeCount; ++mode) {
            const auto history = fixtures::history(id, static_cast<HistoryRange>(mode), kOpen);
            assert(history.size() > 1 && history.back().time == quote.timestamp);
            assert(history.back().close == quote.price);
            assert(std::is_sorted(history.begin(), history.end(),
                                  [](const Candle& a, const Candle& b) { return a.time < b.time; }));
        }
    }
    assert(fixtures::quote(AssetId::Extra1, kOpen).price == 0);
}

}  // namespace

int main() {
    scheduleAndVenues();
    quoteAndHistoryCache();
    alarmExtremesAndCooldown();
    dailyCloseFallback();
    alarmQuoteCorrections();
    alarmFreshnessAndSessionBreaks();
    coinbaseTradeTime();
    twelveBarTime();
    liveDisplayOnly();
    endOfDaySessionSummary();
    fixtureCoverage();
    std::puts("Market model tests passed");
}
