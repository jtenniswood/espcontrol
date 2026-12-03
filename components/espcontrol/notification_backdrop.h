#pragma once

#ifdef USE_LVGL
#include <algorithm>
#include <vector>

#include "lvgl.h"

namespace espcontrol {

// LVGL renders the screen before its top layer, even if a top-layer object
// covers it. Suppress only drawing so navigation, visibility and state updates
// can continue under the notification and pick up where they left off.
class NotificationBackdrop {
 public:
  void show(lv_obj_t *overlay) {
    if (overlay_ != overlay) {
      hide();
      overlay_ = overlay;
      display_ = lv_obj_get_display(overlay);
      if (!styled_) {
        lv_style_init(&no_draw_);
        lv_style_set_opa_layered(&no_draw_, LV_OPA_TRANSP);
        styled_ = true;
      }
      lv_display_add_event_cb(display_, before_refresh, LV_EVENT_REFR_START, this);
    }
    sync();
  }

  void hide() {
    if (!display_) return;
    lv_display_remove_event_cb_with_user_data(display_, before_refresh, this);
    for (auto *object : covered_) restore(object);
    covered_.clear();
    overlay_ = nullptr;
    display_ = nullptr;
  }

 private:
  static void before_refresh(lv_event_t *event) {
    static_cast<NotificationBackdrop *>(lv_event_get_user_data(event))->sync();
  }

  static void on_delete(lv_event_t *event) {
    auto *self = static_cast<NotificationBackdrop *>(lv_event_get_user_data(event));
    const auto *object = lv_event_get_target_obj(event);
    auto &covered = self->covered_;
    covered.erase(std::remove(covered.begin(), covered.end(), object), covered.end());
  }

  void restore(lv_obj_t *object) {
    lv_obj_remove_event_cb_with_user_data(object, on_delete, this);
    lv_obj_remove_style(object, &no_draw_, LV_PART_MAIN);
  }

  void suppress(lv_obj_t *object) {
    if (!object || std::find(covered_.begin(), covered_.end(), object) != covered_.end()) return;
    covered_.push_back(object);
    lv_obj_add_event_cb(object, on_delete, LV_EVENT_DELETE, this);
    lv_obj_add_style(object, &no_draw_, LV_PART_MAIN);
  }

  void sync() {
    auto *active = lv_display_get_screen_active(display_);
    auto *previous = lv_display_get_screen_prev(display_);
    auto *bottom = lv_display_get_layer_bottom(display_);
    auto *top = lv_display_get_layer_top(display_);
    const int32_t overlay_index = lv_obj_get_index(overlay_);

    // Refresh can begin after a screen change or a higher-priority overlay
    // moves forward. Release our style as soon as an object is no longer behind us.
    for (auto it = covered_.begin(); it != covered_.end();) {
      auto *object = *it;
      if (object == active || object == previous || object == bottom ||
          (lv_obj_get_parent(object) == top && lv_obj_get_index(object) < overlay_index)) {
        ++it;
      } else {
        it = covered_.erase(it);
        restore(object);
      }
    }
    suppress(active);
    suppress(previous);
    suppress(bottom);
    for (int32_t index = 0; index < overlay_index; ++index)
      suppress(lv_obj_get_child(top, index));
  }

  lv_obj_t *overlay_{nullptr};
  lv_display_t *display_{nullptr};
  lv_style_t no_draw_{};
  bool styled_{false};
  std::vector<lv_obj_t *> covered_;
};

inline NotificationBackdrop &notification_backdrop() {
  static NotificationBackdrop backdrop;
  return backdrop;
}

}  // namespace espcontrol
#endif
