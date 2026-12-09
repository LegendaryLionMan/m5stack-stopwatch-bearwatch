#include "ui/bear_watch_ui.hpp"
#include "ui/bear_mark.h"
#include "app/display_time.h"
#include "app/chart_mode.h"

#include <lvgl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace bear::ui {
namespace {

constexpr int kSize = 468;
constexpr int kSafeRadius = kSize * 95 / 200;
constexpr int kChartWidth = kSize;
constexpr int kChartHeight = kDailyChartOnly ? 226 : 210;
constexpr int kChartY = 137;
constexpr int kTickY = kChartY + kChartHeight + 5;
constexpr int kTickWidth = 60;
constexpr int kRangeX = 103;
constexpr int kRangeY = 372;
constexpr int kRangeStep = 67;
constexpr int kRangeWidth = 59;
constexpr int kRangeHeight = 29;
constexpr size_t kTicks = 5;
constexpr int kPlotInsetX = 43;
constexpr int kPlotInsetY = 17;
constexpr int kTickerTop = 124;
constexpr int kTickerStep = 78;
constexpr int kTickerHeight = 68;
constexpr int kTickerLeft = 63;
constexpr int kTickerWidth = 342;
constexpr int kSparkWidth = 55;
constexpr int kSparkHeight = 29;
constexpr int kSwipeThreshold = 34;
constexpr uint32_t kBackground = 0x090D11;
constexpr uint32_t kPanel = 0x121A20;
constexpr uint32_t kSelectedPanel = 0x19252B;
constexpr uint32_t kInk = 0xF1F6F7;
constexpr uint32_t kSecondary = 0xADBDC2;
constexpr uint32_t kQuiet = 0x819299;
constexpr uint32_t kGrid = 0x29383D;
constexpr uint32_t kAccent = kGainColor;
constexpr uint32_t kWarning = 0xECC087;
constexpr std::array<const char *, 4> kRanges = {"1D", "1W", "3M", "1Y"};

#if LV_FONT_MONTSERRAT_48
const lv_font_t *const kPriceFont = &lv_font_montserrat_48;
#elif LV_FONT_MONTSERRAT_40
const lv_font_t *const kPriceFont = &lv_font_montserrat_40;
#else
const lv_font_t *const kPriceFont = LV_FONT_DEFAULT;
#endif
#if LV_FONT_MONTSERRAT_34
const lv_font_t *const kTitleFont = &lv_font_montserrat_34;
#elif LV_FONT_MONTSERRAT_32
const lv_font_t *const kTitleFont = &lv_font_montserrat_32;
#else
const lv_font_t *const kTitleFont = LV_FONT_DEFAULT;
#endif
#if LV_FONT_MONTSERRAT_24
const lv_font_t *const kTickerFont = &lv_font_montserrat_24;
#else
const lv_font_t *const kTickerFont = LV_FONT_DEFAULT;
#endif
#if LV_FONT_MONTSERRAT_20
const lv_font_t *const kChangeFont = &lv_font_montserrat_20;
#else
const lv_font_t *const kChangeFont = LV_FONT_DEFAULT;
#endif
#if LV_FONT_MONTSERRAT_16
const lv_font_t *const kSmallFont = &lv_font_montserrat_16;
#else
const lv_font_t *const kSmallFont = LV_FONT_DEFAULT;
#endif
#if LV_FONT_MONTSERRAT_14
const lv_font_t *const kMicroFont = &lv_font_montserrat_14;
#else
const lv_font_t *const kMicroFont = LV_FONT_DEFAULT;
#endif
#if LV_FONT_MONTSERRAT_12
const lv_font_t *const kTinyFont = &lv_font_montserrat_12;
#else
const lv_font_t *const kTinyFont = kMicroFont;
#endif

struct PlotGeometry {
    int insetX, insetY, width, height;
};

constexpr PlotGeometry kChartGeometry{kPlotInsetX, kPlotInsetY, kChartWidth, kChartHeight};
constexpr PlotGeometry kSparkGeometry{3, 3, kSparkWidth, kSparkHeight};

struct Sample {
    int32_t x;
    int32_t y;
    int32_t index;
    int32_t open = -1;
    int32_t high = -1;
    int32_t low = -1;

