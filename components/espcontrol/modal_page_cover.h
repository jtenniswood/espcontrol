#pragma once

#include "lvgl_object_flags.h"

namespace espcontrol::modal_page_cover {

// The page and the top/system layers render separately. Expose the opaque
// panel to the page's cover search without drawing it twice or taking input.
inline void check(lv_event_t *event) {
  auto *panel = static_cast<lv_obj_t *>(lv_event_get_user_data(event));
  const auto &area = *lv_event_get_cover_area(event);
  auto visible = area;
  if (!lv_obj_area_is_visible(panel, &visible) || visible.x1 != area.x1 || visible.y1 != area.y1 ||
      visible.x2 != area.x2 || visible.y2 != area.y2) return;

  for (auto *obj = panel; obj; obj = lv_obj_get_parent(obj)) {
    if (lv_obj_get_style_opa(obj, LV_PART_MAIN) != LV_OPA_COVER ||
        lv_obj_get_style_opa_layered(obj, LV_PART_MAIN) != LV_OPA_COVER ||
        lv_obj_get_style_blend_mode(obj, LV_PART_MAIN) != LV_BLEND_MODE_NORMAL ||
        lv_obj_get_style_bitmap_mask_src(obj, LV_PART_MAIN) ||
        (obj != panel && lv_obj_get_style_clip_corner(obj, LV_PART_MAIN))) return;
  }
  // Cover checks use untransformed coordinates. Fall back during transforms.
  lv_point_t points[] = {{area.x1, area.y1}, {area.x2 + 1, area.y1}, {area.x1, area.y2 + 1}};
  lv_obj_transform_point_array(panel, points, 3, LV_OBJ_POINT_TRANSFORM_FLAG_RECURSIVE);
  if (points[0].x != area.x1 || points[0].y != area.y1 ||
      points[1].x != area.x2 + 1 || points[1].y != area.y1 ||
      points[2].x != area.x1 || points[2].y != area.y2 + 1) return;

  if (lv_obj_get_style_clip_corner(panel, LV_PART_MAIN)) {
    // LVGL reports a masked result for the entire clipped image panel. Its
    // solid background still covers the interior between the rounded corners.
    if (lv_obj_get_style_bg_opa(panel, LV_PART_MAIN) != LV_OPA_COVER ||
        lv_obj_get_style_bg_grad_dir(panel, LV_PART_MAIN) != LV_GRAD_DIR_NONE ||
        lv_obj_get_style_bg_grad(panel, LV_PART_MAIN) ||
        lv_obj_get_style_transform_width(panel, LV_PART_MAIN) != 0 ||
        lv_obj_get_style_transform_height(panel, LV_PART_MAIN) != 0) return;
    lv_area_t bounds;
    lv_obj_get_coords(panel, &bounds);
    const auto radius = lv_obj_get_style_radius(panel, LV_PART_MAIN);
    if (area.x1 < bounds.x1 || area.y1 < bounds.y1 || area.x2 > bounds.x2 || area.y2 > bounds.y2 ||
        !((area.x1 >= bounds.x1 + radius && area.x2 <= bounds.x2 - radius) ||
          (area.y1 >= bounds.y1 + radius && area.y2 <= bounds.y2 - radius))) return;
  } else {
    lv_obj_send_event(panel, LV_EVENT_COVER_CHECK, lv_event_get_param(event));
  }
  // Keep the panel's answer before the transparent marker's default handler.
  lv_event_stop_processing(event);
}

inline void delete_marker(lv_event_t *event) {
  lv_obj_delete(static_cast<lv_obj_t *>(lv_event_get_user_data(event)));
}

inline void follow_screen(lv_event_t *event) {
  auto *marker = static_cast<lv_obj_t *>(lv_event_get_user_data(event));
  auto *screen = static_cast<lv_obj_t *>(lv_event_get_param(event));
  if (screen && lv_obj_get_parent(marker) != screen) {
    lv_obj_set_parent(marker, screen);
    lv_obj_center(marker);
  }
}

inline void detach_panel(lv_event_t *event) {
  auto *panel = static_cast<lv_obj_t *>(lv_event_get_user_data(event));
  auto *marker = static_cast<lv_obj_t *>(lv_event_get_target(event));
  lv_display_remove_event_cb_with_user_data(lv_obj_get_display(panel), follow_screen, marker);
  lv_obj_remove_event_cb_with_user_data(panel, delete_marker, marker);
}

inline void attach(lv_obj_t *panel) {
  if (!panel) return;
  auto *display = lv_obj_get_display(panel);
  auto *screen = lv_display_get_screen_active(display);
  if (!screen) return;
  auto *marker = lv_obj_create(screen);
  if (!marker) return;
  lv_obj_remove_style_all(marker);
  lvgl_flags::set<LV_OBJ_FLAG_FLOATING>(marker, true);
  lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE>(marker, false);
  lv_obj_set_size(marker, lv_pct(100), lv_pct(100));
  lv_obj_center(marker);
  // Either tree can disappear first during navigation or display shutdown.
  auto filter = static_cast<lv_event_code_t>(LV_EVENT_COVER_CHECK | LV_EVENT_PREPROCESS);
  if (!lv_obj_add_event_cb(marker, check, filter, panel) ||
      !lv_obj_add_event_cb(marker, detach_panel, LV_EVENT_DELETE, panel) ||
      !lv_obj_add_event_cb(panel, delete_marker, LV_EVENT_DELETE, marker) ||
      !lv_display_add_event_cb(display, follow_screen, LV_EVENT_SCREEN_LOADED, marker))
    lv_obj_delete(marker);
}

}  // namespace espcontrol::modal_page_cover
