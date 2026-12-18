#pragma once

#ifndef ESPCONTROL_LVGL_FLAG_STUBS

#include "lvgl.h"

namespace espcontrol::lvgl_flags {

#if LVGL_VERSION_MINOR >= 6
template<uint32_t> inline constexpr bool dependent_false = false;

inline void set_user_flag(lv_obj_t *obj, uint32_t bit, bool enabled) {
  // LVGL allocates optional widget attributes even when clearing an unset flag.
  if (lv_obj_get_user_flag(obj, bit) != enabled) lv_obj_set_user_flag(obj, bit, enabled);
}
#endif

// ESPHome 2026.10 uses LVGL 9.5, which still uses the generic flag API.
template<uint32_t Flags> inline void set(lv_obj_t *obj, bool enabled) {
#if LVGL_VERSION_MINOR >= 6
  if constexpr ((Flags & LV_OBJ_FLAG_IGNORE_LAYOUT) != 0) lv_obj_set_ignore_layout(obj, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_FLOATING) != 0) lv_obj_set_floating(obj, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_HIDDEN) != 0) lv_obj_set_hidden(obj, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_CLICKABLE) != 0) lv_obj_set_clickable(obj, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_CHECKABLE) != 0) lv_obj_set_checkable(obj, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_PRESS_LOCK) != 0) lv_obj_set_press_lock(obj, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_SCROLLABLE) != 0) lv_obj_set_scrollable(obj, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_SCROLL_CHAIN_HOR) != 0) lv_obj_set_scroll_chain_hor(obj, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_ADV_HITTEST) != 0) lv_obj_set_adv_hittest(obj, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_EVENT_BUBBLE) != 0) lv_obj_set_event_bubble(obj, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS) != 0) lv_obj_set_send_draw_task_events(obj, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_USER_1) != 0) set_user_flag(obj, 0, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_USER_2) != 0) set_user_flag(obj, 1, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_USER_3) != 0) set_user_flag(obj, 2, enabled);
  if constexpr ((Flags & LV_OBJ_FLAG_USER_4) != 0) set_user_flag(obj, 3, enabled);
  constexpr uint32_t supported_flags = LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_CHECKABLE |
      LV_OBJ_FLAG_PRESS_LOCK | LV_OBJ_FLAG_SCROLLABLE |
      LV_OBJ_FLAG_SCROLL_CHAIN_HOR | LV_OBJ_FLAG_ADV_HITTEST | LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING |
      LV_OBJ_FLAG_EVENT_BUBBLE | LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS | LV_OBJ_FLAG_USER_1 | LV_OBJ_FLAG_USER_2 |
      LV_OBJ_FLAG_USER_3 | LV_OBJ_FLAG_USER_4;
  static_assert((Flags & ~supported_flags) == 0, "Unsupported LVGL object flag");
#else
  lv_obj_set_flag(obj, static_cast<lv_obj_flag_t>(Flags), enabled);
#endif
}

template<uint32_t Flag> inline bool is_set(lv_obj_t *obj) {
#if LVGL_VERSION_MINOR >= 6
  if constexpr (Flag == LV_OBJ_FLAG_HIDDEN) return lv_obj_is_hidden(obj);
  else if constexpr (Flag == LV_OBJ_FLAG_CLICKABLE) return lv_obj_is_clickable(obj);
  else if constexpr (Flag == LV_OBJ_FLAG_USER_1) return lv_obj_get_user_flag(obj, 0);
  else if constexpr (Flag == LV_OBJ_FLAG_USER_2) return lv_obj_get_user_flag(obj, 1);
  else if constexpr (Flag == LV_OBJ_FLAG_USER_3) return lv_obj_get_user_flag(obj, 2);
  else if constexpr (Flag == LV_OBJ_FLAG_USER_4) return lv_obj_get_user_flag(obj, 3);
  else static_assert(dependent_false<Flag>, "Unsupported LVGL object flag query");
#else
  return lv_obj_has_flag(obj, static_cast<lv_obj_flag_t>(Flag));
#endif
}

}  // namespace espcontrol::lvgl_flags

#endif  // ESPCONTROL_LVGL_FLAG_STUBS
