#include "hw/quotes.h"
#include "app/chart_mode.h"
#include "hw/provider_time.h"
#include "hw/twelve_quote.h"
#include "provider_roots.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <esp_sntp.h>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>

#if __has_include("watch_config.h")
#include "watch_config.h"
#endif
#ifndef BEAR_TWELVE_DISPLAY
#define BEAR_TWELVE_DISPLAY ""
#endif
#ifndef BEAR_TWELVE_REALTIME
#define BEAR_TWELVE_REALTIME ""
#endif
#ifndef BEAR_EOD_DISPLAY
#define BEAR_EOD_DISPLAY "INDEXDB:DAX,XFRA:ABEC,XFRA:AMZ"
#endif
#ifndef BEAR_TWELVE_PER_MINUTE
#define BEAR_TWELVE_PER_MINUTE 0
#endif
#ifndef BEAR_TWELVE_PER_DAY
#define BEAR_TWELVE_PER_DAY 0
#endif
#ifndef BEAR_COINBASE_PERSONAL
#define BEAR_COINBASE_PERSONAL 0
#endif

namespace bear::device {
namespace {
constexpr size_t kBodyLimit = 96 * 1024;
constexpr char kCoinbaseProducts[] = "https://api.exchange.coinbase.com/products/";
constexpr char kAlpacaStocks[] = "https://data.alpaca.markets/v2/stocks/";
constexpr char kEodRoute[] = "https://eodhd.com/api/eod/";
constexpr unsigned kEodFreeDailyBudget = 16;
constexpr uint32_t kWifiLimitMs = 10500;
constexpr uint32_t kBurstBudgetMs = 30000;
constexpr int kRequestTimeoutMs = 3500;
constexpr unsigned kMinuteAllowance = BEAR_TWELVE_PER_MINUTE * 4U / 5U;
constexpr unsigned kDayAllowance = BEAR_TWELVE_PER_DAY * 4U / 5U;
struct CreditWindow {
    Timestamp minute = -1;
    Timestamp day = -1;
    unsigned minuteUsed = 0;
    unsigned dayUsed = 0;

