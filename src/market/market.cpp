#include "market.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace bear {
namespace {

constexpr std::size_t kMaxCandles = 256;
constexpr std::size_t kUnmergedRecentCandles = 8;
constexpr std::size_t kMaxAlarmSamples = 64;
constexpr double kPercentPrecision = 1e-10;
constexpr Timestamp kDay = 24 * 60 * 60;

constexpr std::size_t index(AssetId id) {
    return static_cast<std::size_t>(id);
}

constexpr std::size_t index(HistoryRange range) {
    return static_cast<std::size_t>(range);
}

bool positivePrice(double price) {
    return std::isfinite(price) && price > 0;
}

bool validCandle(const Candle& candle) {
    return candle.time > 0 && positivePrice(candle.open) && positivePrice(candle.high) &&
           positivePrice(candle.low) && positivePrice(candle.close) &&
           candle.high >= std::max(candle.open, candle.close) &&
           candle.low <= std::min(candle.open, candle.close);
}

CandleSeries compactCandles(CandleSeries candles) {
    if (candles.size() <= kMaxCandles) return candles;

    CandleSeries compact;
    compact.reserve(kMaxCandles);
    compact.push_back(candles.front());
    const std::size_t mergeCount = candles.size() - kUnmergedRecentCandles - 1;
    constexpr std::size_t kMergedSamples = kMaxCandles - kUnmergedRecentCandles - 1;
    std::size_t first = 1;
    for (std::size_t i = 1; i <= kMergedSamples; ++i) {
        const std::size_t end = i * mergeCount / kMergedSamples + 1;
        Candle candle = candles[first];
        for (std::size_t j = first + 1; j < end; ++j) {
            candle.low = std::min(candle.low, candles[j].low);
            candle.high = std::max(candle.high, candles[j].high);
        }
        candle.close = candles[end - 1].close;
        candle.time = candles[end - 1].time;
        compact.push_back(candle);
        first = end;
    }
    compact.insert(compact.end(), candles.end() - kUnmergedRecentCandles, candles.end());
    return compact;
}

bool isTrading(SessionState state) {
    return state == SessionState::Open || state == SessionState::AlwaysOpen;
}

std::string trimmed(std::string text) {
    const std::size_t start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return {};
    const std::size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(start, end - start + 1);
}

std::string marketCode(std::string text) {
    text = trimmed(std::move(text));
    for (char& letter : text) {
        if (letter >= 'a' && letter <= 'z') letter -= 'a' - 'A';
    }
    return text;
}

Instrument normalized(Instrument asset) {
    asset.ticker = marketCode(std::move(asset.ticker));
    if (asset.ticker.empty()) return {};

    asset.identity = trimmed(std::move(asset.identity));
    asset.venue = marketCode(std::move(asset.venue));
    asset.currency = marketCode(std::move(asset.currency));
    asset.isin = marketCode(std::move(asset.isin));
    asset.name = trimmed(std::move(asset.name));
    if (asset.ticker == "DAX" && asset.venue == "INDEXDB" && asset.isin.empty()) {
        asset.isin = "DE0008469008";
    } else if (asset.venue == "XFRA" && asset.isin.empty()) {
        if (asset.ticker == "ABEC") asset.isin = "US02079K1079";
        if (asset.ticker == "AMZ") asset.isin = "US0231351067";
    }
    if (asset.identity.empty()) {
        const std::string& key = asset.isin.empty() ? asset.ticker : asset.isin;
        asset.identity = asset.venue + ":" + key + ":" + asset.currency;
    }
    return asset;
}

bool sameInstrument(const Instrument& previous, const Instrument& next) {
    return previous.identity == next.identity && previous.ticker == next.ticker &&
           previous.venue == next.venue && previous.currency == next.currency &&
           previous.isin == next.isin && previous.type == next.type;
}

double priceChange(double from, double to) {
    return (to - from) / from * 100.0;
}

}  // namespace

const std::array<Instrument, kAssetCount>& instruments() {
    static const std::array<Instrument, kAssetCount> catalog = [] {
        std::array<Instrument, kAssetCount> entries{
            Instrument{"", "AAPL", "XNGS", "USD", AssetType::Stock, "Apple", ""},
            Instrument{"", "IBM", "XNYS", "USD", AssetType::Stock, "IBM", ""},
            Instrument{"", "BTC/USD", "AGG", "USD", AssetType::Crypto, "Bitcoin", ""},
            Instrument{"", "ETH/USD", "AGG", "USD", AssetType::Crypto, "Ethereum", ""},
            Instrument{"", "DAX", "INDEXDB", "EUR", AssetType::Index, "DAX", "DE0008469008"},
            Instrument{"", "ABEC", "XFRA", "EUR", AssetType::Stock, "Alphabet Class C", "US02079K1079"},
            Instrument{"", "AMZ", "XFRA", "EUR", AssetType::Stock, "Amazon", "US0231351067"},
        };
        for (Instrument& entry : entries) entry = normalized(std::move(entry));
        return entries;
    }();
    return catalog;
}

