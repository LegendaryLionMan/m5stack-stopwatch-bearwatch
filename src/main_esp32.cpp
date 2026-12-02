#include <Arduino.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <lvgl.h>
#include <ctime>
#include <algorithm>
#include <cstring>

#include "app/watch.h"
#include "hw/device_display.h"
#include "hw/device_feedback.h"
#include "hw/quotes.h"
#include "hw/setup.h"
#include "perf_bench.h"

namespace {
using namespace bear;
namespace device = bear::device;

#ifdef BEAR_WATCH_QA
uint32_t qaRestartAt = 0;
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

bool passed(uint32_t now, uint32_t deadline) {
    return !deadline || static_cast<int32_t>(now - deadline) >= 0;
}

void active() {
    if (lastDim) {
        if (getCpuFrequencyMhz() != 240) setCpuFrequencyMhz(240);
        M5.Display.setBrightness(160);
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
    if (suppressTouch || !passed(nowMs, touchBlockedUntil) || device::hotspotActive()) return;
    app.touch(action, value, nowMs);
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
    if (imu.tilt_wake_triggered) {
        active();
#ifdef BEAR_WATCH_QA
        Serial.println("[QA] wrist raise");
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

void refreshFeedTypes() {
    for (const auto id : app.order()) {
        auto inst = app.market().instrument(id);
        inst.feed = device::feed(inst, config);
        app.market().setInstrument(id, std::move(inst));
    }
}

bool updateSettings(Config value, std::string& error) {
    if (!device::rosterWithinBudget(value)) {
        error = "quote_budget_exceeded";
        return false;
    }
    if (!device::saveSettings(value)) {
        error = "storage_failed";
        return false;
    }
    const bool connectionChanged = value.ssid != config.ssid || value.password != config.password ||
                            value.twelveData != config.twelveData || value.eodhd != config.eodhd;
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
    return !config.ssid.empty() && device::rosterWithinBudget(config) &&
        (!config.twelveData.empty() || !config.eodhd.empty());
}

void applyBatch(device::Result& result) {
    if (result.generation != generation) return;
    linked = result.connected && result.validTime;
    wifiFailure = !linked || result.throttled;
    Timestamp utc = linked ? static_cast<Timestamp>(time(nullptr)) : 0;
    if (wifiFailure) {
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
            const auto genesis = result.prices.front().receivedAt;
            app.market().beginCycle(genesis);
            for (auto& item : result.prices) {
                if (!item.quote || !app.market().acceptQuote(item.slot, *item.quote, item.receivedAt))
                    app.market().failQuote(item.slot);
                else if (app.market().instrument(item.slot).feed == FeedType::EndOfDay)
                    eodChecked[static_cast<size_t>(item.slot)] = utc;
            }
            if (!app.ringing()) {
                if (auto alarm = app.market().finishCycle()) playMove(*alarm);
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
    if (device::hotspotActive() || wantHotspot || !configured() ||
        device::quoteWorkerBusy() || !passed(nowMs, waitUntil)) return;

    device::Request request;
    request.config = config;
    request.generation = generation;
    const bool due = utc > 0 ? schedule.takeDue(utc) : passed(nowMs, firstClockFailure);
    if (due) {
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
        const auto& item = app.market().instrument(id);
        if (device::provider(item, config) == device::Provider::None ||
            (item.feed == FeedType::EndOfDay && range == HistoryRange::Day)) return;
        const auto failureAt = historyFailures[static_cast<size_t>(id)][static_cast<size_t>(range)];
        if (failureAt && nowMs - failureAt < 300000) return;
        const auto& past = app.market().historyState(id, range);
        const Timestamp ttl = range == HistoryRange::Day ? 300 : range == HistoryRange::Week ? 7200 : 86400;
        const bool daily = range == HistoryRange::ThreeMonths || range == HistoryRange::Year;
        const bool expired = utc > 0 && (daily ? utc / 86400 != past.fetchedAt / 86400 : utc - past.fetchedAt >= ttl);
        if (past.candles.empty() || expired)
            request.history = device::PriceJob{id, item, range};
    };
    const bool historySlot = !lastNetworkBurst || nowMs - lastNetworkBurst >= 65000;
    if (historySlot || due) {
        considerHistory(app.selectedAsset(), app.selectedRange());
        if (!request.history && app.selectedRange() != HistoryRange::Year)
            considerHistory(app.selectedAsset(), HistoryRange::Year);
        if (historySlot && !request.history)
            for (const auto id : app.order()) {
                considerHistory(id, HistoryRange::Year);
                if (request.history) break;
            }
        if (!request.history && config.sparklines)
            for (const auto id : app.order()) {
                considerHistory(id, HistoryRange::Week);
                if (request.history) break;
            }
    }
    if (!request.prices.empty() || request.history || (!utc && due)) {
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

#ifdef BEAR_WATCH_QA
bool qaCommand(JsonObjectConst request, JsonObject response) {
    const char* step = request["step"] | "status";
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
    out["screen"] = app.ticker() ? "ticker" : "chart";
    out["dimmed"] = app.dimmed();
    out["imu"] = watch::hw::imu_available();
    out["hotspot"] = device::hotspotActive();
    out["alarm"] = app.ringing();
    out["range"] = rangeName(selected.range);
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
    Serial.setRxBufferSize(2048);
    Serial.setTxBufferSize(2048);
    Serial.begin(115200);
    Serial.println("[boot] Bear Watch");
    setenv("TZ", "UTC0", 1);
    tzset();
    lv_init();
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
    config = defaultConfig();
    device::loadSettings(config);
    Resume restored;
    const bool haveResume = device::loadResume(restored);
    nowMs = lastTick = millis();
    app.start(nowMs, config, haveResume ? &restored : nullptr);
#ifndef BEAR_WATCH_QA
    refreshFeedTypes();
#endif
    WiFi.persistent(false);
    device::initQuotes();
#ifdef BEAR_WATCH_QA
    device::beginSetup(&config, updateSettings, qaCommand);
#else
    device::beginSetup(&config, updateSettings);
#endif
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
#ifdef BEAR_WATCH_QA
    const auto utc = static_cast<Timestamp>(1796659200 + nowMs / 1000);
    device::serviceSetup(true, true);
    if (qaRestartAt && passed(nowMs, qaRestartAt)) { Serial.flush(); ESP.restart(); }
    app.setConnection(!device::hotspotActive(), device::hotspotActive());
#else
    const auto utc = device::syncClockTrusted() ? static_cast<Timestamp>(time(nullptr)) : 0;
    driveMarket(utc);
    device::serviceSetup(linked, configured());
    app.setConnection(linked, device::hotspotActive(), configured());
#endif
    app.tick(nowMs, utc);
    if (app.dimmed() != lastDim) {
        lastDim = app.dimmed();
        if (lastDim) {
            M5.Display.setBrightness(28);
            setCpuFrequencyMhz(80);
        } else {
            setCpuFrequencyMhz(240);
            M5.Display.setBrightness(160);
        }
    }
    if (app.resumeDue(nowMs) && !device::saveResume(app.resume()))
        Serial.println("[nvs] session save failed");
    const auto draw = micros();
    if (app.paint()) watch::bench::record_draw(micros() - draw, 2);
    const auto refresh = micros();
    const auto idle = lv_timer_handler();
    watch::bench::record_lvgl(micros() - refresh);
    watch::bench::record_loop(micros() - elapsedAt);
    delay(lastDim ? std::clamp<uint32_t>(idle, 2, 12) : 1);
}
