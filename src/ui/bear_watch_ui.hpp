#pragma once

#include "app/appearance.h"

#include <cstddef>
#include <cstdint>

namespace bear::ui {

enum class Screen { Boot, Chart, Ticker };
enum class Action { SelectRange, SelectAsset, SwipeUp, SwipeDown, ChartCursor, ToggleChart };

using ActionHandler = void (*)(Action action, int32_t value);

struct Palette {
    uint32_t up = kGainColor;
    uint32_t down = kLossColor;
};

struct Point {
    int64_t timestamp = 0;  // Unix seconds
    double price = 0;
    double open = 0;
    double high = 0;
    double low = 0;
};

struct TickerRow {
    const char *symbol = "";
    const char *name = "";
    const char *price = "";
    const char *change = "";
    int changeDirection = 0;
    const char *status = "";
    const char *venue = "";
    const Point *sparkline = nullptr;
    std::size_t sparklineCount = 0;
};

struct Frame {
    Screen screen = Screen::Boot;
    Palette palette;
    bool dimmed = false;
    bool candles = false;
    bool dailyBars = false;
    const char* timeZone = "Etc/UTC";
    int selectedRange = 0;  // 1D, 1W, 3M, 1Y
    int selectedAsset = -1;  // Visible ticker row, -1 when offscreen
    int cursor = -1;
    const char *symbol = "";
    const char *price = "";
    const char *change = "";
    int changeDirection = 0;
    const char *clock = "";
    const char *status = "";
    const char *quoteTime = "";
    const char *span = "";
    const char *emptyText = "";
    const char *cursorTime = "";
    const char *cursorPrice = "";
    int64_t spanStart = 0;
    int64_t spanEnd = 0;
    bool hasPriorClose = false;
    double priorClose = 0;
    bool replay = false;
    Point replayFrom;
    Point replayTo;
    TickerRow ticker[3];
    bool tickerShowsVenue = true;
    bool tickerShowsSparklines = true;
    const Point *points = nullptr;
    std::size_t pointCount = 0;

    bool sessionSummary() const { return dailyBars && selectedRange == 0; }
};

// The frame and strings may be released after render returns.
void init(ActionHandler handler);
void render(const Frame &frame);

}  // namespace bear::ui
