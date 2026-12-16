#pragma once

#include <utility>
#include "lvgl.h"

namespace esphome::lvgl {
struct LvglComponent {
  bool paused{false};
  bool is_paused() const { return paused; }
  void rotate_coordinates(int32_t &x, int32_t &y) const { std::swap(x, y); }
};
struct LVTouchListener {
  lv_indev_t *pointer;
  lv_indev_t *get_drv() { return pointer; }
};
}  // namespace esphome::lvgl
