#include "artwork_image.h"
#include "esphome/core/version.h"

#if defined(CONFIG_IDF_TARGET_ESP32P4) && defined(USE_LVGL) && ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 11, 0)
#include <algorithm>
#include <cstring>

#include "driver/ppa.h"
#include "esp_heap_caps.h"
#include "esphome/components/lvgl/lvgl_esphome.h"
#include "esphome/core/log.h"

namespace esphome::artwork_image {
namespace {

constexpr uint32_t FRAME_MS = 33;

// Shadow the composed screensaver in logical display coordinates. The normal
// ESPHome flush takes care of PPA rotation and the synchronous DSI transfer.
class PhotoCrossfade {
 public:
  void present(lvgl::LvglComponent *host, bool cached, bool animated, bool enabled, uint16_t duration_ms);
  void reset();

 private:
  static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels);
  static void tick(lv_timer_t *timer);
  bool blend(uint8_t alpha);
  void stop_fade();
  uint8_t *allocate() const {
    return static_cast<uint8_t *>(heap_caps_aligned_alloc(128, capacity_, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA));
  }
  bool geometry_matches() const {
    return host_->get_width() == width_ && host_->get_height() == height_ && host_->get_rotation() == rotation_;
  }

  lvgl::LvglComponent *host_{};
  lv_display_t *display_{};
  lv_display_flush_cb_t original_{};
  lv_timer_t *timer_{};
  ppa_client_handle_t client_{};
  HighFrequencyLoopRequester fast_loop_;
  uint8_t *target_{}, *from_{}, *mixed_{};
  size_t capacity_{};
  int width_{}, height_{}, rotation_{};
  bool captured_{}, waiting_for_target_{};
  uint16_t duration_ms_{};
  uint32_t started_{}, last_present_{}, longest_gap_{}, frames_{};
};

PhotoCrossfade fade;

void PhotoCrossfade::present(lvgl::LvglComponent *host, bool cached, bool animated, bool enabled, uint16_t duration_ms) {
  if (animated || (host_ && !geometry_matches())) reset();
  if (animated) return;
  if (!target_) {
    auto *display = host->get_disp();
    const int w = host->get_width(), h = host->get_height();
    const auto bytes = static_cast<size_t>(w) * h * sizeof(uint16_t);
    const auto *buf = lv_display_get_buf_active(display);
    // The saved ESPHome rotation buffer must also accommodate a whole frame.
    if (w <= 0 || h <= 0 || !buf || buf->data_size < bytes ||
        lv_display_get_render_mode(display) != LV_DISPLAY_RENDER_MODE_PARTIAL ||
        lv_display_get_color_format(display) != LV_COLOR_FORMAT_RGB565) return;
    capacity_ = (bytes + 127) & ~size_t(127);
    target_ = allocate();
    if (!target_) return;
    width_ = w;
    height_ = h;
    rotation_ = host->get_rotation();
    host_ = host;
    display_ = display;
    original_ = lv_display_get_flush_cb(display);
    lv_display_set_flush_cb(display, flush);
    lv_obj_invalidate(lv_display_get_screen_active(display));
    return;  // First slide is transferred normally while its snapshot is captured.
  }
  if (!enabled || duration_ms == 0) {
    if (timer_) {
      stop_fade();
      lv_obj_invalidate(lv_display_get_screen_active(display_));
    }
    return;
  }
  if (cached || !captured_) return;

  if (timer_) {
    // mixed_ contains the last pixels handed to the LCD, even on rapid Next.
    if (frames_) std::swap(from_, mixed_);
  } else {
    from_ = allocate();
    mixed_ = allocate();
    ppa_client_config_t config{};
    config.oper_type = PPA_OPERATION_BLEND;
    config.data_burst_length = PPA_DATA_BURST_LENGTH_32;
    if (!from_ || !mixed_ || ppa_register_client(&config, &client_) != ESP_OK ||
        !(timer_ = lv_timer_create(tick, FRAME_MS, this))) {
      stop_fade();
      return;  // LVGL still owns the new photo and its ordinary refresh.
    }
    std::swap(from_, target_);
    fast_loop_.start();
  }
  duration_ms_ = duration_ms;
  waiting_for_target_ = true;
  frames_ = longest_gap_ = 0;
  lv_obj_invalidate(lv_display_get_screen_active(display_));
}

void PhotoCrossfade::flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
  auto &f = fade;
  auto original = f.original_;
  const int w = lv_area_get_width(area), h = lv_area_get_height(area);
  if (!f.geometry_matches() || area->x1 < 0 || area->y1 < 0 || area->x2 >= f.width_ || area->y2 >= f.height_) {
    f.reset();
    original(display, area, pixels);
    return;
  }
  const size_t stride = lv_display_get_buf_active(display)->header.stride;
  const size_t row_bytes = w * sizeof(uint16_t);
  auto *dst = f.target_ + (area->y1 * f.width_ + area->x1) * sizeof(uint16_t);
  if (w == f.width_ && stride == row_bytes) {
    std::memcpy(dst, pixels, row_bytes * h);
  } else {
    for (int y = 0; y < h; ++y)
      std::memcpy(dst + y * f.width_ * sizeof(uint16_t), pixels + y * stride, row_bytes);
  }
  const bool last = lv_display_flush_is_last(display);
  if (!f.timer_) {
    if (last) f.captured_ = true;
    original(display, area, pixels);
    return;
  }
  if (!last || f.waiting_for_target_) {
    if (last) {
      f.waiting_for_target_ = false;
      f.started_ = f.last_present_ = lv_tick_get();
    }
    lv_display_flush_ready(display);
    return;
  }

