#include "app/watch.h"
#include "app/display_time.h"
#include "market/fixtures.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace bear {
namespace {
std::string priceLabel(double price) {
    if (!std::isfinite(price) || price <= 0) return "—";
    char value[32];
    std::snprintf(value, sizeof(value), price >= 0.01 ? "%.2f" : "%.5f", price);
    std::string result(value);
    const auto point = result.find('.');
    if (point != std::string::npos && point >= 4) {
        for (int i = static_cast<int>(point) - 3; i > 0; i -= 3)
            result.insert(static_cast<unsigned>(i), 1, ',');
    }
    return result;
}

std::string changeLabel(const Quote* quote, bool absolute) {
    if (!quote || !quote->hasDailyChange) return "—";
    const double percent = std::abs(quote->dailyChangePercent) < 0.005 ? 0 : quote->dailyChangePercent;
    char buffer[48];
    if (absolute && quote->hasPreviousClose) {
        std::snprintf(buffer, sizeof(buffer), "%+.2f%%  %+.2f", percent, quote->price - quote->previousClose);
    } else {
        std::snprintf(buffer, sizeof(buffer), "%+.2f%%", percent);
    }
    return buffer;
}

int direction(const Quote* quote) {
    if (!quote || !quote->hasDailyChange || std::abs(quote->dailyChangePercent) < .005) return 0;
    return quote->dailyChangePercent > 0 ? 1 : -1;
}

const char* statusLabel(QuoteState state, bool online, bool hasQuote, FeedType feed) {
    if (!online) return hasQuote || state == QuoteState::Failed ? "Offline" : "Waiting for quotes";
    if (hasQuote && feed == FeedType::EndOfDay) return "End of day";
    switch (state) {
        case QuoteState::Delayed: return "Delayed";
        case QuoteState::Stale: return "Stale";
        case QuoteState::Closed: return "Closed";
        case QuoteState::Failed: return hasQuote ? "Cached" : "Unavailable";
        case QuoteState::Fresh: return "";
        case QuoteState::Unavailable: return "Unavailable";
    }
    return "";
}

Instrument listed(const Listing& entry, bool demo) {
    Instrument value;
    for (const auto& item : instruments()) {
        if (item.ticker == entry.symbol && item.venue == entry.venue) {
            value = item;
            if (!demo) value.feed = FeedType::Delayed;
            return value;
        }
    }
    value.identity = entry.venue + ":" + entry.symbol;
    value.ticker = entry.symbol;
    value.venue = entry.venue;
    value.name = entry.symbol;
    value.type = entry.venue == "AGG" ? AssetType::Crypto : AssetType::Stock;
    value.currency = entry.venue == "AGG" ? entry.symbol.substr(entry.symbol.find('/') + 1) : "USD";
    value.feed = demo ? FeedType::Realtime : FeedType::Delayed;
    return value;
}
}  // namespace

Watch::Watch(bool demo) : demo_(demo) {}

void Watch::start(uint32_t now, const Config& config, const Resume* restored) {
    now_ = start_ = activityAt_ = now;
    boot_ = true;
    config_.defaultRange = -1;
    configure(config);
    if (restored) {
        for (unsigned i = 0; i < order_.size(); ++i) {
            const auto& asset = market_.instrument(order_[i]);
            if (asset.ticker == restored->selected.symbol && asset.venue == restored->selected.venue) {
                select(i);
                range_ = restored->range;
                ticker_ = restored->ticker;
                break;
            }
        }
    }
    committed_ = true;
    online_ = demo_;
}

