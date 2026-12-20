#pragma once

#include <algorithm>

#include "button_grid_modal_layout.h"
#include "lvgl_object_flags.h"
#include "theme_palette.h"

namespace espcontrol {

// The stock slider invalidates its entire track (including knob margins) for
// every sample. Draw the two moving parts directly so a small drag only has
// to refresh the strip between the old and new fill edges and handles.
struct ModalLevelSlider {
  enum class Style : uint8_t { LIGHT, COVER_POSITION, COVER_TILT };
  lv_obj_t *track = nullptr;

  void create(lv_obj_t *panel, Style style, int initial, uint32_t accent, lv_event_cb_t input) {
    style_ = style;
    level_ = initial;
    range_ = 100;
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
    int width_percent = 100;
    if (modal::uses_family(profile, modal::LayoutFamily::WIDE_LANDSCAPE))
      width_percent = 40;
    else if (modal::uses_family(profile, modal::LayoutFamily::LARGE_LANDSCAPE))
      width_percent = 60;
    const int width = (card_width * width_percent + 50) / 100;
    layout(width, height, center_y);
  }

  void layout(int width, int height, int center_y) const {
    if (!track) return;
    lv_obj_set_size(track, width, height);
    lv_obj_align(track, LV_ALIGN_CENTER, 0, center_y);
    lv_obj_set_style_radius(track, std::clamp(width / 5, 18, 34), LV_PART_MAIN);
  }

  int percent() const { return (level_ * 100 + range_ / 2) / range_; }

  void set(int value, int range = 100) {
    if (!track || range <= 0 || value * range_ == level_ * range) return;
    lv_area_t area;
    lv_obj_get_coords(track, &area);
    const auto before = geometry(area);
    level_ = value;
    range_ = range;
    const auto after = geometry(area);
    // The curved leading corners move with the light panel too.
    const int extra = style_ == Style::LIGHT ? lv_obj_get_style_radius(track, LV_PART_MAIN) : 0;
    area.y1 = std::min<int32_t>({before.edge, after.edge, before.handle.y1, after.handle.y1});
    area.y2 = std::min<int32_t>(area.y2, std::max<int32_t>({
        before.edge + extra - 1, after.edge + extra - 1, before.handle.y2, after.handle.y2}));
    lv_obj_invalidate_area(track, &area);
  }

  static int input_delta(lv_event_t *event) {
    const auto code = lv_event_get_code(event);
    int delta = 0;
    if (code == LV_EVENT_ROTARY) delta = lv_event_get_rotary_diff(event);
    else {
      const auto key = lv_event_get_key(event);
      if (key == LV_KEY_RIGHT || key == LV_KEY_UP) delta = 1;
      if (key == LV_KEY_LEFT || key == LV_KEY_DOWN) delta = -1;
    }
    return delta;
  }

  void sample(lv_indev_t *input, bool pressed = false) {
    if (!input || lv_indev_get_type(input) != LV_INDEV_TYPE_POINTER) return;
    lv_point_t point;
    lv_indev_get_point(input, &point);
    lv_obj_transform_point(track, &point, LV_OBJ_POINT_TRANSFORM_FLAG_INVERSE_RECURSIVE);
    lv_area_t area;
    lv_obj_get_coords(track, &area);
    const int span = area.y2 - area.y1;
    if (span <= 0) return;
    int distance = std::clamp<int>(area.y2 - point.y, 0, span);
    if (style_ == Style::LIGHT) {
      // Grabbing the inset bar must not lower the level on first contact.
      // Release the offset near the bottom so a drag can still reach Off.
      if (pressed) {
        const auto bar = geometry(area).handle;
        const bool grabbed = distance > 0 && bar.y1 <= bar.y2 &&
                             point.x >= bar.x1 && point.x <= bar.x2 &&
                             point.y >= bar.y1 - 5 && point.y <= bar.y2 + 5;
        grab_offset_ = grabbed ? (level_ * span + range_ / 2) / range_ - distance : 0;
        taper_ = std::min(distance, grab_offset_);
      }
      const int offset = distance < taper_ ? grab_offset_ * distance / taper_ : grab_offset_;
      distance = std::min(span, distance + offset);
      // Clear the last pixels when the rounded command is zero.
      if (distance * 200 < span) distance = 0;
      if (grab_offset_ && distance == (level_ * span + range_ / 2) / range_) return;
    }
    set(distance, span);
  }