    bool reserve(Timestamp now) {
        if (now / 60 != minute) { minute = now / 60; minuteUsed = 0; }
        if (now / 86400 != day) { day = now / 86400; dayUsed = 0; }
        if (!kMinuteAllowance || minuteUsed >= kMinuteAllowance ||
            (kDayAllowance && dayUsed >= kDayAllowance)) return false;
        ++minuteUsed;
        ++dayUsed;
        return true;
    }
};
CreditWindow credits;
Timestamp eodDay = -1;
unsigned eodCalls = 0;
std::atomic<bool> clockTrusted{false};
std::atomic<bool> workerBusy{false};
QueueHandle_t results = nullptr;

void onTimeSync(timeval*) { clockTrusted.store(true); }

bool permitted(const char* policy, const Instrument& inst) {
    const std::string entry = inst.venue + ":" + inst.ticker;
    const char* begin = policy;
    while (*begin) {
        const char* end = strchr(begin, ',');
        if (!end) return begin == entry;
        if (entry.size() == static_cast<size_t>(end - begin) &&
            std::memcmp(begin, entry.data(), entry.size()) == 0) return true;
        begin = end + 1;
    }
    return false;
}

bool eodIdentity(const Instrument& inst) {
    return (inst.ticker == "DAX" && inst.venue == "INDEXDB") ||
           (inst.venue == "XFRA" && (inst.ticker == "ABEC" || inst.ticker == "AMZ"));
}

const char* coinbaseProduct(const Instrument& inst) {
    if (inst.type != AssetType::Crypto || inst.venue != "AGG" || inst.currency != "USD") return nullptr;
    if (inst.ticker == "BTC/USD") return "BTC-USD";
    if (inst.ticker == "ETH/USD") return "ETH-USD";
    return nullptr;
}

class Body final : public Stream {
public:
    Body() : bytes_(static_cast<char*>(heap_caps_malloc(kBodyLimit + 1,
                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT))) {}
    ~Body() override { heap_caps_free(bytes_); }
    char* data() {
        if (bytes_) bytes_[size_] = '\0';
        return bytes_;
    }
    size_t size() const { return size_; }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override {}
    size_t write(uint8_t value) override { return write(&value, 1); }
    size_t write(const uint8_t* buffer, size_t size) override {
        if (!bytes_ || size > kBodyLimit - size_) { setWriteError(); return 0; }
        std::memcpy(bytes_ + size_, buffer, size);
        size_ += size;
        return size;
    }
private:
    char* bytes_;
    size_t size_ = 0;
};

class JsonPsram final : public ArduinoJson::Allocator {
public:
    void* allocate(size_t size) override {
        return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    void deallocate(void* pointer) override { heap_caps_free(pointer); }
    void* reallocate(void* pointer, size_t size) override {
        return heap_caps_realloc(pointer, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
};

bool getJson(WiFiClientSecure& tls, const std::string& url, JsonDocument& doc,
             const JsonDocument& filter, bool& throttled, const Config* alpaca = nullptr) {
    if (url.compare(0, sizeof("https://api.twelvedata.com/") - 1, "https://api.twelvedata.com/") == 0 &&
        !credits.reserve(static_cast<Timestamp>(time(nullptr)))) {
        throttled = true;
        return false;
    }
    if (url.compare(0, sizeof(kEodRoute) - 1, kEodRoute) == 0) {
        const auto today = static_cast<Timestamp>(time(nullptr)) / 86400;
        if (today != eodDay) { eodDay = today; eodCalls = 0; }
        if (eodCalls >= kEodFreeDailyBudget) return false;
        ++eodCalls;
    }
    HTTPClient http;
    http.setConnectTimeout(kRequestTimeoutMs);
    http.setTimeout(kRequestTimeoutMs);
    if (!http.begin(tls, url.c_str())) return false;
    if (url.compare(0, sizeof(kCoinbaseProducts) - 1, kCoinbaseProducts) == 0)
        http.addHeader("Cache-Control", "no-cache");
    if (alpaca && url.compare(0, sizeof(kAlpacaStocks) - 1, kAlpacaStocks) == 0) {
        http.addHeader("APCA-API-KEY-ID", alpaca->alpacaKey.c_str());
        http.addHeader("APCA-API-SECRET-KEY", alpaca->alpacaSecret.c_str());
    }
    const int code = http.GET();
    throttled = throttled || code == 429;
    if (code != 200 || http.getSize() > static_cast<int>(kBodyLimit)) return false;
    Body body;
    if (!body.data() || http.writeToStream(&body) <= 0 || body.getWriteError()) return false;
    if (deserializeJson(doc, body.data(), body.size(), DeserializationOption::Filter(filter),
                        DeserializationOption::NestingLimit(8))) return false;
    const auto status = doc["status"] | "";
    return strcmp(status, "error") != 0;
}

std::string twIdentity(const Instrument& inst) {
    if (inst.ticker == "DAX" && inst.venue == "INDEXDB") return "isin=DE0008469008";
    std::string key = "symbol=" + inst.ticker;
    if (inst.venue != "AGG") key += "&mic_code=" + inst.venue;
    return key;
}

bool twVerified(JsonObjectConst result, const Instrument& inst) {
    const char* ticker = result["symbol"] | "";
    const char* mic = result["mic_code"] | "";
    const char* currency = result["currency"] | "";
    if (inst.ticker != ticker || inst.currency != currency) return false;
    return inst.venue == "AGG" || inst.venue == "INDEXDB" || inst.venue == mic;
}

Timestamp fromUtc(const char* date) {
    if (!date) return 0;
    tm value{};
    if (!strptime(date, "%Y-%m-%d %H:%M:%S", &value)) {
        value = {};
        if (!strptime(date, "%Y-%m-%d", &value)) return 0;
    }
    // Firmware time zone is UTC.
    return static_cast<Timestamp>(mktime(&value));
}

double number(JsonVariantConst value) {
    if (value.is<const char*>()) {
        const char* start = value.as<const char*>();
        char* end = nullptr;
        const double parsed = std::strtod(start, &end);
        return end && end != start && *end == '\0' ? parsed : 0;
    }
    return value.as<double>();
}

std::string isoUtc(Timestamp timestamp) {
    const auto seconds = static_cast<time_t>(timestamp);
    std::tm utc{};
    char result[21];
    if (!gmtime_r(&seconds, &utc) ||
        !std::strftime(result, sizeof(result), "%Y-%m-%dT%H:%M:%SZ", &utc)) return {};
    return result;
}

double coinbasePreviousClose(WiFiClientSecure& tls, const char* product, Timestamp quoteTime) {
    struct DailyReference {
        Timestamp day = 0;
        Timestamp retryAfter = 0;
        double close = 0;
    };
    static std::array<DailyReference, 2> cache;
    auto& reference = cache[strcmp(product, "BTC-USD") == 0 ? 0 : 1];
    constexpr Timestamp daySeconds = 86400;
    const auto day = quoteTime - quoteTime % daySeconds;
    if (reference.day != day) reference = {day, 0, 0};
    const auto now = static_cast<Timestamp>(time(nullptr));
    if (reference.close > 0 || now < reference.retryAfter) return reference.close;
    reference.retryAfter = now + 900;

    const auto start = isoUtc(day - daySeconds);
    const auto end = isoUtc(day);
    if (start.empty() || end.empty()) return 0;
    const std::string url = std::string(kCoinbaseProducts) + product +
                            "/candles?granularity=86400&start=" + start + "&end=" + end;
    JsonDocument filter;
    filter.to<JsonArray>().add(true);
    JsonDocument doc;
    bool referenceThrottled = false;
    if (!getJson(tls, url, doc, filter, referenceThrottled)) return 0;
    for (JsonArrayConst row : doc.as<JsonArrayConst>()) {
        if (row.size() < 5 || row[0].as<Timestamp>() != day - daySeconds) continue;
        const auto close = number(row[4]);
        if (std::isfinite(close) && close > 0) reference.close = close;
        break;
    }
    return reference.close;
}

std::optional<Quote> coinbaseQuote(WiFiClientSecure& tls, const Instrument& inst, bool& throttled) {
    const auto* product = coinbaseProduct(inst);
    if (!product) return {};
    const std::string url = std::string(kCoinbaseProducts) + product + "/ticker";
    JsonDocument filter;
    filter["price"] = true;
    filter["time"] = true;
    filter["trade_id"] = true;
    JsonDocument doc;
    if (!getJson(tls, url, doc, filter, throttled) || !doc["trade_id"].as<uint64_t>()) return {};

    Quote quote;
    quote.price = number(doc["price"]);
    quote.timestamp = parseIsoUtc(doc["time"] | "");
    if (!std::isfinite(quote.price) || quote.price <= 0 || quote.timestamp <= 0 ||
        quote.timestamp > static_cast<Timestamp>(time(nullptr))) return {};
    quote.session = SessionState::AlwaysOpen;
    quote.sessionId = marketSessionId(inst, quote.timestamp);
    if (kDailyChartOnly) {
        quote.previousClose = coinbasePreviousClose(tls, product, quote.timestamp);
        quote.hasPreviousClose = quote.previousClose > 0;
    }
    return quote;
}

CandleSeries coinbaseHistory(WiFiClientSecure& tls, const PriceJob& job, Timestamp now,
                            bool& throttled) {
    const auto* product = coinbaseProduct(job.instrument);
    const auto slot = static_cast<unsigned>(job.range);
    if (!product || slot >= static_cast<unsigned>(HistoryRange::Count)) return {};
    constexpr Timestamp intervals[] = {300, 3600, 86400, 86400};
    constexpr Timestamp days[] = {1, 7, 93, 366};
    const Timestamp interval = intervals[slot];
    const Timestamp end = now - now % interval;
    const Timestamp first = end - days[slot] * 86400;
    const std::string url = std::string(kCoinbaseProducts) + product + "/candles?granularity=" +
                            std::to_string(interval);
    CandleSeries candles;
    candles.reserve(static_cast<size_t>((end - first) / interval));
    JsonDocument filter;
    filter.to<JsonArray>().add(true);
    JsonPsram allocator;
    // Coinbase rejects requests above 300 buckets and can include rows at or outside the request boundaries.
    for (Timestamp start = first; start < end;) {
        const auto stop = std::min(end, start + 299 * interval);
        const auto rangeStart = isoUtc(start);
        const auto rangeEnd = isoUtc(stop);
        if (rangeStart.empty() || rangeEnd.empty()) return {};
        JsonDocument doc(&allocator);
        if (!getJson(tls, url + "&start=" + rangeStart + "&end=" + rangeEnd, doc, filter, throttled)) return {};
        const auto previousSize = candles.size();
        for (JsonArrayConst row : doc.as<JsonArrayConst>()) {
            if (row.size() < 5) continue;
            const auto stamp = row[0].as<Timestamp>();
            if (stamp < start || stamp >= stop || stamp % interval != 0) continue;
            candles.push_back({stamp, number(row[3]), number(row[2]), number(row[1]), number(row[4])});
        }
        if (candles.size() == previousSize) return {};
        start = stop;
    }
    return candles;
}

std::optional<Quote> alpacaQuote(WiFiClientSecure& tls, const Config& config, const Instrument& inst,
                                  bool& throttled) {
    JsonDocument filter;
    filter["latestTrade"]["p"] = true;
    filter["latestTrade"]["t"] = true;
    filter["prevDailyBar"]["c"] = true;
    JsonDocument doc;
    const auto url = std::string(kAlpacaStocks) + inst.ticker + "/snapshot?feed=iex";
    if (!getJson(tls, url, doc, filter, throttled, &config)) return {};
    Quote quote;
    const auto now = static_cast<Timestamp>(time(nullptr));
    quote.price = number(doc["latestTrade"]["p"]);
    quote.timestamp = parseIsoUtc(doc["latestTrade"]["t"] | "");
    if (!std::isfinite(quote.price) || quote.price <= 0 || quote.timestamp <= 0 || quote.timestamp > now)
        return {};
    quote.session = marketSession(inst, now);
    quote.sessionId = marketSessionId(inst, quote.timestamp);
    quote.previousClose = number(doc["prevDailyBar"]["c"]);
    if (std::isfinite(quote.previousClose) && quote.previousClose > 0) {
        quote.hasPreviousClose = true;
        quote.dailyChangePercent = (quote.price / quote.previousClose - 1) * 100;
        quote.hasDailyChange = true;
    }
    return quote;
}

CandleSeries alpacaHistory(WiFiClientSecure& tls, const Config& config, const PriceJob& job,
                           Timestamp now, bool& throttled) {
    constexpr const char* intervals[] = {"5Min", "30Min", "1Day", "1Day"};
    constexpr Timestamp days[] = {1, 7, 93, 366};
    const auto index = static_cast<size_t>(job.range);
    if (index >= kHistoryRangeCount) return {};
    const auto opening = index == 0 ? latestMarketSessionId(job.instrument, now) : 0;
    const auto first = opening ? opening : now - days[index] * 86400;
    const auto start = isoUtc(first);
    const auto stop = isoUtc(now);
    if (start.empty() || stop.empty()) return {};

    JsonDocument filter;
    filter["symbol"] = true;
    auto fields = filter["bars"].to<JsonArray>().add<JsonObject>();
    for (const char* field : {"t", "o", "h", "l", "c"}) fields[field] = true;
    JsonPsram allocator;
    JsonDocument doc(&allocator);
    const auto url = std::string(kAlpacaStocks) + job.instrument.ticker +
                     "/bars?feed=iex&adjustment=raw&limit=370&timeframe=" + intervals[index] +
                     "&start=" + start + "&end=" + stop;
    if (!getJson(tls, url, doc, filter, throttled, &config) ||
        job.instrument.ticker != (doc["symbol"] | "")) return {};

    CandleSeries candles;
    const auto rows = doc["bars"].as<JsonArrayConst>();
    candles.reserve(std::min<size_t>(rows.size(), 370));
    for (JsonObjectConst bar : rows) {
        if (candles.size() == 370) break;
        const auto stamp = parseIsoUtc(bar["t"] | "");
        if (stamp < first || stamp > now ||
            (opening && marketSessionId(job.instrument, stamp) != opening)) continue;
        candles.push_back({stamp, number(bar["o"]), number(bar["h"]), number(bar["l"]), number(bar["c"])});
    }
    return candles;
}

JsonDocument historyFilter(bool eod) {
    JsonDocument result;
    auto add = [](JsonObject object, const char* timestamp) {
        object[timestamp] = true;
        for (const char* field : {"open", "high", "low", "close"}) object[field] = true;
    };
    if (eod) {
        add(result.to<JsonArray>().add<JsonObject>(), "date");
    } else {
        result["status"] = true;
        auto meta = result["meta"].to<JsonObject>();
        for (const char* field : {"symbol", "mic_code", "currency"}) meta[field] = true;
        add(result["values"].to<JsonArray>().add<JsonObject>(), "datetime");
    }
    return result;
}

CandleSeries historyFor(WiFiClientSecure& tls, const Config& config, const PriceJob& job,
                               Timestamp now, bool& throttled) {
    const auto source = provider(job.instrument, config);
    if (source == Provider::Coinbase) return coinbaseHistory(tls, job, now, throttled);
    if (source == Provider::Alpaca) return alpacaHistory(tls, config, job, now, throttled);
    const bool eod = source == Provider::Eod;
    const bool dailyOnly = feed(job.instrument, config) == FeedType::EndOfDay;
    if (source == Provider::None) return {};
    constexpr const char* intervals[] = {"5min", "30min", "1day", "1day"};
    constexpr int lookbacks[] = {3, 7, 93, 366};
    constexpr unsigned limits[] = {295, 340, 98, 370};
    const unsigned slot = static_cast<unsigned>(dailyOnly && job.range == HistoryRange::Day
                                                ? HistoryRange::Week : job.range);
    if (slot > 3) return {};
    char start[19];
    const auto date = static_cast<time_t>(now - static_cast<Timestamp>(lookbacks[slot]) * 86400);
    tm dateValue{};
    gmtime_r(&date, &dateValue);
    if (!std::strftime(start, sizeof(start), "%Y-%m-%d", &dateValue)) return {};
    std::string url;
    if (eod) {
        const auto ticker = job.instrument.venue == "INDEXDB" ? std::string("GDAXI.INDX") :
                            job.instrument.ticker + ".F";
        url = kEodRoute + ticker +
              "?fmt=json&period=d&from=" + start + "&api_token=" + config.eodhd;
    } else {
        url = "https://api.twelvedata.com/time_series?" + twIdentity(job.instrument) +
              "&interval=" + (dailyOnly ? "1day" : intervals[slot]) + "&outputsize=" +
              std::to_string(limits[slot]) + "&timezone=UTC&prepost=false&adjust=none&apikey=" +
              config.twelveData;
    }
    JsonPsram allocator;
    JsonDocument doc(&allocator);
    if (!getJson(tls, url, doc, historyFilter(eod), throttled)) return {};
    if (!eod && !twVerified(doc["meta"].as<JsonObjectConst>(), job.instrument)) return {};
    auto rows = eod ? doc.as<JsonArrayConst>() : doc["values"].as<JsonArrayConst>();
    CandleSeries candles;
    candles.reserve(std::min<size_t>(rows.size(), 370));
    const Timestamp historySession = latestMarketSessionId(job.instrument, now);
    for (JsonObjectConst item : rows) {
        if (candles.size() == 370) break;
        const Timestamp timestamp = fromUtc(item[eod ? "date" : "datetime"].as<const char*>());
        if (timestamp <= 0) continue;
        if (!dailyOnly && job.range == HistoryRange::Day) {
            if (job.instrument.type == AssetType::Crypto) {
                if (timestamp < now - 86400 || timestamp > now) continue;
            } else if (marketSessionId(job.instrument, timestamp) != historySession) {
                if (!candles.empty()) break;
                continue;
            }
        } else if (timestamp < now - static_cast<Timestamp>(lookbacks[slot]) * 86400) {
            continue;
        }
        candles.push_back({timestamp, number(item["open"]), number(item["high"]),
                           number(item["low"]), number(item["close"])});
    }
    return candles;
}

std::optional<Quote> fetchQuote(WiFiClientSecure& tls, const Config& config, const PriceJob& job,
                                 bool& throttled, CandleSeries& dailyHistory) {
    const auto source = provider(job.instrument, config);
    const auto freshness = feed(job.instrument, config);
    if (source == Provider::None) return {};
    if (source == Provider::Coinbase) return coinbaseQuote(tls, job.instrument, throttled);
    if (source == Provider::Alpaca) return alpacaQuote(tls, config, job.instrument, throttled);
    if (source == Provider::Eod) {
        auto historyJob = job;
        historyJob.range = HistoryRange::Week;
        auto data = historyFor(tls, config, historyJob, time(nullptr), throttled);
        if (data.empty()) return {};
        const auto& current = data.back();
        Quote quote;
        quote.price = current.close;
        quote.timestamp = current.time;
        quote.session = SessionState::Closed;
        if (data.size() >= 2 && data[data.size() - 2].close > 0) {
            quote.previousClose = data[data.size() - 2].close;
            quote.hasPreviousClose = true;
            quote.dailyChangePercent = (quote.price / quote.previousClose - 1) * 100;
            quote.hasDailyChange = true;
        }
        dailyHistory = std::move(data);
        return quote;
    }
    const std::string url = "https://api.twelvedata.com/quote?" + twIdentity(job.instrument) +
                            (freshness == FeedType::EndOfDay ? "&interval=1day" : "&interval=1min") +
                            "&prepost=false&timezone=UTC&apikey=" + config.twelveData;
    JsonDocument filter;
    for (const char* field : {"symbol", "mic_code", "currency", "close", "timestamp",
                              "is_market_open", "previous_close", "status"})
        filter[field] = true;
    JsonDocument doc;
    if (!getJson(tls, url, doc, filter, throttled) || !twVerified(doc.as<JsonObjectConst>(), job.instrument)) return {};
    const auto open = doc["is_market_open"];
    const auto marketOpen = open.is<bool>() ? std::optional<bool>{open.as<bool>()} : std::nullopt;
    const auto now = static_cast<Timestamp>(time(nullptr));
    auto quote = twelveQuote(job.instrument, number(doc["close"]), doc["timestamp"].as<Timestamp>(),
                            marketOpen, now);
    if (quote && freshness == FeedType::EndOfDay) {
        quote->previousClose = number(doc["previous_close"]);
        quote->hasPreviousClose = std::isfinite(quote->previousClose) && quote->previousClose > 0;
    }
    return quote;
}

void loadTwelveReferences(WiFiClientSecure& tls, const Request& request, Result& result,
                          uint32_t burstStarted) {
    struct DailyReference {
        std::string identity;
        Timestamp day = 0;
        Timestamp retryAfter = 0;
        double close = 0;
    };
    static std::array<DailyReference, kAssetCount> cache;
    bool requested = false;
    const auto now = static_cast<Timestamp>(time(nullptr));
    for (std::size_t i = 0; i < result.prices.size(); ++i) {
        const auto& job = request.prices[i];
        auto& quote = result.prices[i].quote;
        if (!quote || quote->hasPreviousClose || provider(job.instrument, request.config) != Provider::Twelve ||
            feed(job.instrument, request.config) == FeedType::EndOfDay) continue;

        const auto day = previousCloseDay(job.instrument, quote->timestamp);
        if (day <= 0) continue;
        const auto identity = job.instrument.identity + ":" + job.instrument.currency;
        auto& reference = cache[static_cast<std::size_t>(job.slot)];
        if (reference.day != day || reference.identity != identity) reference = {identity, day};
        if (!reference.close && !requested && now >= reference.retryAfter &&
            millis() - burstStarted + kRequestTimeoutMs < kBurstBudgetMs) {
            requested = true;
            reference.retryAfter = now + kAlarmCooldown;
            const auto url = "https://api.twelvedata.com/time_series?" + twIdentity(job.instrument) +
                             "&interval=1day&outputsize=2&timezone=UTC&prepost=false&adjust=none&apikey=" +
                             request.config.twelveData;
            bool referenceThrottled = false;
            JsonDocument doc;
            if (getJson(tls, url, doc, historyFilter(false), referenceThrottled) &&
                twVerified(doc["meta"].as<JsonObjectConst>(), job.instrument)) {
                for (JsonObjectConst bar : doc["values"].as<JsonArrayConst>()) {
                    if (fromUtc(bar["datetime"].as<const char*>()) != day) continue;
                    const auto close = number(bar["close"]);
                    if (std::isfinite(close) && close > 0) reference.close = close;
                    break;
                }
            }
        }
        quote->previousClose = reference.close;
        quote->hasPreviousClose = reference.close > 0;
    }
}

void task(void* raw) {
    auto request = std::unique_ptr<Request>(static_cast<Request*>(raw));
    auto result = std::make_unique<Result>();
    result->generation = request->generation;
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    WiFi.begin(request->config.ssid.c_str(), request->config.password.c_str());
    auto connectAt = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - connectAt < kWifiLimitMs)
        vTaskDelay(pdMS_TO_TICKS(80));
    result->connected = WiFi.status() == WL_CONNECTED;
    if (result->connected && !clockTrusted.load()) {
        sntp_set_time_sync_notification_cb(onTimeSync);
        configTime(0, 0, "time.cloudflare.com", "pool.ntp.org", "time.google.com");
        const auto wait = millis();
        while (!clockTrusted.load() && millis() - wait < 4500)
            vTaskDelay(pdMS_TO_TICKS(75));
    }
    result->validTime = clockTrusted.load() && time(nullptr) >= 1704067200;
    if (result->connected && result->validTime) {
        WiFiClientSecure tls;
        tls.setCACert(kProviderRoots);
        tls.setHandshakeTimeout(5);
        const auto loadHistory = [&] {
            if (!request->history || result->throttled || millis() - connectAt >= kBurstBudgetMs) return;
            result->history = request->history;
            result->candles = historyFor(tls, request->config, *request->history, time(nullptr), result->throttled);
        };
        if (request->historyFirst) loadHistory();
        for (const auto& item : request->prices) {
            const bool exhausted = result->throttled || millis() - connectAt >= kBurstBudgetMs;
            CandleSeries dailyHistory;
            auto quote = exhausted ? std::optional<Quote>{} :
                fetchQuote(tls, request->config, item, result->throttled, dailyHistory);
            result->prices.push_back({item.slot, static_cast<Timestamp>(time(nullptr)), quote, std::move(dailyHistory)});
        }
        if (!request->historyFirst) loadHistory();
        if (kDailyChartOnly && !result->throttled) loadTwelveReferences(tls, *request, *result, connectAt);
    }
    WiFi.disconnect(false, false);
    WiFi.mode(WIFI_OFF);
    request.reset();
    auto* completed = result.release();
    if (xQueueSend(results, &completed, 0) != pdPASS) delete completed;
    workerBusy.store(false);
    vTaskDelete(nullptr);
}
}  // namespace

Provider provider(const Instrument& inst, const Config& config) {
    if (!config.twelveData.empty() && (permitted(BEAR_TWELVE_DISPLAY, inst) ||
                                     permitted(BEAR_TWELVE_REALTIME, inst)))
        return Provider::Twelve;
    if (!config.eodhd.empty() && eodIdentity(inst) && permitted(BEAR_EOD_DISPLAY, inst))
        return Provider::Eod;
    if (BEAR_COINBASE_PERSONAL && coinbaseProduct(inst)) return Provider::Coinbase;
    const std::string& venue = inst.venue;
    if (!config.alpacaKey.empty() && !config.alpacaSecret.empty() &&
        (venue == "XNAS" || venue == "XNGS" || venue == "XNYS" ||
         venue == "XASE" || venue == "BATS" || venue == "ARCX")) return Provider::Alpaca;
    return Provider::None;
}

FeedType feed(const Instrument& inst, const Config& config) {
    const auto source = provider(inst, config);
    if (source == Provider::Coinbase || source == Provider::Alpaca) return FeedType::LiveDisplayOnly;
    if (source == Provider::Eod || (source == Provider::Twelve && inst.venue == "XFRA" &&
                                   !permitted(BEAR_TWELVE_REALTIME, inst)))
        return FeedType::EndOfDay;
    return source == Provider::Twelve && permitted(BEAR_TWELVE_REALTIME, inst) ?
           FeedType::Realtime : FeedType::Delayed;
}

bool rosterWithinBudget(const Config& config) {
    size_t credits = 0, concurrent = 0;
    for (const auto& item : config.watchlist) {
        Instrument instrument;
        instrument.ticker = item.symbol;
        instrument.venue = item.venue;
        if (provider(instrument, config) != Provider::Twelve) continue;
        if (feed(instrument, config) == FeedType::EndOfDay) { credits += 4; continue; }
        ++concurrent;
        credits += item.venue == "AGG" ? 288 : item.venue == "XFRA" ? 168 :
                   item.venue == "INDEXDB" ? 103 : 79;
        if (kDailyChartOnly) ++credits;
    }
    constexpr unsigned dailyLimit = BEAR_TWELVE_PER_DAY;
    constexpr unsigned minuteLimit = BEAR_TWELVE_PER_MINUTE;
    return (concurrent == 0 && credits == 0) ||
           (minuteLimit && concurrent + 1 <= kMinuteAllowance &&
            (!dailyLimit || credits + 12 <= kDayAllowance));
}

void initQuotes() { results = xQueueCreate(1, sizeof(Result*)); }
bool syncClockTrusted() { return clockTrusted.load(); }
bool quoteWorkerBusy() { return workerBusy.load(); }

bool launchQuotes(Request request) {
    if (!results || workerBusy.exchange(true)) return false;
    auto* data = new Request(std::move(request));
    if (xTaskCreatePinnedToCore(task, "bear_market", 8192, data, 1, nullptr, 0) == pdPASS) return true;
    delete data;
    workerBusy.store(false);
    return false;
}

std::unique_ptr<Result> takeQuotes() {
    Result* value = nullptr;
    if (results && xQueueReceive(results, &value, 0) == pdTRUE) return std::unique_ptr<Result>(value);
    return {};
}
}  // namespace bear::device
