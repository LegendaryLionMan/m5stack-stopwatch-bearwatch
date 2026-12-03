#pragma once

#include "app/settings.h"
#include "app/chart_mode.h"
#include "market/market.h"
#include "ui/bear_watch_ui.hpp"
#include <array>

namespace bear {
class Watch {
public:
    static constexpr uint32_t kSplashMinimumMs = 2200;
    static constexpr uint32_t kSplashMaximumMs = 32000;
    static constexpr int kTickerRows = 3;

    explicit Watch(bool demo = false);
    void start(uint32_t now, const Config& config, const Resume* restored = nullptr);
    void configure(const Config& config);
    void tick(uint32_t now, Timestamp utc, bool holdSplash = false);
    bool starting() const { return boot_; }
    bool startupNeedsData() const;
    bool startupHistoryPending(AssetId id, HistoryRange range) const;
    void left(uint32_t now);
    void right(uint32_t now);
    void activity(uint32_t now);
    void touch(ui::Action action, int32_t value, uint32_t now);
    bool paint();
    void setConnection(bool online, bool setup = false, bool configured = true);
    void refresh() { dirty_ = true; }
#if defined(BEAR_WATCH_QA) || defined(BEAR_WATCH_LIVE_QA)
    void useRenderCache(bool value) { renderCache_ = value; chartVersion_ = -1; }
#endif
    void trigger(const AlarmEvent& event);
    bool acknowledge();
    bool resumeDue(uint32_t now);
    Resume resume() const;

    MarketModel& market() { return market_; }
    const std::vector<AssetId>& order() const { return order_; }
    AssetId selectedAsset() const { return order_[selected_]; }
    HistoryRange selectedRange() const {
        return kDailyChartOnly ? HistoryRange::Day : static_cast<HistoryRange>(range_);
    }
    bool dimmed() const { return dimmed_; }
    bool ticker() const { return ticker_; }
    bool candleChart() const { return config_.chartStyle == "candles"; }
    int top() const { return top_; }
    bool ringing() const { return ringing_; }

private:
    void moved();
    void fillDemo(Timestamp now);
    void select(unsigned index);
    bool demo_;
    Config config_;
    MarketModel market_;
    std::vector<AssetId> order_;
    unsigned selected_ = 0;
    int top_ = 0;
    int range_ = 0;
    int cursor_ = -1;
    bool ticker_ = false;
    bool online_ = false;
    bool setup_ = false;
    bool configured_ = false;
    bool dimmed_ = false;
    bool dirty_ = true;
    bool committed_ = true;
    bool boot_ = true;
    bool ringing_ = false;
    std::optional<AlarmEvent> replay_;
    uint32_t start_ = 0;
    uint32_t activityAt_ = 0;
    uint32_t lastChange_ = 0;
    uint32_t now_ = 0;
    Timestamp utc_ = 0;
    PollSchedule demoSchedule_;
    std::vector<ui::Point> chartPoints_;
    std::array<std::vector<ui::Point>, 3> tickerPoints_;
    const Candle* chartSource_ = nullptr;
    size_t chartCount_ = 0;
    Timestamp chartVersion_ = -1;
    AssetId chartAsset_ = AssetId::Count;
    HistoryRange chartRange_ = HistoryRange::Count;
#if defined(BEAR_WATCH_QA) || defined(BEAR_WATCH_LIVE_QA)
    bool renderCache_ = true;
#else
    static constexpr bool renderCache_ = true;
#endif
};
}  // namespace bear