const Instrument& instrument(AssetId id) {
    static const Instrument empty;
    return index(id) < kAssetCount ? instruments()[index(id)] : empty;
}

const char* historyRangeLabel(HistoryRange range) {
    static constexpr std::array<const char*, kHistoryRangeCount> labels{"1D", "1W", "3M", "1Y"};
    return index(range) < labels.size() ? labels[index(range)] : "";
}

bool PollSchedule::takeDue(Timestamp now) {
    if (now <= 0) return false;
    if (nextDue_ == 0 || lastChecked_ > now) nextDue_ = now;
    lastChecked_ = now;
    if (now < nextDue_) return false;

    const Timestamp untilNext = kPollInterval - (now - nextDue_) % kPollInterval;
    if (now <= std::numeric_limits<Timestamp>::max() - untilNext) {
        nextDue_ = now + untilNext;
    } else {
        nextDue_ = std::numeric_limits<Timestamp>::max();
    }
    return true;
}

void PollSchedule::reset() {
    nextDue_ = 0;
    lastChecked_ = 0;
}

MarketModel::MarketModel() : instruments_(instruments()) {}

const Instrument& MarketModel::instrument(AssetId id) const {
    return index(id) < kAssetCount ? instruments_[index(id)] : bear::instrument(AssetId::Count);
}

void MarketModel::setInstrument(AssetId id, Instrument asset) {
    if (index(id) >= kAssetCount) return;
    asset = normalized(std::move(asset));
    Instrument& old = instruments_[index(id)];
    if (!sameInstrument(old, asset) || old.sourceLabel != asset.sourceLabel) {
        states_[index(id)] = {};
        alarms_[index(id)] = {};
        if (lastAlarm_ && lastAlarm_->asset == id) lastAlarm_.reset();
    } else if (old.feed != asset.feed) {
        clearSamples(id);
    }
    old = std::move(asset);
}

const AssetState& MarketModel::state(AssetId id) const {
    static const AssetState empty;
    return index(id) < kAssetCount ? states_[index(id)] : empty;
}

const HistoryState& MarketModel::historyState(AssetId id, HistoryRange range) const {
    static const HistoryState empty;
    return index(range) < kHistoryRangeCount ? state(id).histories[index(range)] : empty;
}

const CandleSeries& MarketModel::history(AssetId id, HistoryRange range) const {
    return historyState(id, range).candles;
}

bool MarketModel::setHistory(AssetId id, HistoryRange range, CandleSeries candles,
                             Timestamp fetchedAt) {
    if (index(id) >= kAssetCount || index(range) >= kHistoryRangeCount ||
        instrument(id).ticker.empty()) return false;

    candles.erase(std::remove_if(candles.begin(), candles.end(),
                  [fetchedAt](const Candle& candle) {
                      return !validCandle(candle) || (fetchedAt > 0 && candle.time > fetchedAt);
                  }), candles.end());
    if (candles.empty()) {
        failHistory(id, range);
        return false;
    }
    std::stable_sort(candles.begin(), candles.end(),
                     [](const Candle& a, const Candle& b) { return a.time < b.time; });
    candles.erase(std::unique(candles.begin(), candles.end(),
                  [](const Candle& a, const Candle& b) { return a.time == b.time; }), candles.end());

    HistoryState& cache = states_[index(id)].histories[index(range)];
    if (fetchedAt > 0 && cache.fetchedAt > fetchedAt) return false;
    cache = {compactCandles(std::move(candles)), fetchedAt, false};
    if (range == HistoryRange::ThreeMonths || range == HistoryRange::Year) updateDailyChange(id);
    return true;
}

void MarketModel::failHistory(AssetId id, HistoryRange range) {
    if (index(id) < kAssetCount && index(range) < kHistoryRangeCount) {
        states_[index(id)].histories[index(range)].lastRequestFailed = true;
    }
}

std::optional<Timestamp> MarketModel::quoteAge(AssetId id, Timestamp now) const {
    const auto& quote = state(id).quote;
    if (!quote || now < quote->timestamp) return std::nullopt;
    return now - quote->timestamp;
}

