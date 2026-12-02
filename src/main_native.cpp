#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <lvgl.h>

#include "app/watch.h"
#include "app/display_time.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <vector>

namespace {
constexpr Uint32 kSize = 468;
constexpr bear::Timestamp kQaEpoch = 1796659200;
std::unique_ptr<bear::Watch> app;
lv_display_t* panel = nullptr;
uint32_t nowMs = 0;

void onTouch(bear::ui::Action action, int32_t value) {
    app->touch(action, value, nowMs);
}

bool createWindow() {
    SDL_SetMainReady();
    lv_init();
    panel = lv_sdl_window_create(kSize, kSize);
    if (!panel) return false;
    lv_sdl_window_set_title(panel, "Bear Watch");
    lv_sdl_mouse_create();
    bear::ui::init(onTouch);
    return true;
}

void frame(uint32_t value) {
    lv_tick_inc(value - nowMs);
    nowMs = value;
    app->tick(nowMs, kQaEpoch + value / 1000);
    app->paint();
    lv_timer_handler();
    lv_refr_now(panel);
}

bool writeShot(const std::filesystem::path& path) {
    frame(nowMs + 20);
    auto* renderer = static_cast<SDL_Renderer*>(lv_sdl_window_get_renderer(panel));
    if (!renderer) return false;
    std::vector<uint32_t> pixels(kSize * kSize);
    if (SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_ARGB8888,
                             pixels.data(), kSize * sizeof(uint32_t))) return false;
    auto* surface = SDL_CreateRGBSurfaceWithFormatFrom(pixels.data(), kSize, kSize, 32,
                                           kSize * sizeof(uint32_t), SDL_PIXELFORMAT_ARGB8888);
    if (!surface) return false;
    const int result = SDL_SaveBMP(surface, path.string().c_str());
    SDL_FreeSurface(surface);
    return result == 0;
}

int scenarios(const char* path) {
    std::filesystem::create_directories(path);
    const auto shot = [&](const char* file) {
        return writeShot(std::filesystem::path(path) / file);
    };
    bool ok = shot("01-boot.bmp");
    frame(700);
    ok &= shot("02-chart.bmp");
    app->touch(bear::ui::Action::SelectRange, 2, nowMs);
    app->touch(bear::ui::Action::ChartCursor, 9, nowMs);
    ok &= shot("03-cursor.bmp");
    app->left(nowMs);
    ok &= shot("04-ticker.bmp");
    app->touch(bear::ui::Action::SwipeUp, 0, nowMs);
    ok &= shot("05-ticker-scrolled.bmp");
    auto config = bear::defaultConfig();
    config.palette = "alternate";
    app->configure(config);
    ok &= shot("06-alternate.bmp");
    app->trigger({bear::AssetId::BtcUsd, kQaEpoch - 15 * 60, kQaEpoch,
                  59500, 61700, 3.697});
    ok &= shot("07-alert-replay.bmp");
    app->right(nowMs);
    app->touch(bear::ui::Action::SelectRange, 0, nowMs);
    app->setConnection(false);
    ok &= shot("08-offline.bmp");
    frame(nowMs + 20001);
    ok &= shot("09-dim.bmp");
    app->setConnection(true);
    app->activity(nowMs);
    app->touch(bear::ui::Action::ToggleChart, 0, nowMs);
    ok &= shot("10-candles.bmp");
    return ok ? 0 : 1;
}

