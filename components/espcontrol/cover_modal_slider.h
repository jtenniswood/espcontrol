#pragma once

#include <algorithm>

#include "button_grid_modal_layout.h"
#include "lvgl_object_flags.h"
#include "theme_palette.h"

namespace espcontrol {

// The stock slider invalidates its entire track (including knob margins) for
// every sample. Draw the two moving parts directly so a small drag only has
// to refresh the strip between the old and new fill edges and handles.
struct CoverModalSlider {
  lv_obj_t *track = nullptr;
  int percent = 0;
  bool tilt = false;

  void create(lv_obj_t *panel, bool is_tilt, int initial, uint32_t accent, lv_event_cb_t input) {
    tilt = is_tilt;
    percent = initial;
    track = lv_obj_create(panel);
    if (!track) return;
    lv_obj_remove_style_all(track);
    lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(track, false);
    lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(track, true);
    lv_obj_set_style_bg_color(track, lv_color_hex(theme_display_color(current_theme().surface_primary)), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(track, lv_color_hex(accent), LV_PART_INDICATOR);
    lv_obj_add_event_cb(track, draw, LV_EVENT_DRAW_MAIN, this);
    lv_obj_add_event_cb(track, input, LV_EVENT_ALL, this);
  }

  void layout(const modal::DeviceProfile &profile, int card_width, int height, int center_y) const {
    if (!track) return;
    const int width = modal::uses_family(profile, modal::LayoutFamily::LARGE_LANDSCAPE)
                        ? card_width * 3 / 4 : card_width;
    lv_obj_set_size(track, width, height);
    lv_obj_align(track, LV_ALIGN_CENTER, 0, center_y);
    lv_obj_set_style_radius(track, std::clamp(width / 5, 18, 34), LV_PART_MAIN);
  }

  void set(int value) {
    if (!track || value == percent) return;
    lv_area_t area;
    lv_obj_get_coords(track, &area);
    const auto before = geometry(area);
    percent = value;
    const auto after = geometry(area);
    area.y1 = std::min<int32_t>({before.edge, after.edge, before.handle.y1, after.handle.y1});
    area.y2 = std::max<int32_t>({before.edge - 1, after.edge - 1, before.handle.y2, after.handle.y2});
    lv_obj_invalidate_area(track, &area);
  }

  void sample(lv_indev_t *input) {
    if (!input || lv_indev_get_type(input) != LV_INDEV_TYPE_POINTER) return;
    lv_point_t point;
    lv_indev_get_point(input, &point);
    lv_obj_transform_point(track, &point, LV_OBJ_POINT_TRANSFORM_FLAG_INVERSE_RECURSIVE);
    lv_area_t area;
    lv_obj_get_coords(track, &area);
    const int span = area.y2 - area.y1;
    if (span <= 0) return;
    const int distance = std::clamp<int>(area.y2 - point.y, 0, span);
    set((distance * 100 + span / 2) / span);
  }

 private:
  struct Geometry {
    int edge;
    lv_area_t handle;
  };

  Geometry geometry(const lv_area_t &area) const {
    const int width = lv_area_get_width(&area);
    const int height = lv_area_get_height(&area);
    const int radius = lv_obj_get_style_radius(track, LV_PART_MAIN);
    const int inset = std::max(16, radius * 3 / 4);
    const int handle_h = std::clamp(height / 70, 5, 8);
    const int handle_w = std::max(8, std::min(width - 12, std::max(20, width * 3 / 5)));
    const int x = area.x1 + width / 2 - handle_w / 2;
    int edge, y;
    if (tilt) {
      edge = height - height * percent / 100;
      y = inset + std::max(0, height - inset * 2 - handle_h) * (100 - percent) / 100;
    } else {
      // Position shades down from the top. Keep space for its handle even
      // when fully open, but leave that cap uncoloured at 100%.
      const int cap = std::min(height, std::max(height * (100 - percent) / 100, inset * 2 + 8));
      edge = percent == 100 ? 0 : cap;
      y = std::max(inset, cap - inset - handle_h);
    }
    y += area.y1;
    return {area.y1 + edge, {x, y, x + handle_w - 1, y + handle_h - 1}};
  }

  static void draw(lv_event_t *event) {
    const auto &slider = *static_cast<CoverModalSlider *>(lv_event_get_user_data(event));
    if (slider.track != lv_event_get_target(event)) return;
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(slider.track, &area);
    const auto shape = slider.geometry(area);
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.base.obj = slider.track;
    rect.bg_opa = lv_obj_get_style_opa_recursive(slider.track, LV_PART_MAIN);
    // Clip a rounded track at the straight fill edge, then restore the
    // original clip for the handle and subsequent draw tasks.
    const auto clip = layer->_clip_area;
    if (slider.tilt) layer->_clip_area.y1 = std::max<int32_t>(clip.y1, shape.edge);
    else layer->_clip_area.y2 = std::min<int32_t>(clip.y2, shape.edge - 1);
    if (layer->_clip_area.y1 <= layer->_clip_area.y2) {
      rect.radius = lv_obj_get_style_radius(slider.track, LV_PART_MAIN);
      rect.bg_color = lv_obj_get_style_bg_color(slider.track, LV_PART_INDICATOR);
      lv_draw_rect(layer, &rect, &area);
    }
    layer->_clip_area = clip;
    rect.radius = lv_area_get_height(&shape.handle) / 2;
    rect.bg_color = lv_color_hex(current_theme().text_primary);
    lv_draw_rect(layer, &rect, &shape.handle);
  }
};

}  // namespace espcontrol
