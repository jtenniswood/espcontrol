#pragma once

#include <cstdint>

namespace espcontrol {
// A light can report the target first, then intermediate levels from its fade.
// Keep collecting reports and show the latest once the fade has settled.
inline bool light_slider_settling(uint32_t now, uint32_t released) {
  return static_cast<uint32_t>(now - released) < 1600;
}
}  // namespace espcontrol