void Watch::configure(const Config& config) {
    const auto old = order_.empty() ? Resume{} : resume();
    std::vector<AssetId> next;
    std::array<bool, kAssetCount> used{};
    std::vector<Instrument> items;
    for (const auto& entry : config.watchlist) items.push_back(listed(entry, demo_));
    for (const auto& item : items) {
        AssetId id = AssetId::Count;
        for (size_t i = 0; i < kAssetCount; ++i) {
            auto slot = static_cast<AssetId>(i);
            if (!used[i] && market_.instrument(slot).identity == item.identity) {
                used[i] = true;
                id = slot;
                break;
            }
        }
        next.push_back(id);
    }
    for (size_t index = 0; index < items.size(); ++index) {
        auto& slot = next[index];
        if (slot == AssetId::Count) {
            const auto available = std::find(used.begin(), used.end(), false);
            slot = static_cast<AssetId>(available - used.begin());
            *available = true;
        } else {
            const auto& prior = market_.instrument(slot);
            items[index].feed = prior.feed;
            items[index].sourceLabel = prior.sourceLabel;
        }
        market_.setInstrument(slot, std::move(items[index]));
    }
    for (size_t i = 0; i < kAssetCount; ++i)
        if (!used[i]) market_.setInstrument(static_cast<AssetId>(i), Instrument{});
    order_ = std::move(next);
    selected_ = 0;
    top_ = 0;
    for (unsigned i = 0; i < config.watchlist.size(); ++i)
        if (config.watchlist[i] == old.selected) select(i);
    if (config.defaultRange != config_.defaultRange) range_ = config.defaultRange;
    if (config.watchlist != config_.watchlist) demoSchedule_.reset();
    config_ = config;
    AlarmSettings rule;
    rule.thresholdPercent = config.threshold;
    rule.windowMinutes = static_cast<int>(config.windowMinutes);
    rule.enabled = config.alarmEnabled;
    market_.setAlarmSettings(rule);
    moved();
}

bool Watch::startupHistoryPending(AssetId id, HistoryRange range) const {
    if (kDailyChartOnly && range != HistoryRange::Day) return false;
    const auto& instrument = market_.instrument(id);
    if (instrument.sourceLabel.empty() ||
        (instrument.feed == FeedType::EndOfDay && range == HistoryRange::Day)) return false;
    const auto& history = market_.historyState(id, range);
    return history.candles.empty() && !history.lastRequestFailed;
}

bool Watch::startupNeedsData() const {
    if (order_.empty()) return false;
    for (const auto id : order_) {
        if (market_.instrument(id).sourceLabel.empty()) continue;
        const auto& state = market_.state(id);
        if (!state.quote && !state.lastRequestFailed) return true;
    }
    if (startupHistoryPending(selectedAsset(), selectedRange())) return true;
    if (!kDailyChartOnly && ticker_ && config_.sparklines) {
        const int end = std::min(static_cast<int>(order_.size()), top_ + kTickerRows);
        for (int row = top_; row < end; ++row) {
            if (startupHistoryPending(order_[row], HistoryRange::Week)) return true;
        }
    }
    return false;
}

void Watch::tick(uint32_t now, Timestamp utc, bool holdSplash) {
    now_ = now;
    const auto startupElapsed = now - start_;
    if (boot_ && startupElapsed >= kSplashMinimumMs &&
        (!holdSplash || !startupNeedsData() || startupElapsed >= kSplashMaximumMs)) {
        boot_ = false;
        activityAt_ = now;
        dirty_ = true;
    }
    if (!boot_ && !dimmed_ && !setup_ && !ringing_ && now - activityAt_ >= 20000) {
        dimmed_ = true;
        dirty_ = true;
    }
    if (utc / 60 != utc_ / 60) dirty_ = true;
    utc_ = utc;
    if (demo_ && demoSchedule_.takeDue(utc)) fillDemo(utc);
}

void Watch::fillDemo(Timestamp now) {
    market_.beginCycle(now);
    for (const auto id : order_) {
        const auto& selected = market_.instrument(id);
        const auto& catalog = instruments();
        const auto known = std::find_if(catalog.begin(), catalog.end(), [&](const auto& item) {
            return item.ticker == selected.ticker && item.venue == selected.venue;
        });
        if (known == catalog.end()) continue;
        const auto original = static_cast<AssetId>(known - catalog.begin());
        for (unsigned range = 0; range < (kDailyChartOnly ? 1U : 4U); ++range) {
            const auto period = static_cast<HistoryRange>(range);
            market_.setHistory(id, period, fixtures::history(original, period, now), now);
        }
        market_.acceptQuote(id, fixtures::quote(original, now), now);
    }
    if (auto event = market_.finishCycle()) trigger(*event);
    dirty_ = true;
}

