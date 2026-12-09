#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#ifdef ARDUINO_ARCH_ESP32
#include <esp_heap_caps.h>
#include <cstdlib>
#endif

namespace bear {

using Timestamp = std::int64_t;

constexpr Timestamp kPollInterval = 5 * 60;
constexpr Timestamp kQuoteStaleAfter = 10 * 60;
constexpr Timestamp kAlarmMaxQuoteAge = 5 * 60;
constexpr Timestamp kAlarmCooldown = 15 * 60;

enum class AssetId : std::uint8_t {
    Aapl, Ibm, BtcUsd, EthUsd, Dax, Abec, Amz,
    Extra1, Extra2, Extra3, Extra4, Extra5, Count
};
enum class AssetType : std::uint8_t { Stock, Crypto, Index, Etf, Unknown };
enum class FeedType : std::uint8_t { Realtime, Delayed, EndOfDay, LiveDisplayOnly };
enum class HistoryRange : std::uint8_t { Day, Week, ThreeMonths, Year, Count };
enum class SessionState : std::uint8_t { Unknown, Open, Closed, AlwaysOpen };
enum class QuoteState : std::uint8_t { Unavailable, Fresh, Delayed, Stale, Closed, Failed };

constexpr std::size_t kAssetCount = static_cast<std::size_t>(AssetId::Count);
constexpr std::size_t kHistoryRangeCount = static_cast<std::size_t>(HistoryRange::Count);

struct Instrument {
    std::string identity;
    std::string ticker;
    std::string venue;
    std::string currency;
    AssetType type = AssetType::Unknown;
    std::string name;
    std::string isin;
    FeedType feed = FeedType::Realtime;
    std::string sourceLabel = {};
};

struct Candle {
    Timestamp time = 0;
    double open = 0;
    double high = 0;
    double low = 0;
    double close = 0;
};

#ifdef ARDUINO_ARCH_ESP32
// Keep the long history cache out of Wi-Fi and TLS's internal-memory budget.
template <typename T>
struct HistoryAllocator {
    using value_type = T;
    HistoryAllocator() noexcept = default;
    template <typename U> HistoryAllocator(const HistoryAllocator<U>&) noexcept {}
    T* allocate(std::size_t count) {
        auto* bytes = heap_caps_malloc(count * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!bytes) std::abort();
        return static_cast<T*>(bytes);
    }
    void deallocate(T* pointer, std::size_t) noexcept { heap_caps_free(pointer); }
    template <typename U> bool operator==(const HistoryAllocator<U>&) const noexcept { return true; }
    template <typename U> bool operator!=(const HistoryAllocator<U>&) const noexcept { return false; }
};
using CandleSeries = std::vector<Candle, HistoryAllocator<Candle>>;
#else
using CandleSeries = std::vector<Candle>;
#endif

struct Quote {
    double price = 0;
    double dailyChangePercent = 0;
    Timestamp timestamp = 0;
    SessionState session = SessionState::Unknown;
    Timestamp sessionId = 0;
    bool hasDailyChange = false;
    double previousClose = 0;
    bool hasPreviousClose = false;
};

struct AlarmSettings {
    static constexpr double kMinPercent = 0.1;
    static constexpr double kMaxPercent = 50;
    static constexpr int kMinWindowMinutes = 10;
    static constexpr int kMaxWindowMinutes = 60;

    double thresholdPercent = 3;
    int windowMinutes = 15;
    bool enabled = true;
};

struct AlarmEvent {
    AssetId asset = AssetId::Aapl;
    Timestamp fromTime = 0;
    Timestamp toTime = 0;
    double fromPrice = 0;
    double toPrice = 0;
    double changePercent = 0;
};

struct HistoryState {
    CandleSeries candles;
    Timestamp fetchedAt = 0;
    bool lastRequestFailed = false;
};

struct AssetState {
    std::optional<Quote> quote;
    Timestamp receivedAt = 0;
    bool lastRequestFailed = false;
    std::array<HistoryState, kHistoryRangeCount> histories;
};

const std::array<Instrument, kAssetCount>& instruments();
const Instrument& instrument(AssetId id);
const char* historyRangeLabel(HistoryRange range);

SessionState marketSession(const Instrument& asset, Timestamp now);
SessionState marketSession(AssetId id, Timestamp now);
Timestamp marketSessionId(const Instrument& asset, Timestamp now);
Timestamp latestMarketSessionId(const Instrument& asset, Timestamp now);
Timestamp previousCloseDay(const Instrument& asset, Timestamp quoteTime);
bool eligibleForPolling(const Instrument& asset, Timestamp now);
bool eligibleForPolling(AssetId id, Timestamp now);

class PollSchedule {
public:
    bool takeDue(Timestamp now);
    Timestamp nextDue() const { return nextDue_; }
    void reset();

private:
    Timestamp nextDue_ = 0;
    Timestamp lastChecked_ = 0;
};

class MarketModel {
public:
    MarketModel();

    const Instrument& instrument(AssetId id) const;
    void setInstrument(AssetId id, Instrument asset);
    const AssetState& state(AssetId id) const;
    const HistoryState& historyState(AssetId id, HistoryRange range) const;
    const CandleSeries& history(AssetId id, HistoryRange range) const;
    bool setHistory(AssetId id, HistoryRange range, CandleSeries candles,
                    Timestamp fetchedAt = 0);
    void failHistory(AssetId id, HistoryRange range);
    QuoteState quoteState(AssetId id, Timestamp now) const;
    std::optional<Timestamp> quoteAge(AssetId id, Timestamp now) const;

    void beginCycle(Timestamp now);
    bool acceptQuote(AssetId id, Quote quote, Timestamp receivedAt);
    void failQuote(AssetId id);
    std::optional<AlarmEvent> finishCycle();

    void setAlarmSettings(AlarmSettings settings);
    const AlarmSettings& alarmSettings() const { return alarmSettings_; }
    const std::optional<AlarmEvent>& lastAlarm() const { return lastAlarm_; }

private:
    struct AlarmSample {
        Timestamp time;
        double price;
    };

    struct AlarmState {
        std::vector<AlarmSample> samples;
        Timestamp sessionId = 0;
        Timestamp lastTriggeredAt = 0;
        std::optional<AlarmEvent> candidate;
        Timestamp candidateReceivedAt = 0;
    };

    void clearSamples(AssetId id);
    void updateAlarm(AssetId id, const Quote& quote, Timestamp receivedAt);
    void updateDailyChange(AssetId id);


    std::array<Instrument, kAssetCount> instruments_;
    std::array<AssetState, kAssetCount> states_;
    std::array<AlarmState, kAssetCount> alarms_;
    AlarmSettings alarmSettings_;
    std::optional<AlarmEvent> lastAlarm_;
};

}  // namespace bear