  const uint32_t elapsed = lv_tick_elaps(f.started_);
  const bool done = elapsed >= f.duration_ms_ || !f.blend(static_cast<uint8_t>(elapsed * 255 / f.duration_ms_));
  const lv_area_t full{0, 0, f.width_ - 1, f.height_ - 1};
  original(display, &full, done ? f.target_ : f.mixed_);
  const auto now = lv_tick_get();
  f.longest_gap_ = std::max(f.longest_gap_, now - f.last_present_);
  f.last_present_ = now;
  ++f.frames_;
  if (done) {
    ESP_LOGI("photo_crossfade", "P4 fade: %u frames in %u ms, longest gap %u ms",
             (unsigned) f.frames_, (unsigned) (now - f.started_), (unsigned) f.longest_gap_);
    f.stop_fade();
  }
}

void PhotoCrossfade::tick(lv_timer_t *timer) {
  auto &f = *static_cast<PhotoCrossfade *>(lv_timer_get_user_data(timer));
  if (f.waiting_for_target_ || f.host_->is_paused()) return;
  // Request one real flush without redrawing the whole photo. Normal dirty
  // regions (clock, labels, dimming) are also captured into the destination.
  const lv_area_t pixel{0, 0, 0, 0};
  lv_obj_invalidate_area(lv_display_get_screen_active(f.display_), &pixel);
  lv_refr_now(f.display_);
}

bool PhotoCrossfade::blend(uint8_t alpha) {
  ppa_blend_oper_config_t config{};
  for (auto *input : {&config.in_bg, &config.in_fg}) {
    input->pic_w = input->block_w = width_;
    input->pic_h = input->block_h = height_;
    input->blend_cm = PPA_BLEND_COLOR_MODE_RGB565;
  }
  config.in_bg.buffer = from_;
  config.in_fg.buffer = target_;
  config.out.buffer = mixed_;
  config.out.buffer_size = capacity_;
  config.out.pic_w = width_;
  config.out.pic_h = height_;
  config.out.blend_cm = PPA_BLEND_COLOR_MODE_RGB565;
  config.bg_alpha_update_mode = PPA_ALPHA_NO_CHANGE;
  config.fg_alpha_update_mode = PPA_ALPHA_FIX_VALUE;
  config.fg_alpha_fix_val = alpha;
  config.mode = PPA_TRANS_MODE_BLOCKING;
  return ppa_do_blend(client_, &config) == ESP_OK;
}

void PhotoCrossfade::stop_fade() {
  if (timer_) lv_timer_delete(timer_);
  timer_ = nullptr;
  fast_loop_.stop();
  if (client_) ppa_unregister_client(client_);
  client_ = nullptr;
  heap_caps_free(from_);
  heap_caps_free(mixed_);
  from_ = mixed_ = nullptr;
  waiting_for_target_ = false;
}

void PhotoCrossfade::reset() {
  if (display_) lv_display_set_flush_cb(display_, original_);
  stop_fade();
  heap_caps_free(target_);
  target_ = nullptr;
  captured_ = false;
  display_ = nullptr;
  host_ = nullptr;
}

}  // namespace

void present_screensaver_photo(lvgl::LvglComponent *host, bool cached, bool animated, bool enabled, uint16_t duration_ms) {
  fade.present(host, cached, animated, enabled, duration_ms);
}
void reset_screensaver_photo() { fade.reset(); }

}  // namespace esphome::artwork_image
#elif defined(USE_LVGL)
namespace esphome::artwork_image {
void present_screensaver_photo(lvgl::LvglComponent *, bool, bool, bool, uint16_t) {}
void reset_screensaver_photo() {}
}  // namespace esphome::artwork_image
#endif