QuoteState MarketModel::quoteState(AssetId id, Timestamp now) const {
    const AssetState& current = state(id);
    if (!current.quote) return current.lastRequestFailed ? QuoteState::Failed : QuoteState::Unavailable;
    const SessionState regular = marketSession(instrument(id), now);
    if (regular == SessionState::Closed ||
        (current.quote->session == SessionState::Closed &&
         current.quote->timestamp >= marketSessionId(instrument(id), now))) {
        return QuoteState::Closed;
    }
    if (current.lastRequestFailed) return QuoteState::Failed;
    const auto age = quoteAge(id, now);
    if (!age || *age >= kQuoteStaleAfter) return QuoteState::Stale;
    const auto feed = instrument(id).feed;
    if (feed == FeedType::Delayed || feed == FeedType::EndOfDay) return QuoteState::Delayed;
    return QuoteState::Fresh;
}

void MarketModel::beginCycle(Timestamp now) {
    for (std::size_t i = 0; i < kAssetCount; ++i) {
        const auto id = static_cast<AssetId>(i);
        AlarmState& alarm = alarms_[i];
        alarm.candidate.reset();
        if (alarm.samples.empty()) continue;

        const auto age = quoteAge(id, now);
        const SessionState currentSession = marketSession(instrument(id), now);
        if (!age || *age >= kQuoteStaleAfter || currentSession == SessionState::Closed) {
            clearSamples(id);
        }
    }
}

bool MarketModel::acceptQuote(AssetId id, Quote quote, Timestamp receivedAt) {
    if (index(id) >= kAssetCount || instrument(id).ticker.empty()) return false;
    AssetState& current = states_[index(id)];
    if (!positivePrice(quote.price) || quote.timestamp <= 0 || quote.timestamp > receivedAt ||
        (current.quote && quote.timestamp < current.quote->timestamp)) {
        failQuote(id);
        return false;
    }
    if (current.quote && receivedAt - current.quote->timestamp >= kQuoteStaleAfter) clearSamples(id);

    const Instrument& asset = instrument(id);
    if (quote.session == SessionState::Unknown) {
        quote.session = marketSession(asset, quote.timestamp);
    }
    if (isTrading(quote.session) && quote.sessionId == 0) {
        quote.sessionId = marketSessionId(asset, quote.timestamp);
    }
    quote.hasPreviousClose = quote.hasPreviousClose && positivePrice(quote.previousClose);
    current.quote = quote;
    current.receivedAt = receivedAt;
    current.lastRequestFailed = false;
    updateDailyChange(id);
    updateAlarm(id, quote, receivedAt);
    return true;
}

void MarketModel::updateDailyChange(AssetId id) {
    auto& current = states_[index(id)].quote;
    if (!current) return;
    Quote& quote = *current;
    if (!quote.hasPreviousClose) {
        const Instrument& asset = instrument(id);
        const Timestamp quoteDay = quote.timestamp - quote.timestamp % kDay;
        Timestamp previousDay = quoteDay - kDay;
        if (asset.type != AssetType::Crypto) {
            // Supported equity venues have a previous trading session on an earlier UTC date.
            const Timestamp previousSession = latestMarketSessionId(asset, quoteDay - 1);
            previousDay = previousSession - previousSession % kDay;
        }
        quote.previousClose = 0;
        if (previousDay > 0) {
            std::array<HistoryRange, 2> ranges{HistoryRange::ThreeMonths, HistoryRange::Year};
            if (historyState(id, ranges[0]).fetchedAt < historyState(id, ranges[1]).fetchedAt)
                std::swap(ranges[0], ranges[1]);
            for (const HistoryRange range : ranges) {
                const auto& source = historyState(id, range);
                if (source.fetchedAt > 0 && source.fetchedAt < previousDay + kDay) continue;
                const auto& daily = source.candles;
                const auto previous = std::lower_bound(daily.begin(), daily.end(), previousDay,
                    [](const Candle& candle, Timestamp cutoff) { return candle.time < cutoff; });
                if (previous != daily.end() && previous->time < previousDay + kDay) {
                    quote.previousClose = previous->close;
                    quote.hasPreviousClose = true;
                    break;
                }
            }
        }
    }
    if (quote.hasPreviousClose) quote.dailyChangePercent = priceChange(quote.previousClose, quote.price);
    quote.hasDailyChange = (quote.hasDailyChange || quote.hasPreviousClose) &&
                           std::isfinite(quote.dailyChangePercent);
    if (!quote.hasDailyChange) quote.dailyChangePercent = 0;
}

void MarketModel::failQuote(AssetId id) {
    if (index(id) >= kAssetCount) return;
    states_[index(id)].lastRequestFailed = true;
    clearSamples(id);
}

