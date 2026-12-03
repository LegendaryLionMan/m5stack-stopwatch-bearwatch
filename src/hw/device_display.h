#pragma once

#ifdef BEAR_WATCH_LIVE_QA
#include <cstddef>
#include <cstdint>
#endif

namespace watch {
namespace hw {

bool begin_display();
void poll_display();

#ifdef BEAR_WATCH_LIVE_QA
bool capture_display_frame(uint8_t* destination, std::size_t bytes);
#endif

}  // namespace hw
}  // namespace watch
