#include "artwork_image.h"
#include "esphome/core/version.h"

#if (defined(CONFIG_IDF_TARGET_ESP32P4) || defined(CONFIG_IDF_TARGET_ESP32S3)) && defined(USE_LVGL) && ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "driver/ppa.h"
#else
#include "image_pipeline_policy.h"
#endif
#include "esp_heap_caps.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "esphome/core/log.h"

namespace esphome::artwork_image {
namespace {

constexpr uint32_t DURATION_MS = 1000;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
constexpr uint32_t FRAME_MS = 33;
#else
constexpr uint32_t FRAME_MS = 50;  // Leave time for the S3's RGB scanout and touch handling.
#endif

class PhotoCrossfade {
 public:
  // The caller has just bound the completed image to the widget. Its descriptor
  // has a stable address but ArtworkImage replaces the pixels on promotion.
  void present(lv_obj_t *widget, ArtworkImage &image) {
    auto *next = image.get_lv_image_dsc();
    if (next->data == last_.data && timer_) {
      lv_image_set_src(widget, &frame_);  // A cached response during this fade.
      return;
    }
    finish();
    const auto previous = last_;
    last_ = {};
    if (image.image_is_animated() || next->header.cf != LV_COLOR_FORMAT_RGB565 ||
        next->header.stride != next->header.w * 2) return;
    last_ = *next;
    if (!previous.data || previous.data == next->data || previous.header.w != next->header.w ||
        previous.header.h != next->header.h) return;

    old_ = image.take_retired_pixels(previous.data);
    if (!old_) return;
    source_ = next;
    widget_ = widget;
    frame_ = *next;
    if (prepare_output() && blend(0)) {
      frame_.data = output_;
      started_ = lv_tick_get();
      timer_ = lv_timer_create(tick, FRAME_MS, this);
      if (timer_) {
        lv_image_set_src(widget_, &frame_);
        return;
      }
    }
    ESP_LOGW("photo_crossfade", "Blend unavailable; showing the completed photo");
    finish();
  }

  void reset() {
    finish();
    last_ = {};
  }

 private:
  static void tick(lv_timer_t *timer) {
    auto &fade = *static_cast<PhotoCrossfade *>(lv_timer_get_user_data(timer));
    uint32_t elapsed = lv_tick_elaps(fade.started_);
    if (fade.source_->data != fade.last_.data || elapsed >= DURATION_MS ||
        !fade.blend(static_cast<uint8_t>(elapsed * 255 / DURATION_MS))) {
      fade.finish();
      return;
    }
    lv_image_cache_drop(&fade.frame_);
    lv_obj_invalidate(fade.widget_);
  }

  bool prepare_output() {
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    // PPA output address and length must be cache-line aligned.
    constexpr size_t alignment = 128;
    capacity_ = (frame_.data_size + alignment - 1) & ~(alignment - 1);
    output_ = static_cast<uint8_t *>(heap_caps_aligned_alloc(alignment, capacity_, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA));
    ppa_client_config_t config{};
    config.oper_type = PPA_OPERATION_BLEND;
    config.data_burst_length = PPA_DATA_BURST_LENGTH_32;
    return output_ && ppa_register_client(&config, &client_) == ESP_OK;
#else
    const size_t bytes = frame_.data_size;
    if (!background_transfer_psram_growth_preserves_reserve(heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                                                            0, bytes, IMAGE_PIPELINE_S3_PSRAM_HEADROOM_BYTES))
      return false;
    output_ = static_cast<uint8_t *>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return output_ != nullptr;
#endif
  }

  bool blend(uint8_t alpha) {
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    ppa_blend_oper_config_t config{};
    for (auto *input : {&config.in_bg, &config.in_fg}) {
      input->pic_w = input->block_w = frame_.header.w;
      input->pic_h = input->block_h = frame_.header.h;
      input->blend_cm = PPA_BLEND_COLOR_MODE_RGB565;
    }
    config.in_bg.buffer = old_;
    config.in_fg.buffer = source_->data;
    config.out.buffer = output_;
    config.out.buffer_size = capacity_;
    config.out.pic_w = frame_.header.w;
    config.out.pic_h = frame_.header.h;
    config.out.blend_cm = PPA_BLEND_COLOR_MODE_RGB565;
    config.bg_alpha_update_mode = PPA_ALPHA_NO_CHANGE;
    config.fg_alpha_update_mode = PPA_ALPHA_FIX_VALUE;
    config.fg_alpha_fix_val = alpha;
    // Complete one frame on the LVGL thread before the widget can draw it.
    config.mode = PPA_TRANS_MODE_BLOCKING;
    return ppa_do_blend(client_, &config) == ESP_OK;
#else
    // Five fractional bits keep red and blue in independent lanes of a 32-bit sum.
    // Always read the two original RGB565 frames, avoiding accumulated rounding.
    const unsigned incoming_weight = (alpha + 4u) >> 3;
    const unsigned outgoing_weight = 32u - incoming_weight;
    const auto *from = reinterpret_cast<const uint16_t *>(old_);
    const auto *to = reinterpret_cast<const uint16_t *>(source_->data);
    auto *dest = reinterpret_cast<uint16_t *>(output_);
    for (size_t i = 0; i < frame_.data_size / sizeof(*dest); ++i) {
      const unsigned a = from[i], b = to[i];
      const unsigned rb = (a & 0xf81f) * outgoing_weight + (b & 0xf81f) * incoming_weight;
      const unsigned g = (a & 0x07e0) * outgoing_weight + (b & 0x07e0) * incoming_weight;
      dest[i] = ((rb >> 5) & 0xf81f) | ((g >> 5) & 0x07e0);
    }
    return true;
#endif
  }

  void finish() {
    if (!widget_) return;
    if (timer_) lv_timer_delete(timer_);
    timer_ = nullptr;
    lv_image_set_src(widget_, source_);
    lv_image_cache_drop(&frame_);
    widget_ = nullptr;
    source_ = nullptr;
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    if (client_) ppa_unregister_client(client_);
    client_ = nullptr;
#endif
    heap_caps_free(output_);
    output_ = nullptr;
    RAMAllocator<uint8_t>().deallocate(old_, frame_.data_size);
    old_ = nullptr;
  }

  lv_obj_t *widget_{};
  lv_timer_t *timer_{};
  const lv_image_dsc_t *source_{};
  lv_image_dsc_t frame_{}, last_{};
  uint8_t *old_{}, *output_{};
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  ppa_client_handle_t client_{};
  size_t capacity_{};
#endif
  uint32_t started_{};
};

PhotoCrossfade screensaver_fade;

}  // namespace

void present_screensaver_photo(lv_obj_t *widget, ArtworkImage &image) { screensaver_fade.present(widget, image); }
void reset_screensaver_photo() { screensaver_fade.reset(); }

}  // namespace esphome::artwork_image
#elif defined(USE_LVGL)
namespace esphome::artwork_image {
void present_screensaver_photo(lv_obj_t *, ArtworkImage &) {}
void reset_screensaver_photo() {}
}  // namespace esphome::artwork_image
#endif