    bool operator==(const Sample &other) const {
        return x == other.x && y == other.y && index == other.index &&
               open == other.open && high == other.high && low == other.low;
    }
};

struct Plot {
    std::vector<Sample> samples;
    std::vector<Sample> projected;
    Sample first{};
    Sample last{};
    int previousCloseY = -1;
    int cursor = -1;
    uint32_t color = kAccent;
    bool replay = false;
    bool dimmed = false;
    bool candles = false;
    bool sessionSummary = false;
    Palette palette;

};

struct TickerObjects {
    lv_obj_t *panel = nullptr;
    lv_obj_t *symbol = nullptr;
    lv_obj_t *detail = nullptr;
    lv_obj_t *venue = nullptr;
    lv_obj_t *price = nullptr;
    lv_obj_t *change = nullptr;
    lv_obj_t *sparkline = nullptr;
    Plot sparkPlot;
};

struct Views {
    lv_obj_t *boot = nullptr;
    lv_obj_t *chart = nullptr;
    lv_obj_t *ticker = nullptr;
    lv_obj_t *clock = nullptr;
    lv_obj_t *heading = nullptr;
    lv_obj_t *chartSymbol = nullptr;
    lv_obj_t *chartType = nullptr;
    lv_obj_t *high = nullptr;
    lv_obj_t *low = nullptr;
    lv_obj_t *highDot = nullptr;
    lv_obj_t *lowDot = nullptr;
    std::array<lv_obj_t *, kTicks> tickLabels{};
    lv_obj_t *price = nullptr;
    lv_obj_t *change = nullptr;
    lv_obj_t *plot = nullptr;
    lv_obj_t *empty = nullptr;
    lv_obj_t *cursor = nullptr;
    lv_obj_t *replayPrices = nullptr;
    lv_obj_t *sessionValues = nullptr;
    lv_obj_t *chartFooter = nullptr;
    lv_obj_t *chartStatus = nullptr;
    lv_obj_t *tickerStatus = nullptr;
    lv_obj_t *tickerTitle = nullptr;
    std::array<lv_obj_t *, 4> chip{};
    std::array<lv_obj_t *, 4> chipText{};
    std::array<TickerObjects, 3> row{};
    Plot chartPlot;
    ActionHandler handler = nullptr;
    Screen active = Screen::Boot;
    lv_point_t tickerStart{};
    int cursorTouch = -1;
    bool tickerPressed = false;
    bool chartPressed = false;
};

Views g;

uint32_t dimColor(uint32_t rgb, bool dimmed) {
    if (!dimmed) return rgb;
    const uint32_t red = ((rgb >> 16) & 0xFF) * 64U / 100U;
    const uint32_t green = ((rgb >> 8) & 0xFF) * 64U / 100U;
    const uint32_t blue = (rgb & 0xFF) * 64U / 100U;
    return (red << 16) | (green << 8) | blue;
}

uint32_t signedColor(int direction, const Palette &palette, uint32_t neutral) {
    if (direction == 0) return neutral;
    return direction > 0 ? palette.up : palette.down;
}

uint32_t statusColor(const char *status) {
    if (status && (std::strstr(status, "OFFLINE") || std::strstr(status, "Offline") ||
                   std::strstr(status, "STALE") || std::strstr(status, "Stale") ||
                   std::strstr(status, "FAILED") || std::strstr(status, "Failed"))) {
        return kWarning;
    }
    return kSecondary;
}

const char *safeText(const char *text) {
    return text ? text : "";
}

void show(lv_obj_t *obj, bool visible) {
    if (visible == !lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return;
    if (visible) lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

void setText(lv_obj_t *label, const char *text) {
    text = safeText(text);
    struct Substitution {
        const char *punctuation;
        char replacement;
    };
    static constexpr Substitution substitutes[] = {
        {"\xE2\x80\x93", '-'},  // En dash
        {"\xE2\x80\x94", '-'},  // Em dash
        {"\xE2\x88\x92", '-'},  // Minus sign
        {"\xC2\xB7", '/'},      // Middle dot
    };
    std::string normalized;
    for (const auto &substitution : substitutes) {
        if (!std::strstr(text, substitution.punctuation)) continue;
        if (normalized.empty()) normalized = text;
        const std::size_t length = std::strlen(substitution.punctuation);
        std::size_t offset = 0;
        while ((offset = normalized.find(substitution.punctuation, offset)) != std::string::npos) {
            normalized.replace(offset, length, 1, substitution.replacement);
            ++offset;
        }
    }
    if (!normalized.empty()) text = normalized.c_str();
    if (std::strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

void setFittedText(lv_obj_t *label, const char *text, int width, const lv_font_t *large,
              const lv_font_t *medium, const lv_font_t *small) {
    text = safeText(text);
    const lv_font_t *chosen = small;
    for (const auto *font : {large, medium}) {
        lv_point_t size{};
        lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (size.x <= width) {
            chosen = font;
            break;
        }
    }
    if (lv_obj_get_style_text_font(label, LV_PART_MAIN) != chosen) {
        lv_obj_set_style_text_font(label, chosen, LV_PART_MAIN);
    }
    setText(label, text);
}

void setInk(lv_obj_t *object, uint32_t rgb) {
    const lv_color_t color = lv_color_hex(rgb);
    if (!lv_color_eq(lv_obj_get_style_text_color(object, LV_PART_MAIN), color)) {
        lv_obj_set_style_text_color(object, color, LV_PART_MAIN);
    }
}

void setBackground(lv_obj_t *object, uint32_t rgb) {
    const lv_color_t color = lv_color_hex(rgb);
    if (!lv_color_eq(lv_obj_get_style_bg_color(object, LV_PART_MAIN), color)) {
        lv_obj_set_style_bg_color(object, color, LV_PART_MAIN);
    }
}

lv_obj_t *box(lv_obj_t *parent, int x, int y, int width, int height) {
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    return object;
}

void solid(lv_obj_t *object, uint32_t rgb, int radius) {
    lv_obj_set_style_radius(object, radius, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, LV_PART_MAIN);
    setBackground(object, rgb);
}

lv_obj_t *label(lv_obj_t *parent, int x, int y, int width, const lv_font_t *font,
                uint32_t rgb, lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_obj_t *object = lv_label_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, lv_font_get_line_height(font));
    lv_obj_set_style_text_font(object, font, LV_PART_MAIN);
    lv_obj_set_style_text_align(object, align, LV_PART_MAIN);
    setInk(object, rgb);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    lv_label_set_long_mode(object, LV_LABEL_LONG_DOT);
    lv_label_set_text(object, "");
    return object;
}

void drawLine(lv_layer_t *layer, int x1, int y1, int x2, int y2, uint32_t color,
              int width = 1, lv_opa_t opacity = LV_OPA_COVER,
              int dashWidth = 0, int dashGap = 0) {
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.p1.x = x1;
    line.p1.y = y1;
    line.p2.x = x2;
    line.p2.y = y2;
    line.color = lv_color_hex(color);
    line.width = width;
    line.opa = opacity;
    line.dash_width = dashWidth;
    line.dash_gap = dashGap;
    line.round_start = width > 1;
    line.round_end = width > 1;
    lv_draw_line(layer, &line);
}

void drawBox(lv_layer_t *layer, int x, int y, int width, int height, int radius,
             uint32_t color, lv_opa_t opacity = LV_OPA_COVER) {
    lv_draw_rect_dsc_t style;
    lv_draw_rect_dsc_init(&style);
    style.bg_color = lv_color_hex(color);
    style.bg_opa = opacity;
    style.radius = radius;
    const lv_area_t area{x, y, x + width - 1, y + height - 1};
    lv_draw_rect(layer, &style, &area);
}

void chartStyleIcon(lv_event_t *event) {
    auto* layer = lv_event_get_layer(event);
    if (!layer) return;
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target_obj(event), &area);
    const int x = area.x1 + 8;
    const int y = area.y1 + 6;
    const auto color = dimColor(kSecondary, g.chartPlot.dimmed);
    if (g.chartPlot.candles) {
        for (int i = 0; i < 3; ++i) {
            const int left = x + 2 + 7 * i;
            const int top = y + 2 - i;
            drawLine(layer, left, top, left, top + 11, color);
            drawBox(layer, left - 2, top + 3, 5, 5, 1, color);
        }
    } else {
        drawLine(layer, x, y + 11, x + 7, y + 5, color, 2);
        drawLine(layer, x + 7, y + 5, x + 12, y + 8, color, 2);
        drawLine(layer, x + 12, y + 8, x + 20, y + 1, color, 2);
    }
}

bool goodPoint(const Point &point) {
    return point.timestamp > 0 && std::isfinite(point.price) && point.price > 0;
}

class Domain {
public:
    Domain(int64_t start, int64_t finish) : start_(start), finish_(finish),
        fixedTime_(start > 0 && finish > start) {}

    void add(const Point &point) {
        if (!goodPoint(point)) return;
        if (!fixedTime_) {
            if (start_ == 0) start_ = point.timestamp;
            start_ = std::min(start_, point.timestamp);
            finish_ = std::max(finish_, point.timestamp);
        }
        if (contains(point.timestamp)) addPrice(point.price);
    }

    int64_t start() const { return start_; }
    int64_t finish() const { return finish_; }

    void addPrice(double price) {
        low_ = std::min(low_, price);
        high_ = std::max(high_, price);
    }

    bool contains(int64_t timestamp) const {
        return !fixedTime_ || (timestamp >= start_ && timestamp <= finish_);
    }

    Sample position(const Point &point, const PlotGeometry &geometry, int32_t index) const {
        double timeFraction = 0.5;
        if (finish_ > start_) {
            timeFraction = static_cast<double>(point.timestamp - start_) /
                           static_cast<double>(finish_ - start_);
        }
        const double valueFraction = high_ > low_ ? (point.price - low_) / (high_ - low_) : 0.5;
        return {geometry.insetX + scaled(timeFraction, geometry.width - 2 * geometry.insetX - 1),
                geometry.insetY + scaled(1.0 - valueFraction, geometry.height - 2 * geometry.insetY - 1),
                index};
    }

private:
    static int scaled(double fraction, int length) {
        return static_cast<int>(std::lround(std::clamp(fraction, 0.0, 1.0) * length));
    }

    int64_t start_ = 0;
    int64_t finish_ = 0;
    bool fixedTime_ = false;
    double low_ = std::numeric_limits<double>::infinity();
    double high_ = -std::numeric_limits<double>::infinity();
};

void project(Plot &plot, const Domain &domain, const Point *points, std::size_t count,
             const PlotGeometry &geometry, bool candles = false) {
    plot.projected.clear();
    if (!points) return;
    const auto ordinate = [&](const Point &point, double price) {
        return domain.position({point.timestamp, price}, geometry, -1).y;
    };
    for (std::size_t index = 0; index < count; ++index) {
        const Point &point = points[index];
        if (!goodPoint(point) || !domain.contains(point.timestamp)) continue;
        auto sample = domain.position(point, geometry, static_cast<int32_t>(index));
        if (candles && point.open > 0 && point.high > 0 && point.low > 0) {
            sample.open = ordinate(point, point.open);
            sample.high = ordinate(point, point.high);
            sample.low = ordinate(point, point.low);
            sample.x = geometry.insetX + (sample.x - geometry.insetX) / 3 * 3;
            if (!plot.projected.empty() && plot.projected.back().x == sample.x) {
                auto& previous = plot.projected.back();
                previous.y = sample.y;
                previous.index = sample.index;
                previous.high = std::min(previous.high, sample.high);
                previous.low = std::max(previous.low, sample.low);
                continue;
            }
        }
        plot.projected.push_back(sample);
    }
}

const Sample *cursorSample(const Plot &plot) {
    if (plot.cursor < 0) return nullptr;
    const auto found = std::find_if(plot.samples.begin(), plot.samples.end(),
        [&](const Sample &sample) { return sample.index == plot.cursor; });
    return found == plot.samples.end() ? nullptr : &*found;
}

void plotEvent(lv_event_t *event) {
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_obj_t *object = lv_event_get_target_obj(event);
    auto &plot = *static_cast<Plot *>(lv_event_get_user_data(event));
    const bool mainChart = &plot == &g.chartPlot;
    if (!layer) return;

    lv_area_t area;
    lv_obj_get_coords(object, &area);
    const int x = area.x1;
    const int y = area.y1;
    const uint32_t trace = dimColor(plot.color, plot.dimmed);
    if (mainChart) {
        const uint32_t grid = dimColor(kGrid, plot.dimmed);
        for (int row = 0; row < 3; ++row) {
            const int lineY = y + kPlotInsetY + row * (kChartHeight - 2 * kPlotInsetY - 1) / 2;
            drawLine(layer, x, lineY, area.x2, lineY, grid);
        }
        if (plot.replay) {
            const int lowX = std::min(plot.first.x, plot.last.x);
            const int highX = std::max(plot.first.x, plot.last.x);
            drawBox(layer, x + lowX, y + 6, std::max(2, highX - lowX + 1),
                    kChartHeight - 12, 4, trace, LV_OPA_20);
        }
        if (plot.previousCloseY >= 0) {
            const int lineY = y + plot.previousCloseY;
            drawLine(layer, x, lineY, area.x2, lineY,
                     dimColor(kQuiet, plot.dimmed), 1, LV_OPA_COVER, 4, 4);
        }
    }

    if (plot.candles) {
        for (const auto& sample : plot.samples) {
            if (sample.open < 0) continue;
            const auto color = dimColor(sample.y <= sample.open ? plot.palette.up : plot.palette.down, plot.dimmed);
            const int at = x + sample.x;
            const int halfWidth = plot.sessionSummary ? 13 : 1;
            drawLine(layer, at, y + sample.high, at, y + sample.low, color, plot.sessionSummary ? 2 : 1);
            drawBox(layer, at - halfWidth, y + std::min(sample.open, sample.y), 2 * halfWidth + 1,
                    std::max(2, std::abs(sample.y - sample.open) + 1), 0, color);
        }
    } else for (std::size_t i = 1; i < plot.samples.size(); ++i) {
        const auto &from = plot.samples[i - 1];
        const auto &to = plot.samples[i];
        if (from.x == to.x && from.y == to.y) continue;
        drawLine(layer, x + from.x, y + from.y, x + to.x, y + to.y, trace,
                 mainChart ? 3 : 2);
    }
    if (!plot.candles && plot.samples.size() == 1) {
        const Sample &only = plot.samples.front();
        drawBox(layer, x + only.x - 2, y + only.y - 2, 5, 5, 3, trace);
    }

    if (plot.replay) {
        drawLine(layer, x + plot.first.x, y + plot.first.y, x + plot.last.x, y + plot.last.y,
                 trace, 2, LV_OPA_70);
        for (const Sample endpoint : {plot.first, plot.last}) {
            drawBox(layer, x + endpoint.x - 5, y + endpoint.y - 5, 11, 11, 6, trace);
            drawBox(layer, x + endpoint.x - 2, y + endpoint.y - 2, 5, 5, 3,
                    dimColor(kBackground, plot.dimmed));
        }
    }
    if (const Sample *selected = cursorSample(plot)) {
        drawLine(layer, x + selected->x, y + 5, x + selected->x, area.y2 - 5,
                 dimColor(kSecondary, plot.dimmed), 1, LV_OPA_70);
        drawBox(layer, x + selected->x - 4, y + selected->y - 4, 9, 9, 5,
                dimColor(kInk, plot.dimmed));
    }
}

void updatePlot(lv_obj_t *object, Plot &plot, uint32_t color, bool dimmed, int cursor,
                int closeY, bool replay, Sample from = {}, Sample to = {}) {
    const bool pointsChanged = plot.samples != plot.projected;
    if (pointsChanged) plot.samples.swap(plot.projected);
    if (!pointsChanged && plot.color == color && plot.dimmed == dimmed &&
        plot.cursor == cursor && plot.previousCloseY == closeY && plot.replay == replay &&
        plot.first == from && plot.last == to) return;

    plot.color = color;
    plot.dimmed = dimmed;
    plot.cursor = cursor;
    plot.previousCloseY = closeY;
    plot.replay = replay;
    plot.first = from;
    plot.last = to;
    lv_obj_invalidate(object);
}

int daysInMonth(int year, int month) {
    constexpr int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return lengths[month] + (month == 1 && leap);
}

void chartScale(const Frame& frame, const Domain& domain, bool hasData) {
    constexpr int64_t hour = 3600;
    constexpr int64_t day = 24 * hour;
    const auto start = domain.start();
    const auto finish = domain.finish();
    const char* zone = frame.dailyBars ? "Etc/UTC" : frame.timeZone;
    size_t used = 0;
    if (hasData && finish > start) {
        const auto localStart = start + displayOffset(start, zone);
        const auto civil = displayCalendar(start, zone);
        const int64_t span = finish - start;
        int64_t step = 0;
        int64_t next = 0;
        int month = civil.tm_mon;
        int year = civil.tm_year + 1900;
        const char* format;
        if (frame.selectedRange == 3) {
            next = (localStart / day - civil.tm_mday + 1) * day;
            format = "%b";
        } else {
            step = frame.selectedRange == 0 ? (span > 18 * hour ? 360 : span > 8 * hour ? 180 : span > 4 * hour ? 120 : span > 2 * hour ? 60 : span > hour ? 30 : 15) * 60
                 : frame.selectedRange == 1 ? (span > 5 * day ? 2 : 1) * day
                 : 21 * day;
            const int64_t origin = frame.selectedRange == 2 ? 4 * day : 0;
            next = origin + ((localStart - origin) / step) * step;
            format = frame.selectedRange == 0 && !frame.dailyBars ? "%H:%M" : frame.selectedRange == 1 ? "%a %d" : "%d %b";
        }
        for (int j = 0; j < 10 && used < kTicks; ++j) {
            auto tick = next - displayOffset(next, zone);
            tick = next - displayOffset(tick, zone);
            if (tick > finish) break;
            if (tick >= start) {
                const int at = domain.position({tick, 0}, kChartGeometry, -1).x;
                const int dx = std::abs(at - kSize / 2) + kTickWidth / 2;
                const int dy = kTickY + 16 - kSize / 2;
                if (dx * dx + dy * dy <= kSafeRadius * kSafeRadius) {
                    setText(g.tickLabels[used], displayTime(tick, zone, format).c_str());
                    lv_obj_set_x(g.tickLabels[used], at - kTickWidth / 2);
                    setInk(g.tickLabels[used], dimColor(kSecondary, frame.dimmed));
                    show(g.tickLabels[used++], true);
                }
            }
            if (step) next += step;
            else for (int i = 0; i < 3; ++i) {
                next += daysInMonth(year, month) * day;
                if (++month == 12) { month = 0; ++year; }
            }
        }
    }
    while (used < kTicks) show(g.tickLabels[used++], false);
}

void markExtreme(lv_obj_t* label, lv_obj_t* dot, const Point& point, const Domain& domain, bool high, bool dimmed) {
    const auto at = domain.position(point, kChartGeometry, -1);
    char value[40];
    std::snprintf(value, sizeof(value), "%s %.*f", high ? "Max" : "Min", point.price < 0.01 ? 5 : 2, point.price);
    setFittedText(label, value, 145, kSmallFont, kMicroFont, kTinyFont);
    setInk(label, dimColor(kInk, dimmed));
    lv_obj_set_pos(dot, at.x - 2, at.y - 2);
    setBackground(dot, dimColor(kInk, dimmed));
    show(dot, true);
    show(label, true);
}

void updateChartPlot(const Frame &frame) {
    Domain domain(frame.spanStart, frame.spanEnd);
    const bool candles = (frame.candles || frame.sessionSummary()) && !frame.replay;
    Point high{}, low{};
    for (std::size_t i = 0; frame.points && i < frame.pointCount; ++i) {
        const auto& point = frame.points[i];
        if (!goodPoint(point) || !domain.contains(point.timestamp)) continue;
        domain.add(point);
        const double upper = candles && point.high > 0 ? point.high : point.price;
        const double lower = candles && point.low > 0 ? point.low : point.price;
        if (high.timestamp == 0 || upper > high.price) high = {point.timestamp, upper};
        if (low.timestamp == 0 || lower < low.price) low = {point.timestamp, lower};
    }
    if (high.timestamp) domain.addPrice(high.price);
    if (low.timestamp) domain.addPrice(low.price);
    const bool replay = frame.replay && goodPoint(frame.replayFrom) && goodPoint(frame.replayTo) &&
        domain.contains(frame.replayFrom.timestamp) && domain.contains(frame.replayTo.timestamp);
    if (replay) {
        for (const auto& sample : {frame.replayFrom, frame.replayTo}) {
            domain.add(sample);
            if (!high.timestamp || sample.price > high.price) high = sample;
            if (!low.timestamp || sample.price < low.price) low = sample;
        }
    }
    const bool priorClose = frame.hasPriorClose && high.timestamp &&
                            frame.priorClose >= low.price && frame.priorClose <= high.price;

    if (g.chartPlot.candles != candles || g.chartPlot.dimmed != frame.dimmed) lv_obj_invalidate(g.chartType);
    if (g.chartPlot.candles != candles || g.chartPlot.sessionSummary != frame.sessionSummary() ||
        g.chartPlot.palette.up != frame.palette.up ||
        g.chartPlot.palette.down != frame.palette.down) lv_obj_invalidate(g.plot);
    g.chartPlot.candles = candles;
    g.chartPlot.sessionSummary = frame.sessionSummary();
    g.chartPlot.palette = frame.palette;
    project(g.chartPlot, domain, frame.points, frame.pointCount, kChartGeometry, candles);
    const bool showExtrema = high.timestamp > 0;
    if (showExtrema) markExtreme(g.high, g.highDot, high, domain, true, frame.dimmed);
    else { show(g.high, false); show(g.highDot, false); }
    if (showExtrema) markExtreme(g.low, g.lowDot, low, domain, false, frame.dimmed);
    else { show(g.low, false); show(g.lowDot, false); }
    const bool showDots = showExtrema && !frame.replay && (frame.sessionSummary() || frame.cursor < 0);
    show(g.highDot, showDots);
    show(g.lowDot, showDots && high.price != low.price);
    chartScale(frame, domain, high.timestamp > 0);
    const auto toPosition = [&](const Point &point) {
        return domain.position(point, kChartGeometry, -1);
    };
    const int colorDirection = replay
        ? (frame.replayTo.price > frame.replayFrom.price) - (frame.replayTo.price < frame.replayFrom.price)
        : frame.changeDirection;
    updatePlot(g.plot, g.chartPlot, signedColor(colorDirection, frame.palette, kAccent),
               frame.dimmed, frame.cursor,
               priorClose ? toPosition({frame.spanStart, frame.priorClose}).y : -1, replay,
               replay ? toPosition(frame.replayFrom) : Sample{},
               replay ? toPosition(frame.replayTo) : Sample{});
}

const lv_image_dsc_t kBootLogo = [] {
    lv_image_dsc_t image{};
    image.header.magic = LV_IMAGE_HEADER_MAGIC;
    image.header.cf = LV_COLOR_FORMAT_RGB565A8;
    image.header.w = kBearMarkWidth;
    image.header.h = kBearMarkHeight;
    image.header.stride = kBearMarkWidth * sizeof(uint16_t);
    image.data_size = sizeof(kBearMark);
    image.data = reinterpret_cast<const uint8_t*>(&kBearMark);
    return image;
}();

void sendAction(Action action, int value = 0) {
    if (g.handler) g.handler(action, value);
}

bool pointer(lv_point_t &position) {
    lv_indev_t *input = lv_indev_active();
    if (!input) return false;
    lv_indev_get_point(input, &position);
    return true;
}

void chartInput(lv_event_t *event) {
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (g.chartPressed && g.cursorTouch >= 0) sendAction(Action::ChartCursor, -1);
        g.chartPressed = false;
        g.cursorTouch = -1;
        return;
    }
    if (code == LV_EVENT_PRESSED) g.chartPressed = true;
    if ((code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING) || !g.chartPressed) return;

    lv_point_t position{};
    if (!pointer(position)) return;
    lv_area_t area;
    lv_obj_get_coords(g.plot, &area);
    int32_t best = -1;
    int32_t distance = kChartWidth + 1;
    const int32_t x = std::clamp(position.x, area.x1, area.x2) - area.x1;
    for (const auto &sample : g.chartPlot.samples) {
        const int32_t delta = std::abs(sample.x - x);
        if (delta >= distance) continue;
        best = sample.index;
        distance = delta;
    }
    if (best >= 0 && best != g.cursorTouch) {
        g.cursorTouch = best;
        sendAction(Action::ChartCursor, best);
    }
}

void tickerInput(lv_event_t *event) {
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        g.tickerPressed = pointer(g.tickerStart);
        return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
        g.tickerPressed = false;
        return;
    }
    if (code != LV_EVENT_RELEASED || !g.tickerPressed) return;

    g.tickerPressed = false;
    lv_point_t end{};
    if (!pointer(end)) return;
    const int dx = end.x - g.tickerStart.x;
    const int dy = end.y - g.tickerStart.y;
    if (std::abs(dy) > kSwipeThreshold && std::abs(dy) > std::abs(dx)) {
        sendAction(dy < 0 ? Action::SwipeUp : Action::SwipeDown);
        return;
    }
    if (std::abs(dx) > kSwipeThreshold || std::abs(dy) > kSwipeThreshold ||
        end.x < kTickerLeft || end.x >= kTickerLeft + kTickerWidth ||
        g.tickerStart.x < kTickerLeft || g.tickerStart.x >= kTickerLeft + kTickerWidth) return;
    for (int i = 0; i < 3; ++i) {
        const int y = kTickerTop + i * kTickerStep;
        if (!lv_obj_has_flag(g.row[i].panel, LV_OBJ_FLAG_HIDDEN) &&
            end.y >= y && end.y < y + kTickerHeight &&
            g.tickerStart.y >= y && g.tickerStart.y < y + kTickerHeight) {
            sendAction(Action::SelectAsset, i);
            return;
        }
    }
}

void rangeEvent(lv_event_t *event) {
    const auto *selection = static_cast<const int32_t *>(lv_event_get_user_data(event));
    sendAction(Action::SelectRange, *selection);
}

void buildChart(lv_obj_t *root) {
    g.chart = box(root, 0, 0, kSize, kSize);
    g.chartSymbol = label(g.chart, 143, 36, 182, kTitleFont, kInk, LV_TEXT_ALIGN_CENTER);
    g.heading = label(g.chart, 100, 71, 268, kMicroFont, kAccent, LV_TEXT_ALIGN_CENTER);
    g.high = label(g.chart, 75, 91, 145, kSmallFont, kInk);
    g.low = label(g.chart, 75, 112, 145, kSmallFont, kInk);
    g.price = label(g.chart, 217, 80, 175, kTitleFont, kInk, LV_TEXT_ALIGN_RIGHT);
    g.change = label(g.chart, 221, 115, 171, kSmallFont, kSecondary, LV_TEXT_ALIGN_RIGHT);
    g.chartType = box(g.chart, 324, 54, 36, 25);
    solid(g.chartType, kPanel, 11);
    lv_obj_add_flag(g.chartType, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(g.chartType, 6);
    lv_obj_add_event_cb(g.chartType, [](lv_event_t*) { sendAction(Action::ToggleChart); }, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(g.chartType, chartStyleIcon, LV_EVENT_DRAW_MAIN, nullptr);
    g.plot = box(g.chart, 0, kChartY, kChartWidth, kChartHeight);
    solid(g.plot, kPanel, 0);
    lv_obj_add_flag(g.plot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g.plot, LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(g.plot, plotEvent, LV_EVENT_DRAW_MAIN, &g.chartPlot);
    lv_obj_add_event_cb(g.plot, chartInput, LV_EVENT_ALL, nullptr);
    g.empty = label(g.plot, 20, 98, kChartWidth - 40, kSmallFont, kSecondary, LV_TEXT_ALIGN_CENTER);
    g.highDot = box(g.plot, 0, 0, 5, 5);
    g.lowDot = box(g.plot, 0, 0, 5, 5);
    solid(g.highDot, kInk, 3);
    solid(g.lowDot, kInk, 3);
    for (auto*& tick : g.tickLabels) tick = label(g.chart, 0, kTickY, kTickWidth, kMicroFont, kSecondary, LV_TEXT_ALIGN_CENTER);
    g.cursor = label(g.plot, 8, 3, kChartWidth - 16, kMicroFont, kAccent, LV_TEXT_ALIGN_CENTER);
    g.replayPrices = label(g.plot, 8, 19, kChartWidth - 16, kMicroFont, kSecondary, LV_TEXT_ALIGN_CENTER);
    g.sessionValues = label(g.chart, 105, kTickY, 258, kMicroFont, kSecondary, LV_TEXT_ALIGN_CENTER);
    g.chartFooter = label(g.chart, 107, 405, 254, kMicroFont, kSecondary, LV_TEXT_ALIGN_CENTER);
    g.chartStatus = label(g.chart, 138, 423, 192, kTinyFont, kQuiet, LV_TEXT_ALIGN_CENTER);

    if (kDailyChartOnly) return;
    static std::array<int32_t, 4> ids = {0, 1, 2, 3};
    for (std::size_t i = 0; i < kRanges.size(); ++i) {
        g.chip[i] = box(g.chart, kRangeX + kRangeStep * static_cast<int>(i), kRangeY, kRangeWidth, kRangeHeight);
        solid(g.chip[i], kPanel, 17);
        lv_obj_add_flag(g.chip[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(g.chip[i], 2);
        lv_obj_add_event_cb(g.chip[i], rangeEvent, LV_EVENT_CLICKED, &ids[i]);
        g.chipText[i] = label(g.chip[i], 0, 6, kRangeWidth, kMicroFont, kInk, LV_TEXT_ALIGN_CENTER);
        setText(g.chipText[i], kRanges[i]);
    }
}

void buildTicker(lv_obj_t *root) {
    g.ticker = box(root, 0, 0, kSize, kSize);
    lv_obj_add_flag(g.ticker, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g.ticker, LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(g.ticker, tickerInput, LV_EVENT_ALL, nullptr);
    g.tickerTitle = label(g.ticker, 112, 75, 244, kTitleFont, kInk, LV_TEXT_ALIGN_CENTER);
    setText(g.tickerTitle, "Ticker");
    g.tickerStatus = label(g.ticker, 104, 389, 260, kSmallFont, kSecondary, LV_TEXT_ALIGN_CENTER);

    for (std::size_t i = 0; i < g.row.size(); ++i) {
        auto &row = g.row[i];
        row.panel = box(g.ticker, kTickerLeft, kTickerTop + static_cast<int>(i) * kTickerStep,
                        kTickerWidth, kTickerHeight);
        solid(row.panel, kPanel, 16);
        row.symbol = label(row.panel, 17, 7, 134, kTickerFont, kInk);
        row.detail = label(row.panel, 17, 35, 142, kMicroFont, kSecondary);
        row.venue = label(row.panel, 17, 50, 170, kMicroFont, kQuiet);
        row.sparkline = box(row.panel, 153, 10, kSparkWidth, kSparkHeight);
        lv_obj_add_event_cb(row.sparkline, plotEvent, LV_EVENT_DRAW_MAIN, &row.sparkPlot);
        row.price = label(row.panel, 210, 7, 115, kTickerFont, kInk, LV_TEXT_ALIGN_RIGHT);
        row.change = label(row.panel, 155, 39, 170, kSmallFont, kSecondary, LV_TEXT_ALIGN_RIGHT);
    }
}

void renderChart(const Frame &frame) {
    setFittedText(g.chartSymbol, frame.symbol, 182, kTitleFont, kTickerFont, kChangeFont);
    setFittedText(g.price, frame.price, 175, kTitleFont, kTickerFont, kChangeFont);
    show(g.chartType, !frame.replay && !frame.sessionSummary());
    setBackground(g.chartType, dimColor(kPanel, frame.dimmed));
    setFittedText(g.change, frame.change, 171, kSmallFont, kMicroFont, kTinyFont);
    setInk(g.chartSymbol, dimColor(kInk, frame.dimmed));
    setInk(g.price, dimColor(kInk, frame.dimmed));
    setInk(g.change, dimColor(signedColor(frame.changeDirection, frame.palette, kSecondary), frame.dimmed));

    setBackground(g.plot, dimColor(kPanel, frame.dimmed));
    updateChartPlot(frame);
    setText(g.empty, (frame.emptyText && frame.emptyText[0]) ? frame.emptyText : "No history available");
    setInk(g.empty, dimColor(kSecondary, frame.dimmed));
    show(g.empty, g.chartPlot.samples.empty() && !g.chartPlot.replay);

    const auto* bar = frame.sessionSummary() && frame.points && frame.pointCount ? &frame.points[frame.pointCount - 1] : nullptr;
    show(g.sessionValues, bar != nullptr);
    if (frame.sessionSummary()) {
        show(g.cursor, false);
        show(g.replayPrices, false);
        if (bar) {
            char values[82];
            std::snprintf(values, sizeof(values), "Open %.*f   /   Close %.*f",
                          bar->open < .01 ? 5 : 2, bar->open, bar->price < .01 ? 5 : 2, bar->price);
            setFittedText(g.sessionValues, values, 258, kMicroFont, kTinyFont, kTinyFont);
            setInk(g.sessionValues, dimColor(kSecondary, frame.dimmed));
        }
    } else if (frame.replay) {
        setText(g.cursor, frame.cursorTime);
        show(g.cursor, safeText(frame.cursorTime)[0]);
        setText(g.replayPrices, frame.cursorPrice);
        setInk(g.replayPrices, dimColor(kSecondary, frame.dimmed));
        show(g.replayPrices, safeText(frame.cursorPrice)[0]);
    } else {
        const bool hasCursor = cursorSample(g.chartPlot) && (safeText(frame.cursorTime)[0] ||
                                                            safeText(frame.cursorPrice)[0]);
        char cursorReadout[128] = {};
        if (hasCursor) {
            const char *divider = (safeText(frame.cursorTime)[0] && safeText(frame.cursorPrice)[0])
                ? "  /  " : "";
            std::snprintf(cursorReadout, sizeof(cursorReadout), "%s%s%s", safeText(frame.cursorTime),
                          divider, safeText(frame.cursorPrice));
        }
        show(g.cursor, hasCursor);
        setText(g.cursor, cursorReadout);
        show(g.replayPrices, false);
    }
    setInk(g.cursor, dimColor(kAccent, frame.dimmed));

    std::string footer = safeText(frame.clock);
    if (safeText(frame.quoteTime)[0]) {
        if (!footer.empty()) footer += "  ·  ";
        footer += frame.quoteTime;
    }
    setFittedText(g.chartFooter, footer.c_str(), 254, kMicroFont, kTinyFont, kTinyFont);
    setInk(g.chartFooter, dimColor(kSecondary, frame.dimmed));
    setText(g.chartStatus, frame.status);
    setInk(g.chartStatus, dimColor(statusColor(frame.status), frame.dimmed));
    show(g.heading, frame.replay);
    if (frame.replay) {
        std::string heading = "ALERT REPLAY";
        if (safeText(frame.span)[0]) heading += std::string("  ·  ") + frame.span;
        setFittedText(g.heading, heading.c_str(), 268, kMicroFont, kTinyFont, kTinyFont);
        setInk(g.heading, dimColor(kAccent, frame.dimmed));
    }
    if (kDailyChartOnly) return;
    for (std::size_t i = 0; i < kRanges.size(); ++i) {
        const bool selected = frame.selectedRange == static_cast<int>(i);
        setBackground(g.chip[i], dimColor(selected ? kAccent : kPanel, frame.dimmed));
        setInk(g.chipText[i], selected ? kBackground : dimColor(kSecondary, frame.dimmed));
    }
}

void renderTicker(const Frame &frame) {
    setInk(g.tickerTitle, dimColor(kInk, frame.dimmed));
    std::string status = safeText(frame.status);
    if (safeText(frame.quoteTime)[0]) {
        if (!status.empty()) status += " / ";
        status += frame.quoteTime;
    }
    setFittedText(g.tickerStatus, status.c_str(), 260, kSmallFont, kMicroFont, kTinyFont);
    setInk(g.tickerStatus, dimColor(statusColor(frame.status), frame.dimmed));
    for (std::size_t i = 0; i < g.row.size(); ++i) {
        auto &row = g.row[i];
        const auto &data = frame.ticker[i];
        const bool visible = safeText(data.symbol)[0];
        show(row.panel, visible);
        if (!visible) continue;
        const bool selected = frame.selectedAsset == static_cast<int>(i);
        setBackground(row.panel, dimColor(selected ? kSelectedPanel : kPanel, frame.dimmed));
        setText(row.symbol, data.symbol);
        setInk(row.symbol, dimColor(selected ? kAccent : kInk, frame.dimmed));

        const bool hasStatus = safeText(data.status)[0];
        setText(row.detail, hasStatus ? data.status : data.name);
        setInk(row.detail, dimColor(hasStatus ? statusColor(data.status) : kSecondary, frame.dimmed));
        setText(row.venue, data.venue);
        setInk(row.venue, dimColor(kQuiet, frame.dimmed));
        show(row.venue, frame.tickerShowsVenue);

        setFittedText(row.price, data.price, 115, kTickerFont, kChangeFont, kSmallFont);
        setInk(row.price, dimColor(kInk, frame.dimmed));
        setFittedText(row.change, data.change, 170, kSmallFont, kMicroFont, kMicroFont);
        const uint32_t changeColor = signedColor(data.changeDirection, frame.palette, kSecondary);
        setInk(row.change, dimColor(changeColor, frame.dimmed));

        const bool showSparkline = frame.tickerShowsSparklines && data.sparkline && data.sparklineCount;
        show(row.sparkline, showSparkline);
        if (showSparkline) {
            Domain domain(0, 0);
            for (std::size_t j = 0; j < data.sparklineCount; ++j) domain.add(data.sparkline[j]);
            project(row.sparkPlot, domain, data.sparkline, data.sparklineCount, kSparkGeometry);
            updatePlot(row.sparkline, row.sparkPlot, changeColor, frame.dimmed, -1, -1, false);
        }
    }
}

}  // namespace

void init(ActionHandler handler) {
    g.handler = handler;
    if (g.boot) return;

    auto *root = lv_screen_active();
    lv_obj_remove_style_all(root);
    solid(root, kBackground, 0);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    g.boot = box(root, 0, 0, kSize, kSize);
    auto* logo = lv_image_create(g.boot);
    lv_obj_set_pos(logo, (kSize - kBearMarkWidth) / 2, 79);
    lv_image_set_src(logo, &kBootLogo);
    auto *wordmark = label(g.boot, 82, 346, 304, kPriceFont, kInk, LV_TEXT_ALIGN_CENTER);
    setText(wordmark, "Bear Watch");
    buildChart(root);
    buildTicker(root);

    g.clock = label(root, 138, 38, 192, kSmallFont, kInk, LV_TEXT_ALIGN_CENTER);

    show(g.chart, false);
    show(g.ticker, false);
    show(g.clock, false);
    show(g.heading, false);
}

void render(const Frame &frame) {
    if (!g.boot) return;
    if (frame.screen != g.active) {
        g.chartPressed = false;
        g.tickerPressed = false;
        g.cursorTouch = -1;
        g.active = frame.screen;
    }
    show(g.boot, frame.screen == Screen::Boot);
    show(g.chart, frame.screen == Screen::Chart);
    show(g.ticker, frame.screen == Screen::Ticker);
    show(g.clock, frame.screen == Screen::Ticker);
    if (frame.screen == Screen::Chart) renderChart(frame);
    else if (frame.screen == Screen::Ticker) {
        setText(g.clock, frame.clock);
        setInk(g.clock, dimColor(kInk, frame.dimmed));
        renderTicker(frame);
    }
}

}  // namespace bear::ui
