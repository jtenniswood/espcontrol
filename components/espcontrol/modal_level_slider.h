#pragma once

#include <algorithm>

#include "button_grid_modal_layout.h"
#include "lvgl_object_flags.h"
#include "src/misc/lv_area_private.h"
#include "theme_palette.h"

namespace espcontrol {

// The stock slider invalidates its entire track (including knob margins) for
// every sample. Draw the two moving parts directly so a small drag only has
// to refresh the strip between the old and new fill edges and handles.
struct ModalLevelSlider {
  enum class Fill : uint8_t { FROM_BOTTOM, FROM_TOP, FROM_LEFT };
  lv_obj_t *track = nullptr;

  void create(lv_obj_t *panel, Fill fill, int initial, uint32_t accent, lv_event_cb_t input) {
    fill_ = fill;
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
    const int before = filled(area);
    level_ = value;
    range_ = range;
    const int after = filled(area);
    if (before == after) return;
    // Include the bar and moving corners in the dirty strip.
    const int margin = std::max<int>(lv_obj_get_style_radius(track, LV_PART_MAIN), thickness(area) / 8 + 8);
    area = strip(area, std::max(0, std::min(before, after) - margin), std::max(before, after));
    lv_obj_invalidate_area(track, &area);
  }

  static bool input_event(lv_event_code_t code) {
    return code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_RELEASED ||
           code == LV_EVENT_PRESS_LOST || code == LV_EVENT_INDEV_RESET ||
           code == LV_EVENT_KEY || code == LV_EVENT_ROTARY;
  }

  // Callers validate the active modal and handle cancellation before sampling.
  bool update(lv_event_t *event, bool &dragging) {
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_KEY || code == LV_EVENT_ROTARY) {
      const int delta = input_delta(event);
      if (!delta) return false;
      dragging = true;
      set(std::clamp(percent() + delta, 0, 100));
      return true;
    }
    if (code == LV_EVENT_PRESSED) dragging = true;
    if (!dragging) return false;
    sample(lv_event_get_indev(event), code == LV_EVENT_PRESSED);
    if (code == LV_EVENT_RELEASED) dragging = false;
    return true;
  }

 private:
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

  void sample(lv_indev_t *input, bool pressed) {
    if (!input || lv_indev_get_type(input) != LV_INDEV_TYPE_POINTER) return;
    lv_point_t point;
    lv_indev_get_point(input, &point);
    lv_obj_transform_point(track, &point, LV_OBJ_POINT_TRANSFORM_FLAG_INVERSE_RECURSIVE);
    lv_area_t area;
    lv_obj_get_coords(track, &area);
    const int span = length(area) - 1;
    if (span <= 0) return;
    int distance = fill_ == Fill::FROM_LEFT ? point.x - area.x1 :
                   fill_ == Fill::FROM_TOP ? point.y - area.y1 : area.y2 - point.y;
    distance = std::clamp(distance, 0, span);
    const int current = (fill_level() * span + range_ / 2) / range_;
    // Preserve the starting level when grabbing the bar. Release the offset
    // near the empty end so the user can drag all the way to zero.
    if (pressed) {
      const auto bar = handle(area, filled(area));
      const bool grabbed = distance > 0 && bar.y1 <= bar.y2 && bar.x1 <= bar.x2 &&
                           point.x >= bar.x1 - 5 && point.x <= bar.x2 + 5 &&
                           point.y >= bar.y1 - 5 && point.y <= bar.y2 + 5;
      grab_offset_ = grabbed ? current - distance : 0;
      taper_ = std::min(distance, grab_offset_);
    }
    const int offset = distance < taper_ ? grab_offset_ * distance / taper_ : grab_offset_;
    distance = std::clamp(distance + offset, 0, span);
    if (distance * 200 < span) distance = 0;
    if (grab_offset_ && distance == current) return;
    set(fill_ == Fill::FROM_TOP ? span - distance : distance, span);
  }

  Fill fill_ = Fill::FROM_BOTTOM;
  int grab_offset_ = 0;
  int taper_ = 0;
  // Keep pointer samples in pixels and HA reports in percent.
  int level_ = 0;
  int range_ = 100;

  // The cover's reported percentage is how far it is open. Its colour
  // represents the closed portion, growing down from the top.
  int fill_level() const { return fill_ == Fill::FROM_TOP ? range_ - level_ : level_; }
  int length(const lv_area_t &a) const {
    return fill_ == Fill::FROM_LEFT ? lv_area_get_width(&a) : lv_area_get_height(&a);
  }
  int thickness(const lv_area_t &a) const {
    return fill_ == Fill::FROM_LEFT ? lv_area_get_height(&a) : lv_area_get_width(&a);
  }
  int filled(const lv_area_t &a) const { return (length(a) * fill_level() + range_ / 2) / range_; }

  // Half-open distances from the fixed end of the track.
  lv_area_t strip(lv_area_t a, int begin, int end) const {
    if (fill_ == Fill::FROM_LEFT) {
      a.x2 = a.x1 + end - 1;
      a.x1 += begin;
    } else if (fill_ == Fill::FROM_TOP) {
      a.y2 = a.y1 + end - 1;
      a.y1 += begin;
    } else {
      a.y1 = a.y2 - end + 1;
      a.y2 -= begin;
    }
    return a;
  }

  lv_area_t handle(const lv_area_t &area, int edge) const {
    const int width = thickness(area);
    const int end = edge - width / 8;
    auto bar = strip(area, std::max(4, end - std::clamp(width / 32, 4, 8)), end);
    if (fill_ == Fill::FROM_LEFT) {
      bar.y1 += width / 4;
      bar.y2 = bar.y1 + width / 2 - 1;
    } else {
      bar.x1 += width / 4;
      bar.x2 = bar.x1 + width / 2 - 1;
    }
    return bar;
  }

  static void draw(lv_event_t *event) {
    const auto &slider = *static_cast<ModalLevelSlider *>(lv_event_get_user_data(event));
    if (slider.track != lv_event_get_target(event)) return;
    auto *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(slider.track, &area);
    const int edge = slider.filled(area);
    if (edge <= 0) return;
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.base.obj = slider.track;
    rect.bg_opa = lv_obj_get_style_opa_recursive(slider.track, LV_PART_MAIN);
    rect.bg_color = lv_obj_get_style_bg_color(slider.track, LV_PART_INDICATOR);
    const int radius = lv_obj_get_style_radius(slider.track, LV_PART_MAIN);
    // The fixed end follows the track radius. The moving edge has smaller
    // corners until it reaches the far end. Never draw the same strip twice.
    const auto clip = layer->_clip_area;
    const auto draw_strip = [&](lv_area_t bounds, lv_area_t band, int rounding) {
      if (lv_area_intersect(&layer->_clip_area, &clip, &band)) {
        rect.radius = rounding;
        lv_draw_rect(layer, &rect, &bounds);
      }
      layer->_clip_area = clip;
    };
    if (edge > radius) {
      const int gap = slider.length(area) - edge;
      const int corner = std::min(edge - radius, std::max(slider.thickness(area) / 16, radius - gap));
      draw_strip(slider.strip(area, 0, edge), slider.strip(area, radius, edge), corner);
    }
    draw_strip(area, slider.strip(area, 0, std::min(edge, radius)), radius);
    const auto bar = slider.handle(area, edge);
    if (bar.x1 > bar.x2 || bar.y1 > bar.y2) return;
    rect.radius = slider.length(bar) / 2;
    rect.bg_color = lv_color_white();
    lv_draw_rect(layer, &rect, &bar);
  }
};

}  // namespace espcontrol