void MarketModel::clearSamples(AssetId id) {
    AlarmState& alarm = alarms_[index(id)];
    alarm.samples.clear();
    alarm.sessionId = 0;
    alarm.candidate.reset();
}

void MarketModel::updateAlarm(AssetId id, const Quote& quote, Timestamp receivedAt) {
    AlarmState& alarm = alarms_[index(id)];
    const Instrument& asset = instrument(id);
    const SessionState currentSession = marketSession(asset, receivedAt);
    const Timestamp opening = marketSessionId(asset, receivedAt);
    const bool inCurrentSession = opening == 0 || marketSessionId(asset, quote.timestamp) == opening;
    if (!alarmSettings_.enabled || asset.feed != FeedType::Realtime || !isTrading(quote.session) ||
        quote.sessionId == 0 || receivedAt - quote.timestamp > kAlarmMaxQuoteAge ||
        currentSession == SessionState::Closed || !inCurrentSession) {
        clearSamples(id);
        return;
    }

    if (alarm.sessionId != quote.sessionId) {
        clearSamples(id);
        alarm.sessionId = quote.sessionId;
    }
    auto& samples = alarm.samples;
    if (!samples.empty() && quote.timestamp == samples.back().time) {
        if (quote.price != samples.back().price) {
            samples.back().price = quote.price;
            alarm.candidate.reset();
        }
        return;
    }

    alarm.candidate.reset();
    const Timestamp window = alarmSettings_.windowMinutes * 60;
    const auto first = std::lower_bound(samples.begin(), samples.end(), quote.timestamp - window,
                                        [](const AlarmSample& sample, Timestamp cutoff) {
                                            return sample.time < cutoff;
                                        });
    samples.erase(samples.begin(), first);
    if (!samples.empty() &&
        (alarm.lastTriggeredAt == 0 || receivedAt - alarm.lastTriggeredAt >= kAlarmCooldown)) {
        const auto low = std::min_element(samples.begin(), samples.end(),
                     [](const AlarmSample& a, const AlarmSample& b) { return a.price < b.price; });
        const auto high = std::max_element(samples.begin(), samples.end(),
                     [](const AlarmSample& a, const AlarmSample& b) { return a.price < b.price; });
        const double fromLow = priceChange(low->price, quote.price);
        const double fromHigh = priceChange(high->price, quote.price);
        const bool useLow = std::abs(fromLow) > std::abs(fromHigh) ||
                            (std::abs(fromLow) == std::abs(fromHigh) && low->time <= high->time);
        const auto anchor = useLow ? low : high;
        const double change = useLow ? fromLow : fromHigh;
        if (std::isfinite(change) && std::abs(change) + kPercentPrecision >= alarmSettings_.thresholdPercent) {
            alarm.candidate = AlarmEvent{id, anchor->time, quote.timestamp, anchor->price,
                                         quote.price, change};
            alarm.candidateReceivedAt = receivedAt;
        }
    }

    if (samples.size() == kMaxAlarmSamples) samples.erase(samples.begin());
    samples.push_back({quote.timestamp, quote.price});
}

std::optional<AlarmEvent> MarketModel::finishCycle() {
    std::optional<AlarmEvent> strongest;
    Timestamp triggeredAt = 0;
    for (AlarmState& alarm : alarms_) {
        if (!alarm.candidate) continue;
        if (!strongest || std::abs(alarm.candidate->changePercent) > std::abs(strongest->changePercent)) {
            strongest = alarm.candidate;
            triggeredAt = alarm.candidateReceivedAt;
        }
        alarm.candidate.reset();
    }
    if (strongest) {
        alarms_[index(strongest->asset)].lastTriggeredAt = triggeredAt;
        lastAlarm_ = strongest;
    }
    return strongest;
}

void MarketModel::setAlarmSettings(AlarmSettings settings) {
    if (!std::isfinite(settings.thresholdPercent)) settings.thresholdPercent = AlarmSettings{}.thresholdPercent;
    settings.thresholdPercent = std::clamp(settings.thresholdPercent, AlarmSettings::kMinPercent,
                                           AlarmSettings::kMaxPercent);
    settings.windowMinutes = std::clamp(settings.windowMinutes, AlarmSettings::kMinWindowMinutes,
                                        AlarmSettings::kMaxWindowMinutes);
    if (settings.enabled != alarmSettings_.enabled ||
        settings.thresholdPercent != alarmSettings_.thresholdPercent ||
        settings.windowMinutes != alarmSettings_.windowMinutes) {
        for (std::size_t i = 0; i < kAssetCount; ++i) clearSamples(static_cast<AssetId>(i));
    }
    alarmSettings_ = settings;
}

}  // namespace bear
