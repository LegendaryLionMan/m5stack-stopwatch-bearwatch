#include <Arduino.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <lvgl.h>
#ifdef BEAR_WATCH_LIVE_QA
#include <esp_heap_caps.h>
#include <mbedtls/base64.h>
#endif
#include <ctime>
#include <algorithm>
#include <cstring>

#include "app/watch.h"
#include "hw/device_display.h"
#include "hw/device_feedback.h"
#include "hw/display_motion.h"
#include "hw/quotes.h"
#include "hw/setup.h"
#include "perf_bench.h"

namespace {
using namespace bear;
namespace device = bear::device;

#if defined(BEAR_WATCH_QA) || defined(BEAR_WATCH_LIVE_QA)
uint32_t qaRestartAt = 0;
#endif
#ifdef BEAR_WATCH_QA
Watch app(true);
#else
Watch app;
#endif
Config config;
PollSchedule schedule;
bool ready = false;
bool linked = false;
bool wantHotspot = false;
uint32_t hotspotCloseAt = 0;
bool suppressLeft = false;
bool suppressRight = false;
bool suppressTouch = false;
uint32_t touchBlockedUntil = 0;
bool lastDim = false;
bool orientationKnown = false;
bool faceUpright = false;
uint8_t brightness = watch::hw::kActiveBrightness;
uint32_t shakeWakes = 0;
bool wifiFailure = false;
uint32_t rightPressed = 0;
uint32_t lastTick = 0;
uint32_t nowMs = 0;
uint32_t waitUntil = 0;
uint32_t lastNetworkBurst = 0;
uint32_t firstClockFailure = 0;
uint32_t hapticSecondAt = 0;
unsigned generation = 1;
unsigned failures = 0;
Timestamp eodChecked[kAssetCount]{};
std::array<std::array<uint32_t, kHistoryRangeCount>, kAssetCount> historyFailures{};
size_t nextQuoteStart = 0;
lv_obj_t* portalPanel = nullptr;
lv_obj_t* portalText = nullptr;
lv_obj_t* diagnosticPattern = nullptr;
uint32_t testUntil = 0;
uint32_t telemetryDue = 0;
uint32_t splashAt = 0;
device::StartupDiagnostics startup;

bool passed(uint32_t now, uint32_t deadline) {
    return !deadline || static_cast<int32_t>(now - deadline) >= 0;
}

void setBrightness(uint8_t value) {
    if (brightness == value) return;
    M5.Display.setBrightness(value);
    brightness = value;
}

void active() {
    if (lastDim) {
        if (getCpuFrequencyMhz() != 240) setCpuFrequencyMhz(240);
        setBrightness(watch::hw::kActiveBrightness);
    }
    app.activity(nowMs);
}

void playMove(const AlarmEvent& event) {
    app.trigger(event);
    if (!app.ringing()) return;
    active();
    if (event.changePercent < 0) {
        watch::hw::trigger_haptic_pulse(600);
        if (config.sound) watch::hw::trigger_tone(440, 400);
    } else {
        watch::hw::trigger_haptic_pulse(150);
        hapticSecondAt = nowMs + 300;
        if (config.sound) watch::hw::trigger_tone(880, 150);
    }
}

bool silence() {
    if (!app.acknowledge()) return false;
    hapticSecondAt = 0;
    watch::hw::stop_all_feedback();
    return true;
}

void touch(ui::Action action, int32_t value) {
    const bool chartControl = action == ui::Action::SelectRange || action == ui::Action::ToggleChart;
    if (device::hotspotActive() ||
        (!chartControl && (suppressTouch || !passed(nowMs, touchBlockedUntil)))) return;
    const bool wasCandles = app.candleChart();
    app.touch(action, value, nowMs);
    if (app.candleChart() != wasCandles) {
        auto next = config;
        next.chartStyle = app.candleChart() ? "candles" : "line";
        if (device::saveSettings(next)) {
            config = std::move(next);
            device::logDeviceEvent(device::DeviceEvent::SettingsSaved);
        } else {
            app.configure(config);
            device::logDeviceEvent(device::DeviceEvent::SettingsSaveFailed);
        }
    }
    if (!app.dimmed()) active();
}

void pollControls() {
    if (M5.BtnA.wasReleased()) suppressLeft = false;
    if (M5.BtnA.wasPressed()) {
        if (app.ringing() || app.dimmed() || device::hotspotActive()) {
            silence();
            active();
            suppressLeft = true;
        }
        if (!suppressLeft) app.left(nowMs);
    }

    if (M5.BtnB.wasPressed()) {
        rightPressed = nowMs;
        suppressRight = app.ringing() || app.dimmed();
        if (suppressRight) { silence(); active(); }
    }
    if (M5.BtnB.isPressed() && !suppressRight && nowMs - rightPressed >= 1500) {
        wantHotspot = !device::hotspotActive();
        if (!wantHotspot) hotspotCloseAt = nowMs + 50;
        suppressRight = true;
        active();
    }
    if (M5.BtnB.wasReleased()) {
        if (!suppressRight && !device::hotspotActive() && !wantHotspot) app.right(nowMs);
        suppressRight = false;
    }

    const auto& pointer = M5.Touch.getDetail();
    if (pointer.wasPressed()) {
        suppressTouch = app.dimmed();
        if (suppressTouch) active();
    }
    if (pointer.wasReleased() && suppressTouch) {
        // LVGL reads the release after the hardware update in this iteration.
        suppressTouch = false;
        touchBlockedUntil = nowMs + 35;
    }
    const auto imu = watch::hw::poll_feedback(nowMs, app.dimmed());
    orientationKnown = imu.orientation_known;
    faceUpright = imu.upright;
    const bool shakeWake = app.dimmed() && config.shakeToWake && imu.shake_triggered;
    if (shakeWake) ++shakeWakes;
    if (imu.tilt_wake_triggered || shakeWake) {
        active();
#ifdef BEAR_WATCH_QA
        Serial.println(shakeWake ? "[QA] shake wake" : "[QA] wrist raise");
#endif
    }
    if (hapticSecondAt && passed(nowMs, hapticSecondAt)) {
        hapticSecondAt = 0;
        watch::hw::trigger_haptic_pulse(150);
        if (config.sound) watch::hw::trigger_tone(880, 150);
    }
}

void buildPortalOverlay() {
    portalPanel = lv_obj_create(lv_layer_top());
    lv_obj_set_size(portalPanel, 328, 226);
    lv_obj_center(portalPanel);
    lv_obj_set_style_bg_color(portalPanel, lv_color_hex(0x121923), 0);
    lv_obj_set_style_border_color(portalPanel, lv_color_hex(0x304251), 0);
    lv_obj_set_style_border_width(portalPanel, 2, 0);
    lv_obj_set_style_radius(portalPanel, 20, 0);
    lv_obj_remove_flag(portalPanel, LV_OBJ_FLAG_SCROLLABLE);
    portalText = lv_label_create(portalPanel);
    lv_obj_set_style_text_color(portalText, lv_color_hex(0xE5EBF0), 0);
    lv_obj_set_style_text_align(portalText, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(portalText, &lv_font_montserrat_16, 0);
    lv_obj_center(portalText);
    lv_obj_add_flag(portalPanel, LV_OBJ_FLAG_HIDDEN);
}

const char* sourceLabel(device::Provider provider) {
    switch (provider) {
        case device::Provider::Coinbase: return "Coinbase spot";
        case device::Provider::Alpaca: return "Alpaca IEX";
        case device::Provider::Twelve: return "Twelve Data";
        case device::Provider::Eod: return "EODHD";
        case device::Provider::None: return nullptr;
    }
    return nullptr;
}

void buildDiagnosticPattern() {
    diagnosticPattern = lv_obj_create(lv_layer_top());
    lv_obj_set_size(diagnosticPattern, LV_PCT(100), LV_PCT(100));
    lv_obj_center(diagnosticPattern);
    lv_obj_set_style_radius(diagnosticPattern, 0, 0);
    lv_obj_set_style_border_width(diagnosticPattern, 0, 0);
    lv_obj_set_style_pad_all(diagnosticPattern, 0, 0);
    lv_obj_set_style_bg_color(diagnosticPattern, lv_color_hex(0x080B10), 0);
    lv_obj_set_scrollable(diagnosticPattern, false);
    auto* title = lv_label_create(diagnosticPattern);
    lv_label_set_text(title, "DISPLAY TEST");
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_22, 0);
    lv_obj_align(title, LV_ALIGN_CENTER, 0, -88);
    constexpr uint32_t colors[] = {0xFF3030, 0x32E849, 0x3465FF, 0xFFFFFF};
    for (unsigned i = 0; i < 4; ++i) {
        auto* swatch = lv_obj_create(diagnosticPattern);
        lv_obj_remove_style_all(swatch);
        lv_obj_set_size(swatch, 72, 116);
        lv_obj_align(swatch, LV_ALIGN_CENTER, -114 + static_cast<int>(i) * 76, 0);
        lv_obj_set_style_bg_color(swatch, lv_color_hex(colors[i]), 0);
        lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, 0);
        lv_obj_set_scrollable(swatch, false);
    }
    lv_obj_set_hidden(diagnosticPattern, true);
}

