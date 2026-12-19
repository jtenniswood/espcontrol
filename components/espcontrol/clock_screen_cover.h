#pragma once

#include "lvgl_object_flags.h"
#include "src/core/lv_refr_private.h"

namespace espcontrol {

// LVGL draws the active screen before the top layer, even when the clock
// covers every pixel. Only hide the permanent dashboard, never a setup page
// or a modal, and only undo a hide that we own.
class ClockScreenCover {
 public:
  void cover(lv_obj_t *dashboard) {
    if (!dashboard || dashboard != lv_screen_active() || lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(dashboard))
      return;
    dashboard_ = dashboard;
    lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(dashboard_, true);
  }

  // Only for an opaque, full-screen overlay with a freshly cleared RGB
  // back buffer. Damage queued by dashboard cleanup is fully covered too.
  void invalidate_content(lv_obj_t *overlay) {
    lv_obj_update_layout(overlay);
    auto *display = lv_obj_get_display(overlay);
    lv_inv_area(display, nullptr);
    for (uint32_t i = 0; i < lv_obj_get_child_count(overlay); ++i)
      lv_obj_invalidate(lv_obj_get_child(overlay, i));
  }

  void restore() {
    if (!dashboard_) return;
    lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(dashboard_, false);
    dashboard_ = nullptr;
  }

  bool covers(lv_obj_t *dashboard) const { return dashboard_ && dashboard_ == dashboard; }

 private:
  lv_obj_t *dashboard_{nullptr};
};

inline ClockScreenCover &clock_screen_cover() {
  static ClockScreenCover cover;
  return cover;
}

}  // namespace espcontrol
