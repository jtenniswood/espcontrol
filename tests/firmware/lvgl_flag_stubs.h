#pragma once

#define ESPCONTROL_LVGL_FLAG_STUBS

#include <cstdint>

// Standalone firmware tests supply their own LVGL widget types and operations.
namespace espcontrol::lvgl_flags {
template<uint32_t Flags, class Widget> void set(Widget *obj, bool enabled) {
  if (enabled)
    lv_obj_add_flag(obj, Flags);
  else
    lv_obj_clear_flag(obj, Flags);
}

template<uint32_t Flag, class Widget> bool is_set(Widget *obj) {
  return lv_obj_has_flag(obj, Flag);
}
}  // namespace espcontrol::lvgl_flags