void Watch::activity(uint32_t now) {
    now_ = activityAt_ = now;
    if (dimmed_) { dimmed_ = false; dirty_ = true; }
}

void Watch::select(unsigned index) {
    selected_ = index;
    if (static_cast<int>(index) < top_) top_ = static_cast<int>(index);
    if (static_cast<int>(index) >= top_ + 3) top_ = static_cast<int>(index) - 2;
}

void Watch::moved() {
    cursor_ = -1;
    dirty_ = true;
    replay_.reset();
    ringing_ = false;
    committed_ = false;
    lastChange_ = now_;
}

void Watch::left(uint32_t now) {
    if (acknowledge()) { activity(now); return; }
    const bool wasDimmed = dimmed_;
    activity(now);
    if (wasDimmed || boot_) return;
    ticker_ = !ticker_;
    moved();
}

void Watch::right(uint32_t now) {
    if (acknowledge()) { activity(now); return; }
    const bool wasDimmed = dimmed_;
    activity(now);
    if (wasDimmed || boot_ || ticker_ || order_.empty()) return;
    select((selected_ + 1) % order_.size());
    moved();
}

void Watch::touch(ui::Action action, int32_t value, uint32_t now) {
    const bool wasDimmed = dimmed_;
    activity(now);
    const bool chartControl = action == ui::Action::SelectRange || action == ui::Action::ToggleChart;
    if ((wasDimmed && !chartControl) || boot_ || ringing_ || setup_) return;
    if (ticker_) {
        if (action == ui::Action::SelectAsset && value >= 0 &&
            static_cast<size_t>(top_ + value) < order_.size()) {
            select(static_cast<unsigned>(top_ + value));
            ticker_ = false;
            moved();
        } else if (action == ui::Action::SwipeUp || action == ui::Action::SwipeDown) {
            top_ = std::clamp(top_ + (action == ui::Action::SwipeUp ? 1 : -1), 0,
                              std::max(0, static_cast<int>(order_.size()) - 3));
            dirty_ = true;
        }
    } else if (!kDailyChartOnly && action == ui::Action::SelectRange && value >= 0 && value < 4) {
        range_ = value;
        moved();
    } else if (action == ui::Action::ToggleChart) {
        config_.chartStyle = candleChart() ? "line" : "candles";
        replay_.reset();
        dirty_ = true;
    } else if (action == ui::Action::ChartCursor) {
        cursor_ = value;
        replay_.reset();
        dirty_ = true;
    }
}

void Watch::setConnection(bool online, bool setup, bool configured) {
    if (online == online_ && setup == setup_ && configured == configured_) return;
    configured_ = configured;
    online_ = online;
    setup_ = setup;
    dirty_ = true;
}

void Watch::trigger(const AlarmEvent& event) {
    if (ringing_) return;
    const auto found = std::find(order_.begin(), order_.end(), event.asset);
    if (found == order_.end()) return;
    select(static_cast<unsigned>(found - order_.begin()));
    ticker_ = false;
    range_ = 0;
    moved();
    replay_ = event;
    ringing_ = true;
    activity(now_);
}

bool Watch::acknowledge() {
    if (!ringing_) return false;
    ringing_ = false;
    dirty_ = true;
    return true;
}

Resume Watch::resume() const {
    const auto& asset = market_.instrument(selectedAsset());
    return {ticker_, {asset.ticker, asset.venue}, range_};
}

bool Watch::resumeDue(uint32_t now) {
    if (committed_ || now - lastChange_ < 1200) return false;
    committed_ = true;
    return true;
}

