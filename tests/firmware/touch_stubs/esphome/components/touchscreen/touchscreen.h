#pragma once

#include <cstdint>
#include <vector>

namespace esphome::touchscreen {
enum { STATE_PRESSED = 1, STATE_UPDATED = 2, STATE_RELEASING = 4 };
struct TouchPoint {
  int32_t x, y, state;
};
using TouchPoints_t = std::vector<TouchPoint>;
struct TouchListener {
  virtual void update(const TouchPoints_t &) = 0;
  virtual void release() = 0;
};
struct Touchscreen {
  TouchListener *listener{nullptr};
  void register_listener(TouchListener *value) { listener = value; }
};
}  // namespace esphome::touchscreen