device::DeviceTestResult testDevice(device::DeviceTest test) {
    if (!passed(nowMs, testUntil) || app.ringing()) return device::DeviceTestResult::Busy;
    if (test == device::DeviceTest::Speaker && !watch::hw::speaker_available())
        return device::DeviceTestResult::Unavailable;
    active();
    switch (test) {
        case device::DeviceTest::Display:
            lv_obj_move_foreground(diagnosticPattern);
            lv_obj_set_hidden(diagnosticPattern, false);
            testUntil = nowMs + 3000;
            break;
        case device::DeviceTest::Haptic:
            watch::hw::trigger_haptic_pulse(260);
            testUntil = nowMs + 450;
            break;
        case device::DeviceTest::Speaker:
            watch::hw::trigger_tone(740, 220);
            testUntil = nowMs + 450;
            break;
    }
    return device::DeviceTestResult::Started;
}

void recordStartup() {
    startup.elapsedMs = nowMs - splashAt;
    startup.ticker = app.ticker();
    startup.pending = app.startupNeedsData();
    if (!app.order().empty()) {
        startup.chartLoaded = !app.market().historyState(app.selectedAsset(), app.selectedRange()).candles.empty();
    }
    for (const auto id : app.order()) {
        if (app.market().state(id).quote) ++startup.quoteCount;
    }
    if (!kDailyChartOnly && startup.ticker && config.sparklines) {
        const auto end = std::min(static_cast<int>(app.order().size()), app.top() + Watch::kTickerRows);
        for (int row = app.top(); row < end; ++row) {
            if (!app.market().historyState(app.order()[row], HistoryRange::Week).candles.empty())
                ++startup.visibleSparklines;
        }
    }
    telemetryDue = nowMs;
}