bool Watch::paint() {
    if (!dirty_) return false;
    dirty_ = false;
    ui::Frame frame;
    frame.screen = boot_ ? ui::Screen::Boot : ticker_ ? ui::Screen::Ticker : ui::Screen::Chart;
    frame.palette.up = config_.palette == "alternate" ? kAlternateGainColor :
                        config_.palette == "custom" ? config_.upColor : kGainColor;
    frame.palette.down = config_.palette == "alternate" ? kAlternateLossColor :
                          config_.palette == "custom" ? config_.downColor : kLossColor;
    frame.selectedRange = static_cast<int>(selectedRange());
    frame.candles = candleChart();
    frame.timeZone = config_.timeZone.c_str();
    frame.dimmed = dimmed_;
    frame.tickerShowsVenue = config_.venue;
    frame.tickerShowsSparklines = config_.sparklines && !kDailyChartOnly;
    const auto timeAt = [&](Timestamp stamp, const char* format) {
        return displayTime(stamp, config_.timeZone, format, true);
    };
    auto clock = timeAt(utc_, "%H:%M");
    frame.clock = clock.c_str();
    if (order_.empty() || boot_) { ui::render(frame); return true; }

    const auto assetId = selectedAsset();
    const auto& asset = market_.instrument(assetId);
    const auto& state = market_.state(assetId);
    const auto* quote = state.quote ? &*state.quote : nullptr;
    const auto price = priceLabel(quote ? quote->price : 0);
    auto change = changeLabel(quote, config_.absoluteChange);
    const char* label = statusLabel(market_.quoteState(assetId, utc_), online_, quote != nullptr, asset.feed);
    const bool noFeed = !demo_ && asset.sourceLabel.empty();
    std::string status = setup_ ? "Setup hotspot" : noFeed ? "No feed configured" :
                        !configured_ && !demo_ ? "Hold Right for setup" : label;
    if (quote) {
        if (!status.empty()) status += " / ";
        const auto today = displayCalendar(utc_, config_.timeZone);
        const auto quoted = displayCalendar(quote->timestamp, config_.timeZone);
        const bool older = quoted.tm_year != today.tm_year || quoted.tm_yday != today.tm_yday;
        status += "As of " + timeAt(quote->timestamp, older ? "%d %b %H:%M" : "%H:%M");
    }
    std::string title = asset.name;
    if (config_.venue) {
        if (!title.empty()) title += " / ";
        title += (asset.sourceLabel.empty() ? asset.venue : asset.sourceLabel) +
                 (asset.currency.empty() ? "" : " / " + asset.currency);
    }
    frame.symbol = asset.ticker.c_str();
    frame.name = title.c_str();
    frame.price = price.c_str();
    frame.changeDirection = direction(quote);
    frame.status = status.c_str();
    frame.cursor = cursor_;
    const auto& history = market_.historyState(assetId, selectedRange());
    frame.emptyText = noFeed ? "Set up a market feed" :
        asset.feed == FeedType::EndOfDay && selectedRange() == HistoryRange::Day ?
            (kDailyChartOnly ? "Intraday chart unavailable" : "Daily source: try 1W, 3M or 1Y") :
        !demo_ && !online_ && state.lastRequestFailed ? "Chart unavailable offline" :
        !demo_ && !history.lastRequestFailed ? "Waiting for chart data" : "No history for this range";
    frame.selectedAsset = static_cast<int>(selected_) - top_;
    if (frame.selectedAsset < 0 || frame.selectedAsset > 2) frame.selectedAsset = -1;
    frame.hasPriorClose = selectedRange() == HistoryRange::Day && quote && quote->hasPreviousClose;
    frame.priorClose = frame.hasPriorClose ? quote->previousClose : 0;
    std::array<std::string, 3> tickerPrices, tickerChanges;
    std::vector<ui::Point> uncachedChart;
    std::array<std::vector<ui::Point>, 3> uncachedTicker;
    auto& points = renderCache_ ? chartPoints_ : uncachedChart;
    auto& sparks = renderCache_ ? tickerPoints_ : uncachedTicker;
    if (!ticker_ || !renderCache_) {
        const auto& source = market_.historyState(assetId, selectedRange());
        const auto& candles = source.candles;
        if (!renderCache_ || chartAsset_ != assetId || chartRange_ != selectedRange() ||
            chartSource_ != candles.data() || chartCount_ != candles.size() ||
            chartVersion_ != source.fetchedAt) {
            points.clear();
            points.reserve(candles.size());
            for (const auto& candle : candles) points.push_back({candle.time, candle.close, candle.open, candle.high, candle.low});
            chartAsset_ = assetId;
            chartRange_ = selectedRange();
            chartSource_ = candles.data();
            chartCount_ = candles.size();
            chartVersion_ = source.fetchedAt;
        }
    }
    if (!ticker_ && !points.empty()) {
        frame.spanStart = points.front().timestamp;
        frame.spanEnd = points.back().timestamp;
    }
    std::string cursorTime, cursorPrice, span;
    if (replay_) {
        frame.replay = true;
        frame.replayFrom = {replay_->fromTime, replay_->fromPrice};
        frame.replayTo = {replay_->toTime, replay_->toPrice};
        if (points.empty()) {
            frame.spanStart = replay_->fromTime;
            frame.spanEnd = replay_->toTime;
        } else {
            frame.spanStart = std::min(frame.spanStart, replay_->fromTime);
            frame.spanEnd = std::max(frame.spanEnd, replay_->toTime);
        }
        char summary[48];
        std::snprintf(summary, sizeof(summary), "%+.2f%% IN %lld MIN",
                      replay_->changePercent, static_cast<long long>((replay_->toTime - replay_->fromTime + 59) / 60));
        span = summary;
        frame.changeDirection = replay_->changePercent > 0 ? 1 : -1;
        cursorTime = timeAt(replay_->fromTime, "%H:%M:%S") + " - " + timeAt(replay_->toTime, "%H:%M:%S");
        cursorPrice = priceLabel(replay_->fromPrice) + " / " + priceLabel(replay_->toPrice);
    } else if (cursor_ >= 0 && static_cast<size_t>(cursor_) < points.size()) {
        const auto& point = points[static_cast<size_t>(cursor_)];
        cursorTime = timeAt(point.timestamp, selectedRange() == HistoryRange::Day ? "%H:%M" : "%d %b %H:%M");
        cursorPrice = priceLabel(point.price);
    }
    frame.span = span.c_str();
    frame.cursorTime = cursorTime.c_str();
    frame.cursorPrice = cursorPrice.c_str();
    frame.change = change.c_str();
    frame.points = ticker_ ? nullptr : points.data();
    frame.pointCount = ticker_ ? 0 : points.size();
    if (ticker_) {
        for (unsigned i = 0; i < 3; ++i) {
            const auto index = static_cast<size_t>(top_) + i;
            if (index >= order_.size()) break;
            const auto id = order_[index];
            const auto& item = market_.instrument(id);
            const auto& current = market_.state(id).quote;
            const auto* itemQuote = current ? &*current : nullptr;
            auto& row = frame.ticker[i];
            row.symbol = item.ticker.c_str();
            row.name = item.name.c_str();
            row.venue = item.sourceLabel.empty() ? item.venue.c_str() : item.sourceLabel.c_str();
            tickerPrices[i] = priceLabel(itemQuote ? itemQuote->price : 0);
            tickerChanges[i] = changeLabel(itemQuote, config_.absoluteChange);
            row.price = tickerPrices[i].c_str();
            row.change = tickerChanges[i].c_str();
            row.changeDirection = direction(itemQuote);
            row.status = !demo_ && item.sourceLabel.empty() ? "No feed" : statusLabel(market_.quoteState(id, utc_), online_, itemQuote != nullptr, item.feed);
            if (frame.tickerShowsSparklines) {
                sparks[i].clear();
                const auto& history = market_.history(id, HistoryRange::Week);
                const auto step = std::max<size_t>(1, history.size() / 64);
                for (size_t point = 0; point < history.size(); point += step)
                    sparks[i].push_back({history[point].time, history[point].close});
                if (!history.empty() && sparks[i].back().timestamp != history.back().time)
                    sparks[i].push_back({history.back().time, history.back().close});
                row.sparkline = sparks[i].data();
                row.sparklineCount = sparks[i].size();
            }
        }
    }
    ui::render(frame);
    return true;
}
}  // namespace bear
