#include "artwork_image.h"
#include "image_pipeline_policy.h"
#include "esphome/core/log.h"
#ifdef USE_ESP32
#include "esp_heap_caps.h"
#endif

namespace esphome::artwork_image {
static const char *const TAG = "artwork_image";

// Main-loop state for a single hidden downloader shared by the card and screensaver.
// The pending hint is independent of the staged track: HA can announce C while
// the foreground is still processing the A -> B change.
struct NextCover {
  ArtworkImage *loader{nullptr}, *consumer{nullptr};
  uint32_t generation{0}, offered_at{0}, staged_at{0};
  uint64_t player{0}, current{0}, next{0}, staged_player{0}, staged_from{0}, staged_track{0};
  std::string url;
  bool attempted{false}, screensaver{false};
};
static NextCover next_cover;

static void drop_staged_cover() {
  auto &c = next_cover;
  c.consumer = nullptr;
  c.staged_player = c.staged_from = c.staged_track = 0;
  if (c.loader) c.loader->release();
}

void ArtworkImage::offer_next_cover(uint64_t player, uint64_t current, uint64_t next,
                                    const std::string &url) {
  auto &c = next_cover;
  if (!player) return;
  if (!current) {
    if (player == c.player) {
      drop_staged_cover();
      c = {};
    }
    return;
  }
  const bool valid = next && next != current && url.size() <= 4096 &&
                     (url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0);
  if (c.loader == this && c.player == player && c.current == current &&
      c.next == next && valid && c.url == url) {
    c.offered_at = millis();
    return;
  }
  // A queue edit for the same playing track supersedes even a completed image.
  // Preserve a hit for the track which has just started.
  if (c.staged_track && (c.staged_player != player || c.staged_track != current))
    drop_staged_cover();
  c.loader = this;
  c.player = player;
  c.current = current;
  c.next = valid ? next : 0;
  c.url = valid ? url : std::string{};
  c.offered_at = millis();
  c.attempted = false;
}

bool ArtworkImage::wants_next_cover() {
  return next_cover.next != 0 && !next_cover.attempted;
}

bool ArtworkImage::cover_memory_available_() const {
#ifdef USE_ESP32
  const size_t bytes = this->get_buffer_size_(this->fixed_width_, this->fixed_height_);
  const auto internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  const auto external = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
  return image_pipeline_memory_failure(true, heap_caps_get_free_size(internal),
             heap_caps_get_largest_free_block(internal), heap_caps_get_free_size(external),
             heap_caps_get_largest_free_block(external), bytes,
             bytes * 2 + IMAGE_PIPELINE_S3_COMPRESSED_TRANSFER_ALLOWANCE_BYTES,
             IMAGE_PIPELINE_S3_PSRAM_HEADROOM_BYTES, 40 * 1024, 24 * 1024) ==
         ImagePipelineMemoryFailure::NONE;
#else
  return false;
#endif
}

bool ArtworkImage::same_cover_size_(const ArtworkImage &other) const {
  return fixed_width_ == other.fixed_width_ && fixed_height_ == other.fixed_height_ &&
         resize_mode_ == other.resize_mode_ && fit_background_color_ == other.fit_background_color_ &&
         type_ == other.type_ && is_big_endian_ == other.is_big_endian_;
}

void ArtworkImage::prepare_next_cover(uint64_t player, uint64_t current) {
  auto &c = next_cover;
  if (!wants_next_cover() || c.player != player || c.current != current ||
      this->is_busy_() || !this->has_image() || !c.loader) return;
  auto &loader = *c.loader;
  if (c.staged_track == c.next && c.staged_player == player && same_cover_size_(loader)) {
    c.attempted = true;
    return;
  }
  if (c.consumer || !ImageService::instance().idle()) return;
  c.attempted = true;
  drop_staged_cover();
  if (!cover_memory_available_()) {
    ESP_LOGD(TAG, "Skipping next cover: insufficient memory");
    return;
  }
  loader.set_target_size(fixed_width_, fixed_height_);
  loader.set_resize_mode(resize_mode_);
  loader.set_fit_background_color(fit_background_color_);
  if (loader.request_update_url(c.url).empty()) return;
  c.staged_player = player;
  c.staged_from = current;
  c.staged_track = c.next;
  c.staged_at = millis();
  ESP_LOGD(TAG, "Preparing next cover %dx%d", fixed_width_, fixed_height_);
}

void ArtworkImage::maintain_next_cover(bool connected, bool screensaver) {
  auto &c = next_cover;
  if (!c.loader) return;
  if (c.screensaver != screensaver) {
    c.screensaver = screensaver;
    c.attempted = false;
  }
  // Expire speculative pixels even if playback stops or the view closes.
  constexpr uint32_t lifetime_ms = 60 * 60 * 1000;
  if (!connected || uint32_t(millis() - c.offered_at) >= lifetime_ms) {
    drop_staged_cover();
    c = {};
  } else if (c.staged_track && !c.consumer && !c.loader->is_busy_() &&
             (!c.loader->has_image() || !c.loader->cover_memory_available_() ||
              uint32_t(millis() - c.staged_at) >= lifetime_ms)) {
    drop_staged_cover();
  }
}

void ArtworkImage::match_next_cover(uint64_t player, uint64_t track) {
  auto &c = next_cover;
  if (c.staged_track && player == c.staged_player && track && track != c.staged_track &&
      track != c.staged_from) drop_staged_cover();
  if (!c.loader || !service_pending_ || !track || c.staged_player != player ||
      c.staged_track != track || !same_cover_size_(*c.loader) ||
      c.loader->is_busy_() || !c.loader->has_image()) return;
  c.consumer = this;
  c.generation = service_generation_;
}

bool ArtworkImage::use_next_cover_() {
  auto &c = next_cover;
  if (c.consumer != this) return false;
  c.consumer = nullptr;
  if (c.generation != service_generation_) return false;
  auto &source = *c.loader;
  if (!source.has_image() || !same_cover_size_(source)) return false;
  // Only the hidden downloader owns these pixels. Move them through the normal
  // promotion path so outstanding LVGL draws retain the previous frame.
  stop_animation_();
  discard_decode_buffer_();
  decode_buffer_ = source.buffer_;
  decode_buffer_width_ = source.buffer_width_;
  decode_buffer_height_ = source.buffer_height_;
  decode_content_width_ = source.buffer_content_width_;
  decode_content_height_ = source.buffer_content_height_;
  decode_offset_x_ = source.buffer_offset_x_;
  decode_offset_y_ = source.buffer_offset_y_;
  source.buffer_ = nullptr;
  source.data_start_ = nullptr;
  source.width_ = source.height_ = source.buffer_width_ = source.buffer_height_ = 0;
  source.invalidate_lvgl_cache_();
  if (c.current != c.staged_track) c.next = 0;
  c.staged_player = c.staged_from = c.staged_track = 0;
  if (!promote_decode_buffer_()) return false;
  ESP_LOGI(TAG, "Applied preloaded cover %dx%d", fixed_width_, fixed_height_);
  return true;
}

void ArtworkImage::yield_next_cover_() {
  auto &c = next_cover;
  if (c.consumer == this) c.consumer = nullptr;
  if (c.loader && c.loader != this && c.loader->is_busy_()) {
    drop_staged_cover();
    c.attempted = false;
  }
}

void ArtworkImage::forget_next_cover_match_() {
  if (next_cover.consumer == this) next_cover.consumer = nullptr;
}

bool ArtworkImage::is_next_cover_loader_() const {
  return this == next_cover.loader;
}

bool ArtworkImage::admit_next_cover_() const {
  return this != next_cover.loader || cover_memory_available_();
}

}  // namespace esphome::artwork_image