void serviceDiagnostics() {
    if (testUntil && passed(nowMs, testUntil)) {
        lv_obj_set_hidden(diagnosticPattern, true);
        testUntil = 0;
    }
    if (!passed(nowMs, telemetryDue)) return;
    telemetryDue = nowMs + 1000;
    device::DeviceDiagnostics diagnostic;
    diagnostic.batteryPercent = M5.Power.getBatteryLevel();
    diagnostic.imuAvailable = watch::hw::imu_available();
    diagnostic.orientationKnown = orientationKnown;
    diagnostic.upright = faceUpright;
    diagnostic.brightness = brightness;
    diagnostic.shakeWakes = shakeWakes;
    diagnostic.startup = startup;
#ifndef BEAR_WATCH_QA
    auto source = device::Provider::None;
    for (const auto id : app.order()) {
        const auto current = device::provider(app.market().instrument(id), config);
        if (current != device::Provider::None) {
            if (source == device::Provider::None) source = current;
            else if (source != current) diagnostic.feed = "Multiple feeds";
        }
        const auto& state = app.market().state(id);
        if (state.quote) {
            ++diagnostic.quoteCount;
            diagnostic.latestQuoteUtc = std::max(diagnostic.latestQuoteUtc, state.quote->timestamp);
        }
    }
    if (!diagnostic.feed) {
        diagnostic.feed = sourceLabel(source);
        if (!diagnostic.feed) diagnostic.feed = "No live feed";
    }
#endif
    device::setDeviceDiagnostics(diagnostic);
}

