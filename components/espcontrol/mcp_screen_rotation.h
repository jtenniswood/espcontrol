#pragma once

#include <atomic>
#include <cstdint>
#include <cstring>

#include "esphome/core/defines.h"
#ifdef USE_SELECT
#include "esphome/components/select/select.h"
#endif

namespace espcontrol::mcp {

// The select updates on the main loop. HTTP handlers only read this snapshot.
inline std::atomic<uint16_t> screen_rotation{0};

#ifdef USE_SELECT
inline void track_screen_rotation(esphome::select::Select *select) {
  select->add_on_state_callback([select](size_t index) {
    const auto option = select->option_at(index);
    uint16_t rotation = 0;
    if (std::strcmp(option, "90") == 0) rotation = 90;
    else if (std::strcmp(option, "180") == 0) rotation = 180;
    else if (std::strcmp(option, "270") == 0) rotation = 270;
    screen_rotation.store(rotation, std::memory_order_relaxed);
  });
}
#endif

}  // namespace espcontrol::mcp
