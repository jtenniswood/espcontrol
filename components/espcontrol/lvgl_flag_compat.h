#ifndef ESPCONTROL_LVGL_FLAG_COMPAT_H
#define ESPCONTROL_LVGL_FLAG_COMPAT_H

// Some host tests provide their own LVGL stubs.
#if __has_include("lvgl.h")
#include "lvgl.h"
#endif

// ESPHome 2026.10 uses LVGL 9.5. LVGL 9.6 supplies these functions directly.
#if LVGL_VERSION_MAJOR == 9 && LVGL_VERSION_MINOR == 5
#define ESPCONTROL_LVGL_FLAG_SETTER(name, flag)                           \
  inline void lv_obj_set_##name(lv_obj_t *obj, bool enabled) {             \
    lv_obj_set_flag(obj, LV_OBJ_FLAG_##flag, enabled);                     \
  }

ESPCONTROL_LVGL_FLAG_SETTER(adv_hittest, ADV_HITTEST)
ESPCONTROL_LVGL_FLAG_SETTER(checkable, CHECKABLE)
ESPCONTROL_LVGL_FLAG_SETTER(clickable, CLICKABLE)
ESPCONTROL_LVGL_FLAG_SETTER(event_bubble, EVENT_BUBBLE)
ESPCONTROL_LVGL_FLAG_SETTER(floating, FLOATING)
ESPCONTROL_LVGL_FLAG_SETTER(hidden, HIDDEN)
ESPCONTROL_LVGL_FLAG_SETTER(ignore_layout, IGNORE_LAYOUT)
ESPCONTROL_LVGL_FLAG_SETTER(scroll_chain_hor, SCROLL_CHAIN_HOR)
ESPCONTROL_LVGL_FLAG_SETTER(scrollable, SCROLLABLE)
ESPCONTROL_LVGL_FLAG_SETTER(send_draw_task_events, SEND_DRAW_TASK_EVENTS)
#undef ESPCONTROL_LVGL_FLAG_SETTER

inline bool lv_obj_is_hidden(const lv_obj_t *obj) {
  return lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

inline bool lv_obj_is_clickable(const lv_obj_t *obj) {
  return lv_obj_has_flag(obj, LV_OBJ_FLAG_CLICKABLE);
}

inline void lv_obj_set_user_flag(lv_obj_t *obj, uint32_t bit, bool enabled) {
  lv_obj_set_flag(obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_USER_1 << bit), enabled);
}

inline bool lv_obj_get_user_flag(lv_obj_t *obj, uint32_t bit) {
  return lv_obj_has_flag(obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_USER_1 << bit));
}
#endif

#endif  // ESPCONTROL_LVGL_FLAG_COMPAT_H