void refreshFeedTypes() {
    for (const auto id : app.order()) {
        auto inst = app.market().instrument(id);
        inst.feed = device::feed(inst, config);
        const char* source = sourceLabel(device::provider(inst, config));
        inst.sourceLabel = source ? source : "";
        app.market().setInstrument(id, std::move(inst));
    }
}

bool updateSettings(Config value, std::string& error) {
    if (!device::rosterWithinBudget(value)) {
        error = "quote_budget_exceeded";
        return false;
    }
    if (!device::saveSettings(value, true)) {
        error = "storage_failed";
        return false;
    }
    const bool connectionChanged = value.ssid != config.ssid || value.password != config.password ||
                            value.twelveData != config.twelveData || value.eodhd != config.eodhd ||
                            value.alpacaKey != config.alpacaKey || value.alpacaSecret != config.alpacaSecret;
    const bool watcherChanged = value.watchlist != config.watchlist;
    silence();
    config = std::move(value);
    app.configure(config);
#ifndef BEAR_WATCH_QA
    refreshFeedTypes();
    if (connectionChanged || watcherChanged) {
        ++generation;
        schedule.reset();
        waitUntil = 0;
        for (auto& poll : eodChecked) poll = 0;
        historyFailures = {};
        linked = false;
        wifiFailure = false;
        for (const auto id : app.order()) app.market().failQuote(id);
    }
#endif
    return true;
}

