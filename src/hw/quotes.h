#pragma once

#include "app/settings.h"
#include "market/market.h"
#include <array>
#include <memory>

namespace bear::device {
enum class Provider { None, Twelve, Eod, Coinbase, Alpaca };
struct PriceJob {
    AssetId slot;
    Instrument instrument;
    HistoryRange range = HistoryRange::Day;
};
struct Request {
    Config config;
    unsigned generation = 0;
    bool historyFirst = false;
    std::vector<PriceJob> prices;
    std::optional<PriceJob> history;
};
struct PriceResult {
    AssetId slot;
    Timestamp receivedAt = 0;
    std::optional<Quote> quote;
    CandleSeries dailyHistory;
};
struct Result {
    unsigned generation = 0;
    bool connected = false;
    bool validTime = false;
    bool throttled = false;
    std::vector<PriceResult> prices;
    std::optional<PriceJob> history;
    CandleSeries candles;
};

Provider provider(const Instrument& instrument, const Config& config);
FeedType feed(const Instrument& instrument, const Config& config);
bool rosterWithinBudget(const Config& config);
bool syncClockTrusted();
bool launchQuotes(Request request);
bool quoteWorkerBusy();
std::unique_ptr<Result> takeQuotes();
void initQuotes();
}  // namespace bear::device
