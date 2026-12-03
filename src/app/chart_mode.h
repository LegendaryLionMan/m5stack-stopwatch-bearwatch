#pragma once

#ifndef BEAR_WATCH_DAILY_ONLY
#define BEAR_WATCH_DAILY_ONLY 1
#endif

namespace bear {
inline constexpr bool kDailyChartOnly = BEAR_WATCH_DAILY_ONLY != 0;
}