int verify() {
    unsigned failures = 0;
    const auto check = [&](bool condition, const char* description) {
        std::printf("%s %s\n", condition ? "PASS" : "FAIL", description);
        if (!condition) ++failures;
    };
    auto cfg = bear::defaultConfig();
    frame(600);
    check(app->selectedAsset() == app->order().front() && !app->ticker(),
          "starts on first Chart");
    lv_indev_data_t scripted{};
    auto* input = lv_indev_create();
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(input, panel);
    lv_indev_set_user_data(input, &scripted);
    lv_indev_set_read_cb(input, [](lv_indev_t* device, lv_indev_data_t* data) {
        *data = *static_cast<lv_indev_data_t*>(lv_indev_get_user_data(device));
    });
    const auto tap = [&](int x, int y) {
        scripted.point = {x, y};
        scripted.state = LV_INDEV_STATE_PRESSED;
        lv_indev_read(input);
        scripted.state = LV_INDEV_STATE_RELEASED;
        lv_indev_read(input);
        frame(nowMs + 25);
    };
    for (const int range : {1, 3, 0, 2}) {
        tap(130 + 69 * range, 403);
        check(static_cast<int>(app->selectedRange()) == range, "real pointer selects range chip");
    }
    tap(100, 61);
    check(app->candleChart(), "real pointer switches to candlesticks");
    tap(100, 61);
    check(!app->candleChart(), "real pointer switches back to line");
    frame(nowMs + 20001);
    tap(268, 403);
    check(!app->dimmed() && app->selectedRange() == bear::HistoryRange::ThreeMonths,
          "one range tap wakes and selects from dim standby");
    lv_indev_delete(input);
    check(bear::displayTime(1796212800, "Europe/Zurich", "%H:%M", true) == "13:00 CET" &&
          bear::displayTime(1785585600, "Europe/Zurich", "%H:%M", true) == "14:00 CEST",
          "Zurich display time follows daylight saving");
    app->right(nowMs);
    check(app->selectedAsset() == app->order()[1] &&
          app->selectedRange() == bear::HistoryRange::ThreeMonths, "Right preserves range");
    app->left(nowMs);
    app->touch(bear::ui::Action::SwipeUp, 0, nowMs);
    check(app->ticker() && app->top() == 1, "ticker scrolls one row");
    app->touch(bear::ui::Action::SelectAsset, 1, nowMs);
    check(!app->ticker() && app->selectedAsset() == app->order()[2], "row tap opens Chart");
    frame(nowMs + 21000);
    check(app->dimmed(), "dims after inactivity");
    app->left(nowMs);
    check(!app->dimmed() && !app->ticker(), "dim wake consumes button");
    app->trigger({app->order()[0], kQaEpoch - 300, kQaEpoch, 100, 104, 4});
    app->right(nowMs);
    check(!app->ringing() && app->selectedAsset() == app->order()[0], "Right acknowledges without cycling");
    frame(22500);
    check(app->resumeDue(nowMs), "session persistence waits until navigation settles");
    bear::Config changed;
    std::string error;
    JsonDocument payload;
    deserializeJson(payload, R"({"version":1,"wifi":{"ssid":"test","password":"test-value"},"credentials":{"twelveData":"local-key"}})");
    check(bear::applySettings(payload.as<JsonObjectConst>(), cfg, changed, error), "valid configuration saves");
    JsonDocument rendered;
    bear::encodeSettings(rendered.to<JsonObject>(), changed);
    std::string stored;
    serializeJson(rendered, stored);
    check(stored.find("test-value") == std::string::npos && stored.find("local-key") == std::string::npos,
          "settings reads mask secrets");
    payload.clear();
    deserializeJson(payload, R"({"wifi":{"ssid":"other","password":""}})");
    check(bear::applySettings(payload.as<JsonObjectConst>(), changed, cfg, error) && cfg.password.empty(),
          "new SSID cannot reuse previous password");
    payload.clear();
    deserializeJson(payload, R"({"palette":"custom","upColor":"#141414"})");
    check(!bear::applySettings(payload.as<JsonObjectConst>(), cfg, changed, error), "custom palette contrast gate");
    payload.clear();
    deserializeJson(payload, R"({"watchlist":[{"symbol":"AMZ","venue":"XETR"}]})");
    check(!bear::applySettings(payload.as<JsonObjectConst>(), cfg, changed, error), "exact Frankfurt venue enforced");
    return failures ? 1 : 0;
}

bool handleKey(SDL_KeyboardEvent key) {
    if (key.repeat) return true;
    switch (key.keysym.sym) {
        case SDLK_ESCAPE: return false;
        case SDLK_LEFT: app->left(nowMs); break;
        case SDLK_RIGHT: app->right(nowMs); break;
        case SDLK_UP: app->touch(bear::ui::Action::SwipeDown, 0, nowMs); break;
        case SDLK_DOWN: app->touch(bear::ui::Action::SwipeUp, 0, nowMs); break;
        case SDLK_o: app->setConnection(false); break;
        case SDLK_r: app->activity(nowMs); break;
        case SDLK_p: writeShot("bear-watch.local.bmp"); break;
        case SDLK_a:
            app->trigger({app->selectedAsset(), kQaEpoch - 15 * 60, kQaEpoch, 100, 104, 4});
            break;
        default:
            if (key.keysym.sym >= SDLK_1 && key.keysym.sym <= SDLK_4)
                app->touch(bear::ui::Action::SelectRange, key.keysym.sym - SDLK_1, nowMs);
            break;
    }
    return true;
}
}  // namespace

int main(int argc, char** argv) {
    const bool qa = argc >= 2 && std::strncmp(argv[1], "--qa-", 5) == 0;
    if (qa) SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    if (!createWindow()) return 1;
    app = std::make_unique<bear::Watch>(true);
    app->start(0, bear::defaultConfig());
    if (argc == 2 && std::strcmp(argv[1], "--qa-tests") == 0) return verify();
    if (argc == 3 && std::strcmp(argv[1], "--qa-shots") == 0) return scenarios(argv[2]);

    const uint32_t start = SDL_GetTicks();
    bool running = true;
    while (running) {
        SDL_PumpEvents();
        SDL_Event event;
        while (SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_KEYDOWN, SDL_KEYDOWN) == 1) {
            if (!handleKey(event.key)) running = false;
        }
        if (SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_QUIT, SDL_QUIT) == 1) running = false;
        frame(SDL_GetTicks() - start);
        SDL_Delay(5);
    }
    return 0;
}