void serviceHotspot() {
    if (wantHotspot && !device::hotspotActive() && !device::quoteWorkerBusy()) {
        if (device::startHotspot()) {
            const auto& credentials = device::hotspot();
            lv_label_set_text_fmt(portalText, "BEAR WATCH SETUP\n\n%s\nPassword  %s\nKey  %s\n\n192.168.4.1\nHold Right to close", credentials.ssid,
                                  credentials.password, credentials.token);
            lv_obj_remove_flag(portalPanel, LV_OBJ_FLAG_HIDDEN);
            linked = false;
            app.market().beginCycle(0);
            for (auto id : app.order()) app.market().failQuote(id);
        } else {
            Serial.println("[setup] unable to start hotspot");
        }
        wantHotspot = false;
    }
    if (hotspotCloseAt && passed(nowMs, hotspotCloseAt)) {
        device::stopHotspot();
        lv_obj_add_flag(portalPanel, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(portalText, "");
        schedule.reset();
        waitUntil = 0;
        hotspotCloseAt = 0;
    }
}

#ifndef BEAR_WATCH_QA
bool configured() {
    if (config.ssid.empty() || !device::rosterWithinBudget(config)) return false;
    return std::any_of(app.order().begin(), app.order().end(), [](AssetId id) {
        return device::provider(app.market().instrument(id), config) != device::Provider::None;
    });
}

void applyBatch(device::Result& result) {
    if (result.generation != generation) return;
    const bool previous = linked;
    linked = result.connected && result.validTime;
    if (linked != previous) {
        device::logDeviceEvent(linked ? device::DeviceEvent::MarketOnline : device::DeviceEvent::MarketOffline);
    }
    wifiFailure = !linked || result.throttled;
    Timestamp utc = linked ? static_cast<Timestamp>(time(nullptr)) : 0;
    const bool retryStartupClock = app.starting() && result.connected && !result.validTime && failures == 0;
    if (retryStartupClock) {
        // Keep opening requests pending for one more clock sync attempt on a working Wi-Fi link.
        ++failures;
        waitUntil = nowMs + 1000;
        firstClockFailure = nowMs;
        schedule.reset();
        wifiFailure = false;
    } else if (wifiFailure) {
        const uint32_t delayMs = result.throttled ? 300000 :
                       std::min(300000UL, 15000UL << std::min(failures, 4U));
        ++failures;
        waitUntil = nowMs + delayMs;
        schedule.reset();
        app.market().beginCycle(utc);
        for (const auto id : app.order()) app.market().failQuote(id);
        app.market().finishCycle();
    } else {
        failures = 0;
        waitUntil = 0;
        if (!result.prices.empty()) {
            // The first burst can start before the clock is trusted. Keep its next poll aligned.
            if (app.starting()) schedule.takeDue(utc);
            const auto genesis = result.prices.front().receivedAt;
            app.market().beginCycle(genesis);
            for (auto& item : result.prices) {
                const auto& instrument = app.market().instrument(item.slot);
                if (device::provider(instrument, config) == device::Provider::Eod) {
                    app.market().setHistory(item.slot, HistoryRange::Day, std::move(item.dailyHistory), utc);
                }
                if (!item.quote || !app.market().acceptQuote(item.slot, *item.quote, item.receivedAt))
                    app.market().failQuote(item.slot);
                else if (instrument.feed == FeedType::EndOfDay)
                    eodChecked[static_cast<size_t>(item.slot)] = utc;
            }
            if (!app.ringing()) {
                if (auto alarm = app.market().finishCycle(); alarm && !app.starting()) playMove(*alarm);
            }
        }
        if (result.history) {
            const auto& job = *result.history;
            auto& failureAt = historyFailures[static_cast<size_t>(job.slot)][static_cast<size_t>(job.range)];
            if (!result.candles.empty() && app.market().setHistory(job.slot, job.range,
                                                                   std::move(result.candles), utc)) {
                failureAt = 0;
            } else {
                app.market().failHistory(job.slot, job.range);
                failureAt = nowMs;
            }
        }
    }
    Serial.printf("[market] wifi=%s utc=%s quotes=%u history=%s\n", result.connected ? "ok" : "failed",
                  result.validTime ? "ok" : "unsynced", static_cast<unsigned>(result.prices.size()),
                  result.history ? rangeName(static_cast<int>(result.history->range)) : "none");
    app.refresh();
}

void driveMarket(Timestamp utc) {
    if (auto batch = device::takeQuotes()) applyBatch(*batch);
    if (device::hotspotActive() || wantHotspot || config.ssid.empty() ||
        device::quoteWorkerBusy() || !passed(nowMs, waitUntil)) return;
    const bool marketConfigured = configured();
    if (!marketConfigured && utc > 0) return;

    device::Request request;
    request.config = config;
    request.generation = generation;
    const bool due = utc > 0 ? schedule.takeDue(utc) : passed(nowMs, firstClockFailure);
    if (due && marketConfigured) {
        const auto& roster = app.order();
        for (size_t offset = 0; offset < roster.size(); ++offset) {
            const auto id = roster[(nextQuoteStart + offset) % roster.size()];
            const auto& item = app.market().instrument(id);
            if (device::provider(item, config) == device::Provider::None) continue;
            if (item.feed == FeedType::EndOfDay) {
                if (utc && eodChecked[static_cast<size_t>(id)] &&
                    utc - eodChecked[static_cast<size_t>(id)] < 24 * 60 * 60) continue;
            } else if (utc && !eligibleForPolling(item, utc)) {
                const auto& old = app.market().state(id);
                if (old.quote && utc - old.receivedAt < 24 * 60 * 60) continue;
            }
            request.prices.push_back({id, item});
        }
        ++nextQuoteStart;
    }

    const auto considerHistory = [&](AssetId id, HistoryRange range) {
        if (kDailyChartOnly && range != HistoryRange::Day) return;
        const auto& item = app.market().instrument(id);
        if (device::provider(item, config) == device::Provider::None ||
            (device::provider(item, config) == device::Provider::Eod && range == HistoryRange::Day)) return;
        const auto failureAt = historyFailures[static_cast<size_t>(id)][static_cast<size_t>(range)];
        const bool endOfDay = item.feed == FeedType::EndOfDay;
        if (failureAt && nowMs - failureAt < (endOfDay ? 3600000U : 300000U)) return;
        const auto& past = app.market().historyState(id, range);
        const Timestamp ttl = range == HistoryRange::Day ? 300 : range == HistoryRange::Week ? 7200 : 86400;
        const bool daily = endOfDay || range == HistoryRange::ThreeMonths || range == HistoryRange::Year;
        const bool expired = utc > 0 && (daily ? utc / 86400 != past.fetchedAt / 86400 : utc - past.fetchedAt >= ttl);
        if (past.candles.empty() || expired)
            request.history = device::PriceJob{id, item, range};
    };
    const bool historySlot = !lastNetworkBurst || nowMs - lastNetworkBurst >= 65000;
    static AssetId previousAsset = AssetId::Count;
    static HistoryRange previousRange = HistoryRange::Count;
    const auto selected = app.selectedAsset();
    const auto range = app.selectedRange();
    const bool selectionChanged = selected != previousAsset || range != previousRange;
    const bool selectionSlot = selectionChanged && (!lastNetworkBurst || nowMs - lastNetworkBurst >= 2000);
    if (marketConfigured && app.starting()) {
        if (app.startupHistoryPending(selected, range)) considerHistory(selected, range);
        if (!kDailyChartOnly && app.ticker() && config.sparklines && !request.history) {
            const int end = std::min(static_cast<int>(app.order().size()), app.top() + Watch::kTickerRows);
            for (int row = app.top(); row < end && !request.history; ++row) {
                const auto id = app.order()[row];
                if (app.startupHistoryPending(id, HistoryRange::Week)) considerHistory(id, HistoryRange::Week);
            }
        }
        request.historyFirst = !app.ticker();
    } else if (marketConfigured && (historySlot || due || selectionSlot)) {
        previousAsset = selected;
        previousRange = range;
        considerHistory(selected, range);
        if (!kDailyChartOnly) {
            if (!request.history && (historySlot || due) && range != HistoryRange::Year)
                considerHistory(app.selectedAsset(), HistoryRange::Year);
            if (historySlot && !request.history)
                for (const auto id : app.order()) {
                    considerHistory(id, HistoryRange::Year);
                    if (request.history) break;
                }
            if (!request.history && (historySlot || due) && config.sparklines)
                for (const auto id : app.order()) {
                    considerHistory(id, HistoryRange::Week);
                    if (request.history) break;
                }
        }
    }
    // After setup Wi-Fi, cached closed-market quotes can leave this poll with no data work.
    // Reconnect the station without refreshing those quotes.
    const bool needsConnection = due && (!utc || (marketConfigured && !linked));
    if (!request.prices.empty() || request.history || needsConnection) {
        if (device::launchQuotes(std::move(request))) {
            lastNetworkBurst = nowMs;
            firstClockFailure = nowMs + 60000;
        } else {
            schedule.reset();
            waitUntil = nowMs + 3000;
        }
    }
}
#endif

#ifdef BEAR_WATCH_LIVE_QA
constexpr size_t kCaptureChunk = 768;
std::unique_ptr<uint8_t, decltype(&heap_caps_free)> frameCapture{nullptr, heap_caps_free};
size_t frameCaptureSize = 0;

bool captureCommand(const char* name, JsonObjectConst request, JsonObject response) {
    if (strcmp(name, "release_capture") == 0) {
        frameCaptureSize = 0;
        frameCapture.reset();
        response["qa"].to<JsonObject>();
        return true;
    }
    if (strcmp(name, "capture") == 0) {
        const int width = M5.Display.width();
        const int height = M5.Display.height();
        const auto bytes = static_cast<size_t>(width) * height * sizeof(uint16_t);
        frameCaptureSize = 0;
        frameCapture.reset();
        frameCapture.reset(static_cast<uint8_t*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
        app.paint();
        if (!frameCapture || !watch::hw::capture_display_frame(frameCapture.get(), bytes)) {
            frameCapture.reset();
            return false;
        }
        frameCaptureSize = bytes;
        auto out = response["qa"].to<JsonObject>();
        out["width"] = width;
        out["height"] = height;
        out["bytes"] = bytes;
        out["chunkBytes"] = kCaptureChunk;
        return true;
    }

    const auto offset = request["offset"] | frameCaptureSize;
    if (!frameCapture || offset >= frameCaptureSize) return false;
    const auto bytes = std::min(kCaptureChunk, frameCaptureSize - offset);
    unsigned char encoded[kCaptureChunk / 3 * 4 + 1];
    size_t used = 0;
    if (mbedtls_base64_encode(encoded, sizeof(encoded), &used, frameCapture.get() + offset, bytes) != 0)
        return false;
    auto out = response["qa"].to<JsonObject>();
    out["offset"] = offset;
    out["data"] = std::string(reinterpret_cast<const char*>(encoded), used);
    return true;
}
#endif

#if defined(BEAR_WATCH_QA) || defined(BEAR_WATCH_LIVE_QA)
bool qaCommand(JsonObjectConst request, JsonObject response) {
    const char* step = request["step"] | "status";
#ifdef BEAR_WATCH_LIVE_QA
    if (strcmp(step, "capture") == 0 || strcmp(step, "capture_chunk") == 0 || strcmp(step, "release_capture") == 0)
        return captureCommand(step, request, response);
#endif
    if (strcmp(step, "left") == 0) app.left(nowMs);
    else if (strcmp(step, "right") == 0) app.right(nowMs);
    else if (strcmp(step, "raise") == 0) active();
    else if (strcmp(step, "ack") == 0) silence();
    else if (strcmp(step, "range") == 0)
        app.touch(ui::Action::SelectRange, request["value"] | 0, nowMs);
    else if (strcmp(step, "swipe") == 0)
        app.touch(ui::Action::SwipeUp, 0, nowMs);
    else if (strcmp(step, "row") == 0)
        app.touch(ui::Action::SelectAsset, request["value"] | 0, nowMs);
    else if (strcmp(step, "up") == 0 || strcmp(step, "down") == 0) {
        const auto utc = 1796659200 + nowMs / 1000;
        const double end = strcmp(step, "up") == 0 ? 104 : 96;
        playMove({app.selectedAsset(), utc - 600, utc, 100, end, end - 100});
    } else if (strcmp(step, "bench_reset") == 0) {
        app.useRenderCache(request["cache"] | true);
        watch::bench::reset();
    } else if (strcmp(step, "cursor") == 0) {
        app.touch(ui::Action::ChartCursor, request["value"] | 0, nowMs);
    } else if (strcmp(step, "reboot") == 0) {
        qaRestartAt = nowMs + 250;
    } else if (strcmp(step, "hotspot_on") == 0) {
        wantHotspot = true;
    } else if (strcmp(step, "hotspot_off") == 0) {
        hotspotCloseAt = nowMs + 50;
    } else if (strcmp(step, "status") != 0) {
        return false;
    }
    const auto selected = app.resume();
    const auto stats = watch::bench::snapshot();
    auto out = response["qa"].to<JsonObject>();
    out["symbol"] = selected.selected.symbol;
    out["venue"] = selected.selected.venue;
    out["screen"] = app.ticker() ? "ticker" : "chart";
    out["dimmed"] = app.dimmed();
    out["starting"] = app.starting();
    out["imu"] = watch::hw::imu_available();
    out["hotspot"] = device::hotspotActive();
    out["alarm"] = app.ringing();
    out["range"] = rangeName(static_cast<int>(app.selectedRange()));
    out["savedRange"] = rangeName(selected.range);
    out["dailyChartOnly"] = kDailyChartOnly;
    out["palette"] = config.palette;
    out["panelWidth"] = M5.Display.width();
    out["panelHeight"] = M5.Display.height();
    out["battery"] = M5.Power.getBatteryLevel();
    out["heapFree"] = ESP.getFreeHeap();
    out["heapMin"] = ESP.getMinFreeHeap();
    out["loopAvgUs"] = stats.loop_avg_us;
    out["drawAvgUs"] = stats.draw_avg_us;
    out["drawMaxUs"] = stats.draw_max_us;
    out["drawCount"] = stats.draw_count;
    out["flushAvgUs"] = stats.flush_avg_us;
    out["fps"] = stats.flush_fps;
    return true;
}
#endif
}  // namespace

void setup() {
    // Buffer a complete setup frame plus the next delimiter during a USB burst.
    Serial.setRxBufferSize(8192);
    Serial.setTxBufferSize(2048);
    Serial.begin(115200);
    Serial.println("[boot] Bear Watch");
    setenv("TZ", "UTC0", 1);
    tzset();
    if (!watch::hw::begin_display()) return;
    watch::hw::FeedbackSettings feedback;
    feedback.speaker_enabled = true;
    feedback.hourly_chime = false;
    watch::hw::begin_feedback(feedback);
    M5.BtnA.setDebounceThresh(8);
    M5.BtnB.setDebounceThresh(8);
    M5.BtnB.setHoldThresh(1500);
    bear::ui::init(touch);
    buildPortalOverlay();
    buildDiagnosticPattern();
    config = defaultConfig();
    if (device::loadSettings(config) == device::SettingsLoad::Failed) {
        device::logDeviceEvent(device::DeviceEvent::SettingsLoadFailed);
        Serial.println("[nvs] saved settings could not be restored");
    }
    Resume restored;
    const bool haveResume = device::loadResume(restored);
    nowMs = lastTick = splashAt = millis();
    app.start(nowMs, config, haveResume ? &restored : nullptr);
#ifndef BEAR_WATCH_QA
    refreshFeedTypes();
#endif
    WiFi.persistent(false);
    device::initQuotes();
#if defined(BEAR_WATCH_QA) || defined(BEAR_WATCH_LIVE_QA)
    device::beginSetup(&config, updateSettings, qaCommand, testDevice);
#else
    device::beginSetup(&config, updateSettings, nullptr, testDevice);
#endif
    device::logDeviceEvent(device::DeviceEvent::Boot);
    ready = true;
}

void loop() {
    if (!ready) { delay(100); return; }
    const auto elapsedAt = micros();
    nowMs = millis();
    lv_tick_inc(nowMs - lastTick);
    lastTick = nowMs;
    watch::hw::poll_display();
    pollControls();
    serviceHotspot();
    serviceDiagnostics();
    const bool wasStarting = app.starting();
#if defined(BEAR_WATCH_QA) || defined(BEAR_WATCH_LIVE_QA)
    if (qaRestartAt && passed(nowMs, qaRestartAt)) { Serial.flush(); ESP.restart(); }
#endif
#ifdef BEAR_WATCH_QA
    const auto utc = static_cast<Timestamp>(1796659200 + nowMs / 1000);
    device::serviceSetup(true, true);
    app.setConnection(!device::hotspotActive(), device::hotspotActive());
    app.tick(nowMs, utc);
#else
    const auto utc = device::syncClockTrusted() ? static_cast<Timestamp>(time(nullptr)) : 0;
    driveMarket(utc);
    const bool marketConfigured = configured();
    const bool hotspot = device::hotspotActive();
    device::serviceSetup(linked, marketConfigured);
    app.setConnection(linked, hotspot, marketConfigured);
    app.tick(nowMs, utc, marketConfigured && !wifiFailure && !wantHotspot && !hotspot);
#endif
    if (wasStarting && !app.starting()) recordStartup();
    if (app.dimmed() != lastDim) {
        lastDim = app.dimmed();
        setCpuFrequencyMhz(lastDim ? 80 : 240);
    }
    const bool standby = lastDim && !device::hotspotActive() && !testUntil;
    setBrightness(watch::hw::displayBrightness(standby, config.displayMode == "upright",
                                               orientationKnown, faceUpright));
    if (app.resumeDue(nowMs) && !device::saveResume(app.resume())) {
        device::logDeviceEvent(device::DeviceEvent::ResumeSaveFailed);
        Serial.println("[nvs] session save failed");
    }
    const auto draw = micros();
    if (app.paint()) watch::bench::record_draw(micros() - draw, 2);
    const auto refresh = micros();
    const auto idle = lv_timer_handler();
    watch::bench::record_lvgl(micros() - refresh);
    watch::bench::record_loop(micros() - elapsedAt);
    delay(lastDim ? std::clamp<uint32_t>(idle, 2, 12) : 1);
}
