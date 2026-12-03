#pragma once

#include "lvgl.h"

#if LV_USE_SNAPSHOT

#include <algorithm>
#include <cstdint>
#include <esp_heap_caps.h>

namespace espcontrol::media {

// The compact speaker rows sit on a solid panel. Store them as opaque RGB565
// images in PSRAM so a scroll only has to copy their already-rendered pixels.
class SpeakerRowCache {
 public:
  static constexpr size_t MAX_ROWS = 6;

  SpeakerRowCache() = default;
  SpeakerRowCache(const SpeakerRowCache &) = delete;
  SpeakerRowCache &operator=(const SpeakerRowCache &) = delete;
  ~SpeakerRowCache() { reset(); }

  void attach(lv_obj_t *row, lv_obj_t *panel, lv_obj_t *volume_down, lv_obj_t *volume_up,
              uint32_t transition_ms) {
    transition_ms_ = transition_ms;
    for (auto *control : {row, volume_down, volume_up}) {
      if (control && !lv_obj_add_event_cb(control, state_changed, LV_EVENT_STATE_CHANGED, this)) return;
    }
    if (lv_obj_add_event_cb(row, draw, static_cast<lv_event_code_t>(LV_EVENT_DRAW_MAIN | LV_EVENT_PREPROCESS), this))
      panel_ = panel;
  }

  void invalidate() { ready_ = false; }

  void reset() {
    ready_ = false;
    if (buffer_.data) {
      lv_image_cache_drop(&buffer_);
      heap_caps_free(buffer_.unaligned_data);
    }
    buffer_ = {};
  }

  bool current() const { return ready_; }
  bool resident() const { return buffer_.data != nullptr; }

  // Call outside the display refresh and only after layout is up to date.
  void warm(lv_obj_t *row) {
    if (ready_ || !plain_panel() || interactive(row) || lv_obj_is_hidden(row) ||
        lv_obj_get_style_opa(row, LV_PART_MAIN) != LV_OPA_COVER) return;
    if (settling_) {
      if (lv_tick_elaps(last_state_change_) <= transition_ms_) return;
      settling_ = false;
    }
    const auto width = lv_obj_get_width(row);
    const auto height = lv_obj_get_height(row);
    if (width <= 0 || height <= 0 || width > 480 || height > 120) return;

    constexpr auto format = LV_COLOR_FORMAT_RGB565;
    if (buffer_.header.w != width || buffer_.header.h != height) {
      reset();
      const auto stride = lv_draw_buf_width_to_stride(width, format);
      const auto size = (stride * height + LV_DRAW_BUF_ALIGN - 1) & ~(LV_DRAW_BUF_ALIGN - 1);
      auto *pixels = heap_caps_aligned_alloc(LV_DRAW_BUF_ALIGN, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (!pixels) return;
      if (lv_draw_buf_init(&buffer_, width, height, format, stride, pixels, size) != LV_RESULT_OK) {
        heap_caps_free(pixels);
        buffer_ = {};
        return;
      }
    }

    background_ = lv_obj_get_style_bg_color(panel_, LV_PART_MAIN);
    snapshotting_ = true;
    const auto result = lv_snapshot_take_to_draw_buf(row, format, &buffer_);
    snapshotting_ = false;
    if (result == LV_RESULT_OK && buffer_.header.w == width && buffer_.header.h == height)
      ready_ = true;
    else
      reset();
  }

 private:
  // Both press and release can animate background colors. Keep drawing the
  // live widgets until their last state change has settled.
  static void state_changed(lv_event_t *event) {
    auto &cache = *static_cast<SpeakerRowCache *>(lv_event_get_user_data(event));
    cache.invalidate();
    cache.last_state_change_ = lv_tick_get();
    cache.settling_ = true;
  }

  static bool interactive(lv_obj_t *row) {
    constexpr auto states = LV_STATE_PRESSED | LV_STATE_FOCUSED | LV_STATE_EDITED;
    if (lv_obj_get_state(row) & states) return true;
    for (uint32_t i = 0; i < lv_obj_get_child_count(row); ++i) {
      if (lv_obj_get_state(lv_obj_get_child(row, i)) & states) return true;
    }
    return false;
  }

  bool plain_panel() const {
    return panel_ && lv_obj_get_style_bg_opa(panel_, LV_PART_MAIN) == LV_OPA_COVER &&
           lv_obj_get_style_bg_grad_dir(panel_, LV_PART_MAIN) == LV_GRAD_DIR_NONE &&
           !lv_obj_get_style_bg_grad(panel_, LV_PART_MAIN);
  }

  bool covers(const lv_area_t &area) const {
    lv_area_t panel;
    lv_obj_get_coords(panel_, &panel);
    if (area.x1 < panel.x1 || area.x2 > panel.x2 || area.y1 < panel.y1 || area.y2 > panel.y2) return false;
    const auto radius = std::min(lv_obj_get_style_radius(panel_, LV_PART_MAIN),
                                 std::min(lv_area_get_width(&panel), lv_area_get_height(&panel)) / 2);
    const auto dx = std::max<int32_t>({0, panel.x1 + radius - area.x1, area.x2 - (panel.x2 - radius)});
    const auto dy = std::max<int32_t>({0, panel.y1 + radius - area.y1, area.y2 - (panel.y2 - radius)});
    // Leave antialiasing on the outside panel edge to the normal renderer.
    return dx == 0 || dy == 0 || dx * dx + dy * dy < (radius - 1) * (radius - 1);
  }

  static void draw(lv_event_t *event) {
    auto &cache = *static_cast<SpeakerRowCache *>(lv_event_get_user_data(event));
    auto *layer = lv_event_get_layer(event);
    if (cache.snapshotting_) {
      lv_draw_rect_dsc_t background;
      lv_draw_rect_dsc_init(&background);
      background.bg_color = cache.background_;
      background.bg_opa = LV_OPA_COVER;
      lv_draw_rect(layer, &background, &layer->buf_area);
      return;
    }

    auto *row = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    if (!cache.ready_ || layer->opa != LV_OPA_COVER || interactive(row) || !cache.plain_panel()) return;
    if (!lv_color_eq(cache.background_, lv_obj_get_style_bg_color(cache.panel_, LV_PART_MAIN))) {
      cache.invalidate();
      return;
    }

    lv_area_t area;
    lv_obj_get_coords(row, &area);
    if (cache.buffer_.header.w != lv_area_get_width(&area) || cache.buffer_.header.h != lv_area_get_height(&area) ||
        !cache.covers(layer->_clip_area)) return;
    lv_draw_image_dsc_t image;
    lv_draw_image_dsc_init(&image);
    image.src = &cache.buffer_;
    lv_draw_image(layer, &image, &area);

    // LVGL saved the current clip on the image task. An empty clip skips the
    // row's children, and the renderer restores the original clip on return.
    layer->_clip_area = {0, 0, -1, -1};
    lv_event_stop_processing(event);
  }

  lv_obj_t *panel_ = nullptr;
  lv_draw_buf_t buffer_{};
  lv_color_t background_{};
  bool ready_ = false;
  bool snapshotting_ = false;
  bool settling_ = false;
  uint32_t last_state_change_ = 0;
  uint32_t transition_ms_ = 0;
};

}  // namespace espcontrol::media

#endif