 private:
  Style style_ = Style::COVER_POSITION;
  int grab_offset_ = 0;
  int taper_ = 0;
  // Keep pointer samples in pixels and HA reports in percent. Rounding the
  // preview to whole percentages would skip several rows on a tall track.
  int level_ = 0;
  int range_ = 100;

  struct Geometry {
    int edge;
    lv_area_t handle;
  };

  Geometry geometry(const lv_area_t &area) const {
    const int width = lv_area_get_width(&area);
    const int height = lv_area_get_height(&area);
    const int radius = lv_obj_get_style_radius(track, LV_PART_MAIN);
    const int remaining = range_ - level_;
    const int edge = (height * remaining + range_ / 2) / range_;
    if (style_ == Style::LIGHT) {
      // Position the bar from the actual fill edge, in the same pixel space.
      // It slides out with the panel instead of leaving a minimum fill at 0%.
      const int x = area.x1 + width / 4;
      const int y = area.y1 + edge + width / 8;
      const int h = std::clamp(width / 32, 4, 8);
      return {area.y1 + edge, {x, y, x + width / 2 - 1, std::min<int>(area.y2 - 4, y + h - 1)}};
    }
    const int inset = std::max(16, radius * 3 / 4);
    const int handle_h = std::clamp(height / 70, 5, 8);
    const int handle_w = std::max(8, std::min(width - 12, std::max(20, width * 3 / 5)));
    const int x = area.x1 + width / 2 - handle_w / 2;
    const int travel = std::max(0, height - inset * 2 - handle_h);
    const int y = area.y1 + inset + (travel * remaining + range_ / 2) / range_;
    return {area.y1 + edge, {x, y, x + handle_w - 1, y + handle_h - 1}};
  }

  static void draw(lv_event_t *event) {
    const auto &slider = *static_cast<ModalLevelSlider *>(lv_event_get_user_data(event));
    if (slider.track != lv_event_get_target(event)) return;
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(slider.track, &area);
    const auto shape = slider.geometry(area);
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.base.obj = slider.track;
    rect.bg_opa = lv_obj_get_style_opa_recursive(slider.track, LV_PART_MAIN);
    const auto clip = layer->_clip_area;
    const int radius = lv_obj_get_style_radius(slider.track, LV_PART_MAIN);
    rect.bg_color = lv_obj_get_style_bg_color(slider.track, LV_PART_INDICATOR);
    rect.radius = radius;
    int start = shape.edge;
    if (slider.style_ == Style::LIGHT) {
      // Draw the moving top and the track's rounded base in disjoint strips.
      // Match the outer corner radius near full brightness.
      start = std::max<int>(shape.edge, area.y2 + 1 - radius);
      layer->_clip_area.y2 = std::min<int32_t>(clip.y2, start - 1);
      if (shape.edge < start && clip.y1 < start) {
        auto panel = area;
        panel.y1 = shape.edge;
        rect.radius = std::min<int>(start - shape.edge,
            std::max<int>(lv_area_get_width(&area) / 16, radius - (shape.edge - area.y1)));
        lv_draw_rect(layer, &rect, &panel);
      }
      layer->_clip_area = clip;
      rect.radius = radius;
    }
    if (slider.style_ == Style::COVER_POSITION)
      layer->_clip_area.y2 = std::min<int32_t>(clip.y2, shape.edge - 1);
    else
      layer->_clip_area.y1 = std::max<int32_t>(clip.y1, start);
    if (layer->_clip_area.y1 <= layer->_clip_area.y2) lv_draw_rect(layer, &rect, &area);
    layer->_clip_area = clip;
    if (shape.handle.y1 > shape.handle.y2) return;
    rect.radius = lv_area_get_height(&shape.handle) / 2;
    rect.bg_color = slider.style_ == Style::LIGHT ? lv_color_white() : lv_color_hex(current_theme().text_primary);
    lv_draw_rect(layer, &rect, &shape.handle);
  }
};

}  // namespace espcontrol
