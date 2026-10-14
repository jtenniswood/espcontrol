#pragma once

#include "lvgl_object_flags.h"

#include "page_scene_selection.h"

// Internal implementation detail for button_grid.h. Include button_grid.h from device YAML.

#ifdef ESP_PLATFORM
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

#include "esphome/core/version.h"
#include "card_asset_service.h"
#include "artwork_controller.h"
#include "cover_art.h"
#include "../artwork_image/image_pipeline_policy.h"
#include <cstring>
#include <string_view>

constexpr uint32_t IMAGE_CARD_STARTUP_RETRY_MS = 45000;
constexpr uint32_t IMAGE_CARD_RETRY_INTERVAL_MS = 2000;
constexpr uint32_t IMAGE_CARD_API_RETRY_INTERVAL_MS = 250;
constexpr uint32_t IMAGE_CARD_ATTRIBUTE_REQUEST_TIMEOUT_MS = 10000;
constexpr uint32_t IMAGE_CARD_MIN_REPEAT_REFRESH_MS = 30000;
constexpr uint32_t IMAGE_CARD_MODAL_REFRESH_DELAY_MS = 1000;
constexpr uint32_t IMAGE_CARD_MODAL_REQUEST_DELAY_MS = 100;
constexpr uint32_t IMAGE_CARD_MODAL_CLEANUP_DELAY_MS = 100;
constexpr uint32_t IMAGE_CARD_CONSTRAINED_MODAL_CACHE_TTL_MS = 15000;
constexpr uint32_t IMAGE_CARD_MODAL_CLOSE_GUARD_MS = 350;
constexpr uint32_t IMAGE_CARD_MEDIA_ARTWORK_TRIGGER_DEBOUNCE_MS = 75;
constexpr uint32_t IMAGE_CARD_MEDIA_ARTWORK_RESPONSE_DEBOUNCE_MS = 300;
constexpr uint8_t IMAGE_CARD_MEDIA_ARTWORK_MAX_TIMEOUT_RETRIES = 3;
constexpr uint8_t IMAGE_CARD_STARTUP_DOWNLOAD_RETRIES = 10;
#ifndef ESPCONTROL_IMAGE_CARD_MAX_CONTEXTS
#define ESPCONTROL_IMAGE_CARD_MAX_CONTEXTS 6
#endif
constexpr int IMAGE_CARD_MAX_CONTEXTS = ESPCONTROL_IMAGE_CARD_MAX_CONTEXTS;
static_assert(IMAGE_CARD_MAX_CONTEXTS > 0,
              "ESPCONTROL_IMAGE_CARD_MAX_CONTEXTS must be positive");
constexpr int IMAGE_CARD_MODAL_MAX_TARGET_SIDE_PX =
    esphome::artwork_image::IMAGE_PIPELINE_STANDARD_MODAL_MAX_TARGET_SIDE_PX;
constexpr int IMAGE_CARD_CONSTRAINED_MODAL_MAX_TARGET_SIDE_PX =
    esphome::artwork_image::IMAGE_PIPELINE_CONSTRAINED_MODAL_MAX_TARGET_SIDE_PX;
constexpr size_t IMAGE_CARD_MEMORY_HEADROOM_BYTES =
    esphome::artwork_image::IMAGE_PIPELINE_S3_PSRAM_HEADROOM_BYTES;
constexpr size_t IMAGE_CARD_CONSTRAINED_INTERNAL_FREE_BYTES = 40 * 1024;
constexpr size_t IMAGE_CARD_CONSTRAINED_INTERNAL_LARGEST_BYTES = 24 * 1024;
constexpr lv_coord_t IMAGE_CARD_COMPACT_PORTRAIT_MODAL_BACK_BUTTON_REF_PX = 58;
constexpr const char *IMAGE_CARD_LOADING_ICON = "\U000F02E9";

struct ImageCardCtx {
  lv_obj_t *widget = nullptr;
  lv_obj_t *btn = nullptr;
  lv_obj_t *loading_widget = nullptr;
  lv_obj_t *loading_label = nullptr;
  const lv_font_t *icon_font = nullptr;
  const lv_font_t *label_font = nullptr;
  esphome::artwork_image::ArtworkImage *image = nullptr;
  esphome::artwork_image::ArtworkImage *modal_image = nullptr;
  std::string entity_id;
  std::string camera_name;
  std::string base_url;
  std::function<std::string()> base_url_provider;
  std::string source_url;
  std::string url;
  std::string modal_url;
  std::string cached_entity_id;
  std::string modal_source_url;
  std::string access_token;
  std::string rejected_camera_token;
  std::function<void(espcontrol::DisplayTakeoverKind)> begin_display_takeover;
  std::function<void(espcontrol::DisplayTakeoverKind)> end_display_takeover;
  uint32_t retry_deadline_ms = 0;
  uint32_t next_picture_retry_ms = 0;
  uint32_t next_download_retry_ms = 0;
  uint32_t last_download_completed_ms = 0;
  uint32_t modal_open_started_ms = 0;
  uint32_t last_tile_request_started_ms = 0;
  uint32_t last_modal_request_started_ms = 0;
  int width_compensation_percent = 100;
  int media_artwork_width_compensation_percent = 100;
  bool active = false;
  esphome::artwork_image::ArtworkImage *callbacks_bound_image = nullptr;
  bool requested_once = false;
  bool image_ready = false;
  bool download_active = false;
  bool show_label = false;
  bool modal_fit = false;
  uint32_t fit_background_color = 0;
  bool diagnostics_enabled = false;
  bool access_token_request_pending = false;
  uint32_t access_token_request_started_ms = 0;
  bool camera_refresh_pending = false;
  bool scheduled_tile_request = false;
  espcontrol::camera::RefreshSchedule refresh_schedule;
  espcontrol::camera::ActivityTrigger activity_trigger;
  espcontrol::camera::ImageRevision revision;
  std::string refresh_trigger_entity;
  bool explicit_picture_refresh = false;
  uint32_t revision_retry_ms = 0;
  bool media_artwork = false;
  bool media_artwork_suppressed = false;
  bool media_artwork_refresh_forced = false;
  lv_obj_t *media_overlay = nullptr;
  bool media_overlay_artwork_tint = false;
  std::function<void()> media_artwork_applied;
  std::string pending_fallback_picture;
  espcontrol::artwork::SourceCandidates media_artwork_sources;
  espcontrol::artwork::RefreshBatch media_artwork_refresh;
  espcontrol::artwork::RefreshTrigger media_artwork_trigger;
  uint8_t media_artwork_retry_mask = 0;
  uint8_t media_artwork_timeout_retries = 0;
  lv_timer_t *media_artwork_trigger_timer = nullptr;
  lv_timer_t *media_artwork_timer = nullptr;
  lv_timer_t *modal_cleanup_timer = nullptr;
  uint8_t startup_download_errors = 0;
  uint8_t camera_download_errors = 0;
  uint32_t camera_retry_after_ms = 0;
  bool camera_entity_unavailable = false;
};

struct ImageCardModalUi {
  ImageCardCtx *active = nullptr;
  lv_obj_t *overlay = nullptr;
  lv_obj_t *panel = nullptr;
  lv_obj_t *back_btn = nullptr;
  lv_obj_t *image_widget = nullptr;
  lv_obj_t *loading_widget = nullptr;
  lv_timer_t *request_timer = nullptr;
};

struct ImageCardModalCache {
  esphome::artwork_image::ArtworkImage *image = nullptr;
  std::string entity_id;
  std::string source_url;
  uint32_t cached_at_ms = 0;
  uint32_t fit_background_color = 0;
  bool modal_fit = false;
  lv_timer_t *expiry_timer = nullptr;
  bool ready = false;
};

inline ImageCardCtx *image_card_contexts() {
  static ImageCardCtx contexts[IMAGE_CARD_MAX_CONTEXTS];
  return contexts;
}

inline bool &image_card_pipeline_suspended_state() {
  static bool suspended = false;
  return suspended;
}

inline bool image_card_pipeline_suspended() {
  return image_card_pipeline_suspended_state();
}

inline void image_card_suspend_pipeline();
inline void image_card_resume_pipeline();

inline void image_card_schedule_source_refresh(ImageCardCtx *ctx, uint32_t delay_ms,
                                               const char *reason);
inline void card_background_refresh_due();
inline void image_card_request_source_url(ImageCardCtx *ctx, bool source_changed = false);
inline size_t image_card_estimated_buffer_bytes(int width, int height);
inline size_t image_card_estimated_pipeline_bytes(int width, int height);
inline void image_card_schedule_modal_cache_expiry(
    esphome::artwork_image::ArtworkImage *modal_image);

inline void image_card_release_download_slot(ImageCardCtx *ctx) {
  if (!ctx) return;
  ctx->download_active = false;
}

inline void image_card_preempt_active_tile_for_modal() {
  ImageCardCtx *contexts = image_card_contexts();
  for (int i = 0; i < IMAGE_CARD_MAX_CONTEXTS; i++) {
    ImageCardCtx *candidate = &contexts[i];
    if (!candidate->active || !candidate->download_active ||
        !candidate->image || !candidate->image->request_is_active()) {
      continue;
    }
    candidate->image->cancel_update();
    image_card_release_download_slot(candidate);
    const bool scheduled_request = candidate->scheduled_tile_request;
    candidate->scheduled_tile_request = false;
    if (scheduled_request) candidate->refresh_schedule.in_flight = false;
    if (!candidate->source_url.empty())
      candidate->next_download_retry_ms = esphome::millis() + IMAGE_CARD_MODAL_REFRESH_DELAY_MS;
    return;
  }
}
inline ImageCardModalUi &image_card_modal_ui() {
  static ImageCardModalUi ui;
  return ui;
}

inline ImageCardModalCache &image_card_modal_cache() {
  static ImageCardModalCache cache;
  return cache;
}

inline bool image_card_constrained_memory_profile() {
  return display_modal_is_constrained(display_active_modal_profile());
}

inline bool image_card_modal_cache_expired(uint32_t now = esphome::millis()) {
  ImageCardModalCache &cache = image_card_modal_cache();
  return esphome::artwork_image::image_pipeline_modal_cache_remaining_ms(
             cache.ready, cache.cached_at_ms, now,
             IMAGE_CARD_CONSTRAINED_MODAL_CACHE_TTL_MS) == 0;
}

inline bool image_card_retain_modal_cache(
    esphome::artwork_image::ArtworkImage *modal_image = nullptr) {
  const bool constrained = image_card_constrained_memory_profile();
  if (!constrained) {
    return esphome::artwork_image::image_pipeline_should_retain_modal_cache(
        false);
  }
  ImageCardModalCache &cache = image_card_modal_cache();
  if (!modal_image) modal_image = cache.image;
  const bool cache_ready = cache.ready && cache.image == modal_image &&
                           modal_image && modal_image->has_image();
  const int width = cache_ready ? modal_image->get_width() : 0;
  const int height = cache_ready ? modal_image->get_height() : 0;
  const size_t image_bytes = image_card_estimated_buffer_bytes(width, height);
  const size_t replacement_pipeline_bytes =
      image_card_estimated_pipeline_bytes(width, height);
#ifdef ESP_PLATFORM
  const size_t psram_free =
      heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  const size_t psram_largest =
      heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
#else
  const size_t psram_free = 0;
  const size_t psram_largest = 0;
#endif
  return esphome::artwork_image::image_pipeline_should_retain_modal_cache(
      true, cache_ready, image_card_modal_cache_expired(), psram_free,
      psram_largest, image_bytes, replacement_pipeline_bytes,
      IMAGE_CARD_MEMORY_HEADROOM_BYTES);
}

inline void image_card_cancel_modal_cache_expiry() {
  ImageCardModalCache &cache = image_card_modal_cache();
  if (!cache.expiry_timer) return;
  lv_timer_del(cache.expiry_timer);
  cache.expiry_timer = nullptr;
}

inline void image_card_release_modal_cache(
    esphome::artwork_image::ArtworkImage *modal_image) {
  if (!modal_image) return;
  ImageCardModalCache &cache = image_card_modal_cache();
  if (cache.image == modal_image) {
    image_card_cancel_modal_cache_expiry();
    cache = ImageCardModalCache();
  }
  modal_image->release();
}

inline void image_card_modal_cache_expiry_timer_cb(lv_timer_t *timer) {
  ImageCardModalCache &cache = image_card_modal_cache();
  auto *modal_image = static_cast<esphome::artwork_image::ArtworkImage *>(
      lv_timer_get_user_data(timer));
  if (cache.expiry_timer == timer) cache.expiry_timer = nullptr;
  lv_timer_del(timer);
  ImageCardCtx *active = image_card_modal_ui().active;
  if (active && active->modal_image == modal_image) {
    // The shared modal downloader can be used by another card while this
    // cache's timer is expiring. Keep the active image alive and restart the
    // retention window so cleanup can happen after the modal closes.
    if (cache.image == modal_image && cache.ready) {
      cache.cached_at_ms = esphome::millis();
      image_card_schedule_modal_cache_expiry(modal_image);
    }
    return;
  }
  image_card_release_modal_cache(modal_image);
}

inline void image_card_schedule_modal_cache_expiry(
    esphome::artwork_image::ArtworkImage *modal_image) {
  if (!modal_image || !image_card_constrained_memory_profile()) return;
  image_card_cancel_modal_cache_expiry();
  ImageCardModalCache &cache = image_card_modal_cache();
  const uint32_t remaining_ms =
      esphome::artwork_image::image_pipeline_modal_cache_remaining_ms(
          cache.ready, cache.cached_at_ms, esphome::millis(),
          IMAGE_CARD_CONSTRAINED_MODAL_CACHE_TTL_MS);
  if (remaining_ms == 0) {
    image_card_release_modal_cache(modal_image);
    return;
  }
  cache.expiry_timer = lv_timer_create(
      image_card_modal_cache_expiry_timer_cb,
      remaining_ms, modal_image);
  if (!cache.expiry_timer) image_card_release_modal_cache(modal_image);
}
inline void image_card_log_diagnostics(ImageCardCtx *ctx, const char *stage,
                                       lv_coord_t target_width = 0,
                                       lv_coord_t target_height = 0) {
  if (!ctx || !ctx->diagnostics_enabled) return;
  ImageCardModalUi &ui = image_card_modal_ui();
  uint32_t now = esphome::millis();
  uint32_t modal_age = ctx->modal_open_started_ms == 0 ? 0 : now - ctx->modal_open_started_ms;
  uint32_t tile_age = ctx->last_tile_request_started_ms == 0 ? 0 : now - ctx->last_tile_request_started_ms;
  uint32_t modal_request_age = ctx->last_modal_request_started_ms == 0 ? 0 : now - ctx->last_modal_request_started_ms;
#ifdef ESP_PLATFORM
  size_t internal_free = heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  size_t internal_min = heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  size_t internal_largest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  size_t psram_free = heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  size_t psram_largest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  UBaseType_t stack_high_water = uxTaskGetStackHighWaterMark(nullptr);
  int core = xPortGetCoreID();
  ESP_LOGI("image_card_diag",
           "%s entity=%s modal=%s image_ready=%s tile_dl=%s requested=%s target=%dx%d "
           "src_len=%u url_len=%u modal_url_len=%u modal_age=%lu tile_age=%lu modal_req_age=%lu "
           "internal_free=%u internal_min=%u internal_largest=%u psram_free=%u psram_largest=%u "
           "task_stack_free=%u core=%d",
           stage ? stage : "event", ctx->entity_id.c_str(),
           ui.active == ctx && ui.overlay ? "open" : "closed",
           ctx->image_ready ? "yes" : "no",
           ctx->download_active ? "yes" : "no",
           ctx->requested_once ? "yes" : "no",
           static_cast<int>(target_width), static_cast<int>(target_height),
           static_cast<unsigned>(ctx->source_url.size()),
           static_cast<unsigned>(ctx->url.size()),
           static_cast<unsigned>(ctx->modal_url.size()),
           static_cast<unsigned long>(modal_age),
           static_cast<unsigned long>(tile_age),
           static_cast<unsigned long>(modal_request_age),
           static_cast<unsigned>(internal_free),
           static_cast<unsigned>(internal_min),
           static_cast<unsigned>(internal_largest),
           static_cast<unsigned>(psram_free),
           static_cast<unsigned>(psram_largest),
           static_cast<unsigned>(stack_high_water),
           core);
#else
  ESP_LOGI("image_card_diag",
           "%s entity=%s modal=%s image_ready=%s tile_dl=%s requested=%s target=%dx%d "
           "src_len=%u url_len=%u modal_url_len=%u modal_age=%lu tile_age=%lu modal_req_age=%lu",
           stage ? stage : "event", ctx->entity_id.c_str(),
           ui.active == ctx && ui.overlay ? "open" : "closed",
           ctx->image_ready ? "yes" : "no",
           ctx->download_active ? "yes" : "no",
           ctx->requested_once ? "yes" : "no",
           static_cast<int>(target_width), static_cast<int>(target_height),
           static_cast<unsigned>(ctx->source_url.size()),
           static_cast<unsigned>(ctx->url.size()),
           static_cast<unsigned>(ctx->modal_url.size()),
           static_cast<unsigned long>(modal_age),
           static_cast<unsigned long>(tile_age),
           static_cast<unsigned long>(modal_request_age));
#endif
}

inline void image_card_style_modal_back_button(lv_obj_t *btn,
                                               const ControlModalLayout &layout) {
  if (!btn) return;
  control_modal_style_translucent_chrome_button(btn);
  if (!control_modal_uses_compact_portrait_tuning(layout)) return;

  lv_coord_t size = control_modal_scaled_px(
    IMAGE_CARD_COMPACT_PORTRAIT_MODAL_BACK_BUTTON_REF_PX, layout.short_side);
  if (size <= layout.back_size) return;
  lv_obj_set_size(btn, size, size);
  lv_obj_set_style_radius(btn, size / 2, LV_PART_MAIN);
  lv_obj_align(btn, LV_ALIGN_TOP_LEFT, layout.back_inset_x, layout.back_inset_y);
}

inline bool image_card_modal_active_for(ImageCardCtx *ctx) {
  ImageCardModalUi &ui = image_card_modal_ui();
  return ctx && ui.active == ctx && ui.overlay && ui.image_widget;
}

inline lv_obj_t *image_card_loading_widget(lv_obj_t *widget);
inline bool image_card_position_widget(lv_obj_t *btn, lv_obj_t *widget,
                                       lv_coord_t *target_width,
                                       lv_coord_t *target_height);
inline void image_card_move_label_foreground(lv_obj_t *loading_widget);
inline void image_card_align_label(lv_obj_t *label, lv_obj_t *btn,
                                   lv_coord_t x_offset = 0,
                                   lv_coord_t y_offset = 0);
inline void image_card_align_icon(lv_obj_t *icon, lv_obj_t *btn);
inline bool image_card_apply_modal_geometry(
  ImageCardCtx *ctx,
  esphome::artwork_image::ArtworkImage *image,
  lv_coord_t *target_width = nullptr,
  lv_coord_t *target_height = nullptr);
inline void image_card_show_modal_image(
  ImageCardCtx *ctx,
  esphome::artwork_image::ArtworkImage *image);
inline bool image_card_queue_modal_source_request(ImageCardCtx *ctx);
inline bool image_card_context_on_active_screen(ImageCardCtx *ctx);
inline void image_card_schedule_source_refresh(ImageCardCtx *ctx, uint32_t delay_ms,
                                               const char *reason);

inline uint32_t image_card_scale_for_size(lv_coord_t target_width, lv_coord_t target_height,
                                          int source_width, int source_height, bool fit) {
  if (target_width <= 0 || target_height <= 0 || source_width <= 0 || source_height <= 0) {
    return 256;
  }
  uint32_t scale_x = static_cast<uint32_t>(target_width) * 256u / static_cast<uint32_t>(source_width);
  uint32_t scale_y = static_cast<uint32_t>(target_height) * 256u / static_cast<uint32_t>(source_height);
  uint32_t scale = fit
    ? (scale_x < scale_y ? scale_x : scale_y)
    : (scale_x > scale_y ? scale_x : scale_y);
  return scale == 0 ? 1 : scale;
}

inline void image_card_set_widget_source(lv_obj_t *widget,
                                         esphome::artwork_image::ArtworkImage *image) {
  if (!widget || !image) return;
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
  lv_image_set_src(widget, image->get_lv_image_dsc());
#else
  lv_img_set_src(widget, image->get_lv_img_dsc());
#endif
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(widget, false);
  lv_obj_invalidate(widget);
}

inline void image_card_clear_widget_source(lv_obj_t *widget) {
  if (!widget) return;
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
  lv_image_set_src(widget, nullptr);
#else
  lv_img_set_src(widget, nullptr);
#endif
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(widget, true);
  lv_obj_invalidate(widget);
}

inline lv_style_selector_t image_card_pressed_selector() {
  return static_cast<lv_style_selector_t>(LV_PART_MAIN) |
         static_cast<lv_style_selector_t>(LV_STATE_PRESSED);
}

inline void image_card_apply_corner_clip(lv_obj_t *obj, lv_coord_t radius) {
  if (!obj) return;
  lv_obj_set_style_radius(obj, radius, LV_PART_MAIN);
  lv_obj_set_style_radius(obj, radius, image_card_pressed_selector());
  lv_obj_set_style_clip_corner(obj, true, LV_PART_MAIN);
  lv_obj_set_style_clip_corner(obj, true, image_card_pressed_selector());
}

inline esphome::artwork_image::ImageResizeMode image_card_tile_resize_mode(ImageCardCtx *ctx) {
  return ctx && !ctx->media_artwork && ctx->modal_fit
    ? esphome::artwork_image::ImageResizeMode::FIT
    : esphome::artwork_image::ImageResizeMode::COVER;
}

inline void image_card_apply_tile_image_align(lv_obj_t *widget, bool fit = false) {
  if (!widget) return;
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
  lv_image_set_inner_align(widget, fit ? LV_IMAGE_ALIGN_CONTAIN : LV_IMAGE_ALIGN_COVER);
#else
  (void) widget;
  (void) fit;
#endif
}

inline void image_card_sync_tile_corners(lv_obj_t *btn, lv_obj_t *widget) {
  if (!btn) return;
  lv_coord_t radius = lv_obj_get_style_radius(btn, LV_PART_MAIN);
  image_card_apply_corner_clip(btn, radius);
  image_card_apply_corner_clip(widget, radius);
  lv_obj_t *loading = image_card_loading_widget(widget);
  image_card_apply_corner_clip(loading, radius);
  if (loading) {
    lv_obj_set_style_clip_corner(loading, false, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(loading, false, image_card_pressed_selector());
  }
}

inline lv_obj_t *image_card_loading_widget(lv_obj_t *widget) {
  return widget ? static_cast<lv_obj_t *>(lv_obj_get_user_data(widget)) : nullptr;
}

inline lv_obj_t *image_card_loading_icon(lv_obj_t *loading_widget) {
  if (!loading_widget || lv_obj_get_child_cnt(loading_widget) < 1) return nullptr;
  return lv_obj_get_child(loading_widget, 0);
}

inline lv_obj_t *image_card_loading_label(lv_obj_t *loading_widget) {
  if (!loading_widget || lv_obj_get_child_cnt(loading_widget) < 2) return nullptr;
  return lv_obj_get_child(loading_widget, 1);
}

inline void image_card_set_configured_label_visible(lv_obj_t *loading_widget,
                                                     bool visible);

inline const lv_font_t *image_card_label_font_for_slot(const BtnSlot &s) {
  const lv_font_t *font = s.text_lbl
    ? lv_obj_get_style_text_font(s.text_lbl, LV_PART_MAIN)
    : nullptr;
  if (!font && s.btn) font = lv_obj_get_style_text_font(s.btn, LV_PART_MAIN);
  return font;
}

inline const lv_font_t *image_card_icon_font_for_slot(const BtnSlot &s) {
  const lv_font_t *font = s.icon_lbl
    ? lv_obj_get_style_text_font(s.icon_lbl, LV_PART_MAIN)
    : nullptr;
  if (!font && s.btn) font = lv_obj_get_style_text_font(s.btn, LV_PART_MAIN);
  return font;
}

inline void image_card_apply_loading_fonts(lv_obj_t *loading_widget,
                                           const lv_font_t *icon_font,
                                           const lv_font_t *label_font) {
  if (!loading_widget) return;
  if (label_font) lv_obj_set_style_text_font(loading_widget, label_font, LV_PART_MAIN);
  lv_obj_t *icon = image_card_loading_icon(loading_widget);
  if (icon && icon_font) lv_obj_set_style_text_font(icon, icon_font, LV_PART_MAIN);
  lv_obj_t *label = image_card_loading_label(loading_widget);
  if (label && label_font) lv_obj_set_style_text_font(label, label_font, LV_PART_MAIN);
}

inline void image_card_refresh_loading_layout(lv_obj_t *loading_widget) {
  if (!loading_widget) return;
  lv_obj_set_layout(loading_widget, 0);
  lv_obj_t *btn = lv_obj_get_parent(loading_widget);
  image_card_position_widget(btn, loading_widget, nullptr, nullptr);
  lv_obj_set_style_pad_all(loading_widget, 0, LV_PART_MAIN);
  lv_coord_t pad_left = btn ? lv_obj_get_style_pad_left(btn, LV_PART_MAIN) : 0;
  lv_coord_t pad_top = btn ? lv_obj_get_style_pad_top(btn, LV_PART_MAIN) : 0;
  lv_obj_t *icon = image_card_loading_icon(loading_widget);
  lv_obj_t *label = image_card_loading_label(loading_widget);
  if (icon) {
    lv_obj_set_width(icon, LV_SIZE_CONTENT);
    lv_obj_align(icon, LV_ALIGN_TOP_LEFT, pad_left, pad_top);
    lv_obj_move_foreground(icon);
  }
  if (label) {
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_obj_set_style_pad_all(label, 0, LV_PART_MAIN);
    lv_obj_t *configured_label = static_cast<lv_obj_t *>
      (lv_obj_get_user_data(loading_widget));
    bool aligned_to_configured_label = false;
    if (btn && configured_label) {
      // The configured label is the source of truth for the card's label
      // position. Copy its resolved screen geometry instead of rebuilding the
      // position from the overlay's size and the button padding; those values
      // do not describe the same content box on every display profile.
      lv_obj_update_layout(btn);
      lv_area_t configured_coords;
      lv_area_t loading_coords;
      lv_obj_get_coords(configured_label, &configured_coords);
      lv_obj_get_coords(loading_widget, &loading_coords);
      lv_coord_t configured_width = lv_area_get_width(&configured_coords);
      lv_coord_t configured_height = lv_area_get_height(&configured_coords);
      if (configured_width > 0 && configured_height > 0) {
        lv_obj_set_width(label, configured_width);
        lv_obj_set_height(label, configured_height);
        lv_obj_set_pos(
          label,
          configured_coords.x1 - loading_coords.x1,
          configured_coords.y1 - loading_coords.y1);
        aligned_to_configured_label = true;
      }
    }
    if (!aligned_to_configured_label) {
      lv_obj_set_width(label, lv_pct(100));
      lv_obj_set_height(label, LV_SIZE_CONTENT);
      lv_obj_align(label, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    }
    lv_obj_move_foreground(label);
  }
  lv_obj_update_layout(loading_widget);
}

inline void image_card_set_loading_state(lv_obj_t *loading_widget, const char *text) {
  if (!loading_widget) return;
  lv_obj_t *btn = lv_obj_get_parent(loading_widget);
  image_card_position_widget(btn, loading_widget, nullptr, nullptr);
  lv_obj_t *icon = image_card_loading_icon(loading_widget);
  lv_obj_t *label = image_card_loading_label(loading_widget);
  if (label) lv_label_set_display_text(label, espcontrol_i18n(text));
  image_card_set_configured_label_visible(loading_widget, false);
  image_card_refresh_loading_layout(loading_widget);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(loading_widget, false);
  lv_obj_move_foreground(loading_widget);
  image_card_move_label_foreground(loading_widget);
  lv_obj_invalidate(loading_widget);
}

inline void image_card_set_loading_state(ImageCardCtx *ctx, const char *text,
                                         bool force = false) {
  if (!ctx || !ctx->loading_widget) return;
  bool image_visible = ctx->widget && !espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(ctx->widget);
  if (image_visible && !force) return;
  image_card_set_loading_state(ctx->loading_widget, text);
}

inline void image_card_hide_loading(ImageCardCtx *ctx) {
  if (!ctx || !ctx->loading_widget) return;
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ctx->loading_widget, true);
  image_card_set_configured_label_visible(
    ctx->loading_widget, ctx->image_ready && ctx->show_label);
}

inline void image_card_hide(ImageCardCtx *ctx) {
  if (!ctx) return;
  if (ctx->widget) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ctx->widget, true);
}

inline void image_card_apply_media_overlay_tint(ImageCardCtx *ctx);

inline bool image_card_media_artwork_visible(const ImageCardCtx *ctx) {
  return ctx && ctx->widget && !espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(ctx->widget);
}

inline void image_card_sync_media_artwork_visibility(ImageCardCtx *ctx) {
  if (!ctx || !ctx->media_artwork || !ctx->widget) return;
  if (ctx->media_artwork_suppressed || !ctx->image_ready || !ctx->image) {
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ctx->widget, true);
    if (ctx->media_overlay) {
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ctx->media_overlay, true);
    }
  } else {
    image_card_set_widget_source(ctx->widget, ctx->image);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ctx->widget, false);
    lv_obj_move_background(ctx->widget);
    if (ctx->media_overlay) {
      image_card_apply_media_overlay_tint(ctx);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ctx->media_overlay, false);
      lv_obj_move_foreground(ctx->media_overlay);
    }
  }
  // Consumers also need to refresh their fallback when artwork is hidden.
  if (ctx->media_artwork_applied) ctx->media_artwork_applied();
  lv_obj_invalidate(ctx->widget);
  if (ctx->btn) lv_obj_invalidate(ctx->btn);
  notify_dashboard_content_changed();
}

inline void image_card_set_media_artwork_suppressed(ImageCardCtx *ctx,
                                                     bool suppressed) {
  if (!ctx || !ctx->media_artwork) return;
  if (ctx->media_artwork_suppressed == suppressed) return;
  ctx->media_artwork_suppressed = suppressed;
  image_card_sync_media_artwork_visibility(ctx);
}

inline void image_card_clear_media_artwork(ImageCardCtx *ctx) {
  if (!ctx || !ctx->media_artwork) return;
  image_card_release_download_slot(ctx);
  image_card_clear_widget_source(ctx->widget);
  if (ctx->image) ctx->image->release();
  ctx->image_ready = false;
  ctx->requested_once = false;
  ctx->source_url.clear();
  ctx->url.clear();
  ctx->pending_fallback_picture.clear();
  ctx->media_artwork_sources.clear();
  ctx->media_artwork_refresh.reset();
  ctx->media_artwork_trigger.reset();
  ctx->media_artwork_retry_mask = 0;
  ctx->media_artwork_timeout_retries = 0;
  ctx->media_artwork_refresh_forced = false;
  if (ctx->media_artwork_trigger_timer) {
    lv_timer_del(ctx->media_artwork_trigger_timer);
    ctx->media_artwork_trigger_timer = nullptr;
  }
  if (ctx->media_artwork_timer) {
    lv_timer_del(ctx->media_artwork_timer);
    ctx->media_artwork_timer = nullptr;
  }
  ctx->next_picture_retry_ms = 0;
  ctx->next_download_retry_ms = 0;
  ctx->last_download_completed_ms = 0;
  image_card_hide(ctx);
  if (ctx->media_overlay) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ctx->media_overlay, true);
  if (ctx->media_artwork_applied) ctx->media_artwork_applied();
}

inline void image_card_layout_modal_loading(ImageCardCtx *ctx) {
  ImageCardModalUi &ui = image_card_modal_ui();
  if (!ctx || ui.active != ctx || !ui.panel || !ui.loading_widget) return;
  lv_obj_update_layout(ui.panel);
  lv_coord_t width = lv_obj_get_width(ui.panel);
  lv_coord_t height = lv_obj_get_height(ui.panel);
  if (width <= 0 || height <= 0) return;
  lv_obj_set_pos(ui.loading_widget, 0, 0);
  lv_obj_set_size(ui.loading_widget, width, height);
  lv_obj_set_style_radius(
    ui.loading_widget, lv_obj_get_style_radius(ui.panel, LV_PART_MAIN), LV_PART_MAIN);
  lv_obj_set_style_clip_corner(ui.loading_widget, true, LV_PART_MAIN);
  if (lv_obj_get_child_cnt(ui.loading_widget) < 2) return;
  lv_obj_t *icon = lv_obj_get_child(ui.loading_widget, 0);
  lv_obj_t *label = lv_obj_get_child(ui.loading_widget, 1);
  lv_obj_set_width(label, width);
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_obj_align(icon, LV_ALIGN_CENTER, 0, -18);
  lv_obj_align_to(label, icon, LV_ALIGN_OUT_BOTTOM_MID, 0, 8);
}

inline void image_card_show_modal_loading(ImageCardCtx *ctx, const char *text) {
  ImageCardModalUi &ui = image_card_modal_ui();
  if (!ctx || ui.active != ctx || !ui.loading_widget) return;
  image_card_layout_modal_loading(ctx);
  if (lv_obj_get_child_cnt(ui.loading_widget) >= 2) {
    lv_obj_t *icon = lv_obj_get_child(ui.loading_widget, 0);
    lv_obj_t *label = lv_obj_get_child(ui.loading_widget, 1);
    lv_label_set_display_text(icon, IMAGE_CARD_LOADING_ICON);
    lv_label_set_display_text(label, espcontrol_i18n(text));
  }
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.loading_widget, false);
  lv_obj_move_foreground(ui.loading_widget);
  if (ui.back_btn) lv_obj_move_foreground(ui.back_btn);
  lv_obj_invalidate(ui.loading_widget);
}

inline void image_card_hide_modal_loading(ImageCardCtx *ctx) {
  ImageCardModalUi &ui = image_card_modal_ui();
  if (!ctx || ui.active != ctx || !ui.loading_widget) return;
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.loading_widget, true);
  if (ui.back_btn) lv_obj_move_foreground(ui.back_btn);
}

inline bool image_card_startup_retry_active(ImageCardCtx *ctx,
                                            uint32_t now = esphome::millis()) {
  return ctx && ctx->retry_deadline_ms != 0 &&
         (int32_t)(now - ctx->retry_deadline_ms) < 0;
}

// Keep stale frames marked unavailable until a successful transfer replaces them.
inline void image_card_show_camera_unavailable(ImageCardCtx *ctx) {
  if (!ctx || ctx->media_artwork) return;
  image_card_hide(ctx);
  image_card_set_loading_state(ctx, "Unavailable", true);
  ImageCardModalCache &cache = image_card_modal_cache();
  if (cache.entity_id == ctx->entity_id) cache.ready = false;
  if (image_card_modal_active_for(ctx)) {
    image_card_clear_widget_source(image_card_modal_ui().image_widget);
    image_card_show_modal_loading(ctx, "Unavailable");
  }
}

inline bool image_card_camera_retry_blocked(ImageCardCtx *ctx) {
  if (!ctx || ctx->media_artwork) return false;
  if (ctx->camera_entity_unavailable) return true;
  if (ctx->camera_download_errors != 0 &&
      (int32_t)(esphome::millis() - ctx->camera_retry_after_ms) < 0) {
    ctx->next_download_retry_ms = ctx->camera_retry_after_ms;
    return true;
  }
  return false;
}

inline void image_card_camera_download_failed(ImageCardCtx *ctx) {
  if (ctx->camera_download_errors < 5) ++ctx->camera_download_errors;
  const uint32_t delay = std::min<uint32_t>(
      30000, IMAGE_CARD_RETRY_INTERVAL_MS << (ctx->camera_download_errors - 1));
  ctx->camera_retry_after_ms = esphome::millis() + delay;
  ctx->next_download_retry_ms = ctx->camera_retry_after_ms;
  image_card_show_camera_unavailable(ctx);
}

inline size_t image_card_estimated_buffer_bytes(int width, int height) {
  if (width <= 0 || height <= 0) return 0;
  return static_cast<size_t>(width) * static_cast<size_t>(height) * 2u;
}

inline size_t image_card_estimated_pipeline_bytes(int width, int height) {
  size_t frame_bytes = image_card_estimated_buffer_bytes(width, height);
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  // Active image, replacement image, P4 JPEG output/scaling workspace and a
  // conservative compressed-transfer allowance can coexist during refresh.
  return frame_bytes * 3u + 256u * 1024u;
#else
  return frame_bytes * 2u +
         esphome::artwork_image::IMAGE_PIPELINE_S3_COMPRESSED_TRANSFER_ALLOWANCE_BYTES;
#endif
}

inline bool image_card_memory_available(ImageCardCtx *ctx, const char *stage,
                                        int width, int height) {
#ifdef ESP_PLATFORM
  size_t image_bytes = image_card_estimated_buffer_bytes(width, height);
  size_t pipeline_bytes = image_card_estimated_pipeline_bytes(width, height);
  size_t needed_psram = pipeline_bytes + IMAGE_CARD_MEMORY_HEADROOM_BYTES;
  size_t internal_free = heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  size_t internal_largest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  size_t external_free = heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  size_t external_largest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  auto failure = esphome::artwork_image::image_pipeline_memory_failure(
      image_card_constrained_memory_profile(), internal_free, internal_largest,
      external_free, external_largest, image_bytes, pipeline_bytes,
      IMAGE_CARD_MEMORY_HEADROOM_BYTES,
      IMAGE_CARD_CONSTRAINED_INTERNAL_FREE_BYTES,
      IMAGE_CARD_CONSTRAINED_INTERNAL_LARGEST_BYTES);
  if (failure != esphome::artwork_image::ImagePipelineMemoryFailure::NONE) {
    ESP_LOGW("image_card",
             "Skipping %s image refresh for %s: reason=%u psram_need=%u image=%u "
             "internal_free=%u internal_largest=%u psram_free=%u psram_largest=%u target=%dx%d",
             stage ? stage : "camera", ctx ? ctx->entity_id.c_str() : "(unknown)",
             static_cast<unsigned>(failure), static_cast<unsigned>(needed_psram),
             static_cast<unsigned>(image_bytes), static_cast<unsigned>(internal_free),
             static_cast<unsigned>(internal_largest), static_cast<unsigned>(external_free),
             static_cast<unsigned>(external_largest), width, height);
    return false;
  }
  image_card_log_diagnostics(ctx, stage ? stage : "memory-ok", width, height);
#else
  (void) ctx;
  (void) stage;
  (void) width;
  (void) height;
#endif
  return true;
}
inline void image_card_apply_media_overlay_tint(ImageCardCtx *ctx) {
  if (!ctx || !ctx->media_overlay || !ctx->media_overlay_artwork_tint || !ctx->image) return;
  const int width = ctx->image->get_width();
  const int height = ctx->image->get_height();
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
  auto *descriptor = ctx->image->get_lv_image_dsc();
#else
  auto *descriptor = ctx->image->get_lv_img_dsc();
#endif
  auto accent = espcontrol::cover_art::darken_accent_color(
      espcontrol::cover_art::extract_accent_color_rgb565(
          descriptor ? descriptor->data : nullptr, width, height,
          ctx->image->is_big_endian(), ctx->image->get_content_offset_x(),
          ctx->image->get_content_offset_y(), ctx->image->get_content_width(),
          ctx->image->get_content_height()));
  lv_obj_set_style_bg_color(
      ctx->media_overlay,
      accent.valid ? lv_color_make(accent.red, accent.green, accent.blue)
                   : lv_color_black(),
      LV_PART_MAIN);
  lv_obj_set_style_bg_opa(ctx->media_overlay, LV_OPA_60, LV_PART_MAIN);
}

// Scheduled refresh uses one completion clock for the visible tile and expanded image.
inline bool image_card_finish_scheduled_tile_request(ImageCardCtx *ctx, bool success) {
  const bool scheduled_request = ctx->scheduled_tile_request;
  ctx->scheduled_tile_request = false;
  if (scheduled_request && ctx->refresh_schedule.open && !image_card_modal_active_for(ctx)) {
    ctx->refresh_schedule.finished(esphome::millis(), success);
  }
  return scheduled_request;
}

inline void image_card_apply_downloaded(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active || !ctx->widget || !ctx->image) return;
  if (image_card_pipeline_suspended()) {
    image_card_release_download_slot(ctx);
    return;
  }
  if (ctx->camera_entity_unavailable) return;
  if (ctx->image->get_url() != ctx->url) {
    image_card_release_download_slot(ctx);
    return;
  }
  image_card_finish_scheduled_tile_request(ctx, true);
  ctx->image_ready = true;
  ctx->revision.tile_applied = ctx->revision.tile_requested;
  ctx->camera_download_errors = 0;
  ctx->camera_retry_after_ms = 0;
  image_card_release_download_slot(ctx);
  ctx->last_download_completed_ms = esphome::millis();
  ctx->startup_download_errors = 0;
  ctx->next_download_retry_ms = 0;
  if (ctx->diagnostics_enabled && ctx->last_tile_request_started_ms != 0) {
    ESP_LOGI("image_card_diag", "Tile image applied for %s after %lu ms",
             ctx->entity_id.c_str(),
             static_cast<unsigned long>(esphome::millis() - ctx->last_tile_request_started_ms));
  }
  image_card_log_diagnostics(ctx, "tile-download-applied");
  image_card_hide_loading(ctx);
  if (ctx->media_artwork) {
    image_card_sync_media_artwork_visibility(ctx);
  } else {
    image_card_set_widget_source(ctx->widget, ctx->image);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ctx->widget, false);
    lv_obj_move_background(ctx->widget);
    lv_obj_invalidate(ctx->widget);
    if (ctx->btn) lv_obj_invalidate(ctx->btn);
    notify_dashboard_content_changed();
  }
}

inline void image_card_handle_download_error(ImageCardCtx *ctx) {
  if (!ctx) return;
  const bool scheduled_request = image_card_finish_scheduled_tile_request(ctx, false);
  image_card_release_download_slot(ctx);
  ESP_LOGW("image_card", "Image download failed for %s", ctx->entity_id.c_str());
  image_card_log_diagnostics(ctx, "tile-download-error");
  if (scheduled_request) {
    ctx->next_download_retry_ms = 0;
    if (ctx->image_ready) image_card_hide_loading(ctx);
    else image_card_set_loading_state(ctx, "Unavailable", true);
    return; // The refresh schedule owns retries and its backoff window.
  }
  if (!ctx->media_artwork) {
    image_card_camera_download_failed(ctx);
    return;
  }
  uint32_t now = esphome::millis();
  if (!ctx->image_ready && image_card_startup_retry_active(ctx, now) &&
      ctx->startup_download_errors < IMAGE_CARD_STARTUP_DOWNLOAD_RETRIES) {
    ctx->startup_download_errors++;
    ctx->next_download_retry_ms = now + IMAGE_CARD_RETRY_INTERVAL_MS;
    image_card_hide(ctx);
    image_card_set_loading_state(ctx, "Loading", true);
    return;
  }
  if (ctx->image_ready) {
    image_card_hide_loading(ctx);
    if (!ctx->source_url.empty()) {
      ctx->next_download_retry_ms = now + IMAGE_CARD_RETRY_INTERVAL_MS;
    }
    return;
  }
  if (image_card_modal_active_for(ctx)) {
    return;
  } else {
    image_card_hide(ctx);
    image_card_set_loading_state(ctx, "Unavailable", true);
  }
}

inline bool image_card_has_separate_modal_image(ImageCardCtx *ctx) {
  return ctx && ctx->modal_image && ctx->modal_image != ctx->image;
}

inline void image_card_cancel_stale_modal_download(ImageCardCtx *ctx) {
  if (!image_card_has_separate_modal_image(ctx)) return;
  ImageCardCtx *contexts = image_card_contexts();
  for (int i = 0; i < IMAGE_CARD_MAX_CONTEXTS; i++) {
    ImageCardCtx *previous = &contexts[i];
    if (!esphome::artwork_image::image_pipeline_should_preempt_stale_modal(
          previous != ctx, previous->active, previous->modal_cleanup_timer != nullptr,
          previous->modal_image == ctx->modal_image)) {
      continue;
    }
    ctx->modal_image->cancel_update();
    image_card_log_diagnostics(ctx, "stale-modal-download-cancelled");
    return;
  }
}

inline bool image_card_modal_has_preview(ImageCardCtx *ctx);

inline void image_card_show_modal_download_failure(ImageCardCtx *ctx) {
  if (ctx && !ctx->media_artwork &&
      (ctx->camera_entity_unavailable || ctx->camera_download_errors != 0)) {
    image_card_show_camera_unavailable(ctx);
  } else if (image_card_modal_has_preview(ctx)) {
    image_card_hide_modal_loading(ctx);
  } else {
    image_card_show_modal_loading(ctx, "Unavailable");
  }
}

inline void image_card_apply_modal_downloaded(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active || !image_card_has_separate_modal_image(ctx)) return;
  if (!image_card_modal_active_for(ctx) || ctx->camera_entity_unavailable) return;
  if (ctx->modal_image->get_url() != ctx->modal_url) return;
  ctx->refresh_schedule.finished(esphome::millis(), true);
  ctx->revision.modal_applied = ctx->revision.modal_requested;
  ctx->revision_retry_ms = 0;
  ImageCardModalUi &ui = image_card_modal_ui();
  if (!image_card_apply_modal_geometry(ctx, ctx->modal_image)) return;
  ImageCardModalCache &cache = image_card_modal_cache();
  cache.image = ctx->modal_image;
  cache.entity_id = ctx->entity_id;
  cache.source_url = ctx->modal_source_url;
  cache.modal_fit = ctx->modal_fit;
  cache.fit_background_color = ctx->fit_background_color;
  cache.cached_at_ms = esphome::millis();
  cache.ready = true;
  // A successful expanded image must also recover the hidden tile after close.
  if (!ctx->media_artwork && (ctx->camera_download_errors != 0 ||
      (ctx->widget && espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(ctx->widget)))) {
    ctx->next_download_retry_ms = esphome::millis() + IMAGE_CARD_MODAL_REFRESH_DELAY_MS;
  }
  ctx->camera_download_errors = 0;
  ctx->camera_retry_after_ms = 0;
  image_card_cancel_modal_cache_expiry();
  if (ctx->diagnostics_enabled && ctx->last_modal_request_started_ms != 0) {
    ESP_LOGI("image_card_diag", "Modal image applied for %s after %lu ms",
             ctx->entity_id.c_str(),
             static_cast<unsigned long>(esphome::millis() - ctx->last_modal_request_started_ms));
  }
  image_card_log_diagnostics(ctx, "modal-download-applied");
  image_card_set_widget_source(ui.image_widget, ctx->modal_image);
  lv_obj_move_background(ui.image_widget);
  image_card_hide_modal_loading(ctx);
  if (ui.back_btn) lv_obj_move_foreground(ui.back_btn);
  if (ui.panel) lv_obj_invalidate(ui.panel);
  notify_dashboard_content_changed();
}

inline void image_card_handle_modal_download_error(ImageCardCtx *ctx) {
  if (image_card_pipeline_suspended()) return;
  if (!ctx || !ctx->active || !image_card_has_separate_modal_image(ctx)) return;
  ctx->refresh_schedule.finished(esphome::millis(), false);
  ctx->revision_retry_ms = ctx->refresh_schedule.next_due;
  ESP_LOGW("image_card", "Modal image download failed for %s", ctx->entity_id.c_str());
  image_card_log_diagnostics(ctx, "modal-download-error");
  if (!ctx->media_artwork) image_card_camera_download_failed(ctx);
  if (image_card_modal_active_for(ctx)) {
    ImageCardModalUi &ui = image_card_modal_ui();
    image_card_show_modal_download_failure(ctx);
    if (ui.back_btn) lv_obj_move_foreground(ui.back_btn);
  }
}

inline bool image_card_context_visible_on_active_screen(ImageCardCtx *ctx);

inline void image_card_reject_camera_token(ImageCardCtx *ctx, int status,
                                           const std::string &url);

inline void image_card_bind_callbacks(ImageCardCtx *ctx) {
  if (!ctx || !ctx->image) return;
  auto *bound_image = ctx->image;
  bool image_changed = ctx->callbacks_bound_image != bound_image;
  if (image_changed || !bound_image->has_on_finished_callbacks()) {
    bound_image->add_on_finished_callback([ctx, bound_image](bool) {
      if (ctx->image == bound_image && !image_card_pipeline_suspended())
        image_card_apply_downloaded(ctx);
    });
  }
  if (image_changed || !bound_image->has_on_error_callbacks()) {
    bound_image->add_on_error_callback([ctx, bound_image]() {
      if (ctx->image == bound_image && !image_card_pipeline_suspended()) {
        image_card_handle_download_error(ctx);
        image_card_reject_camera_token(ctx, bound_image->get_last_http_status(), bound_image->get_url());
      }
    });
  }
  ctx->callbacks_bound_image = bound_image;
  bound_image->set_animation_callbacks([ctx, bound_image]() {
    return ctx->image == bound_image && ctx->active && !image_card_pipeline_suspended() &&
           !image_card_modal_ui().active && ctx->widget &&
           !espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(ctx->widget) &&
           image_card_context_visible_on_active_screen(ctx);
  }, [ctx, bound_image]() {
    if (ctx->image == bound_image && ctx->widget) lv_obj_invalidate(ctx->widget);
  }, [ctx, bound_image]() {
    // Covering a card with a modal does not move it to another page. Also
    // admit newly loaded cards before their image widget is made visible.
    if (ctx->image != bound_image || !ctx->active || !ctx->btn ||
        espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(ctx->btn)) return false;
    auto *screen = ctx->btn;
    while (lv_obj_get_parent(screen)) screen = lv_obj_get_parent(screen);
    return screen == lv_scr_act();
  });
}

inline void image_card_bind_modal_callbacks(
    esphome::artwork_image::ArtworkImage *modal_image) {
  static esphome::artwork_image::ArtworkImage *bound_image = nullptr;
  if (!modal_image || bound_image == modal_image) return;
  bound_image = modal_image;
  modal_image->set_animation_callbacks([modal_image]() {
    auto *ctx = image_card_modal_ui().active;
    return ctx && ctx->modal_image == modal_image && !image_card_pipeline_suspended() &&
           control_modal_active().kind == ControlModalKind::IMAGE_CARD &&
           image_card_modal_ui().image_widget &&
           !espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(image_card_modal_ui().image_widget);
  }, []() {
    auto *widget = image_card_modal_ui().image_widget;
    if (widget) lv_obj_invalidate(widget);
  });
  modal_image->add_on_finished_callback([modal_image](bool) {
    ImageCardCtx *ctx = image_card_modal_ui().active;
    if (ctx && ctx->modal_image == modal_image && !image_card_pipeline_suspended())
      image_card_apply_modal_downloaded(ctx);
  });
  modal_image->add_on_error_callback([modal_image]() {
    ImageCardCtx *ctx = image_card_modal_ui().active;
    if (ctx && ctx->modal_image == modal_image && !image_card_pipeline_suspended()) {
      image_card_handle_modal_download_error(ctx);
      image_card_reject_camera_token(ctx, modal_image->get_last_http_status(), modal_image->get_url());
    }
  });
}

inline void image_card_hide_modal();

inline void reset_image_card_pool(const GridConfig &cfg) {
  if (control_modal_active().kind == ControlModalKind::IMAGE_CARD) {
    control_modal_close_active();
  }
  ImageCardCtx *contexts = image_card_contexts();
  int count = cfg.image_card_image_count;
  if (count > IMAGE_CARD_MAX_CONTEXTS) count = IMAGE_CARD_MAX_CONTEXTS;
  if (count < 0) count = 0;
  if (cfg.image_card_modal_image) {
    cfg.image_card_modal_image->cancel_update();
    if (image_card_retain_modal_cache(cfg.image_card_modal_image)) {
      image_card_schedule_modal_cache_expiry(cfg.image_card_modal_image);
    } else {
      image_card_release_modal_cache(cfg.image_card_modal_image);
    }
  }
  image_card_bind_modal_callbacks(cfg.image_card_modal_image);
  for (int i = 0; i < IMAGE_CARD_MAX_CONTEXTS; i++) {
    ha_release_callbacks_for_owner(&contexts[i]);
    esphome::artwork_image::ArtworkImage *next_image =
        (i < count && cfg.image_card_images) ? cfg.image_card_images[i] : nullptr;
    if (contexts[i].image) contexts[i].image->cancel_update();
    if (next_image && next_image == contexts[i].image && contexts[i].image_ready &&
        !contexts[i].entity_id.empty()) {
      contexts[i].cached_entity_id = contexts[i].entity_id;
    } else {
      contexts[i].cached_entity_id.clear();
      contexts[i].source_url.clear();
      contexts[i].url.clear();
      contexts[i].modal_url.clear();
      contexts[i].modal_source_url.clear();
      contexts[i].image_ready = false;
      if (contexts[i].image) contexts[i].image->release();
    }
    image_card_clear_widget_source(contexts[i].widget);
    contexts[i].active = false;
    contexts[i].widget = nullptr;
    contexts[i].btn = nullptr;
    contexts[i].loading_widget = nullptr;
    contexts[i].loading_label = nullptr;
    contexts[i].icon_font = nullptr;
    contexts[i].label_font = nullptr;
    contexts[i].entity_id.clear();
    contexts[i].base_url.clear();
    contexts[i].base_url_provider = nullptr;
    contexts[i].access_token.clear();
    contexts[i].rejected_camera_token.clear();
    contexts[i].begin_display_takeover = nullptr;
    contexts[i].end_display_takeover = nullptr;
    contexts[i].retry_deadline_ms = 0;
    contexts[i].next_picture_retry_ms = 0;
    contexts[i].next_download_retry_ms = 0;
    contexts[i].modal_open_started_ms = 0;
    contexts[i].last_tile_request_started_ms = 0;
    contexts[i].last_modal_request_started_ms = 0;
    contexts[i].width_compensation_percent = 100;
    contexts[i].media_artwork_width_compensation_percent = 100;
    contexts[i].show_label = false;
    if (contexts[i].modal_cleanup_timer) {
      lv_timer_del(contexts[i].modal_cleanup_timer);
      contexts[i].modal_cleanup_timer = nullptr;
    }
    image_card_release_download_slot(&contexts[i]);
    contexts[i].modal_fit = false;
    contexts[i].diagnostics_enabled = false;
    contexts[i].access_token_request_pending = false;
    contexts[i].access_token_request_started_ms = 0;
    contexts[i].camera_refresh_pending = false;
    contexts[i].refresh_schedule = {};
    contexts[i].scheduled_tile_request = false;
    contexts[i].activity_trigger = {};
    contexts[i].refresh_trigger_entity.clear();
    contexts[i].revision = {};
    contexts[i].explicit_picture_refresh = false;
    contexts[i].revision_retry_ms = 0;
    contexts[i].media_artwork = false;
    contexts[i].media_artwork_suppressed = false;
    contexts[i].media_artwork_refresh_forced = false;
    contexts[i].media_overlay = nullptr;
    contexts[i].media_overlay_artwork_tint = false;
    contexts[i].media_artwork_applied = nullptr;
    contexts[i].pending_fallback_picture.clear();
    contexts[i].media_artwork_sources.clear();
    contexts[i].media_artwork_refresh.reset();
    contexts[i].media_artwork_trigger.reset();
    contexts[i].media_artwork_retry_mask = 0;
    contexts[i].media_artwork_timeout_retries = 0;
    if (contexts[i].media_artwork_trigger_timer) {
      lv_timer_del(contexts[i].media_artwork_trigger_timer);
      contexts[i].media_artwork_trigger_timer = nullptr;
    }
    if (contexts[i].media_artwork_timer) {
      lv_timer_del(contexts[i].media_artwork_timer);
      contexts[i].media_artwork_timer = nullptr;
    }
    contexts[i].startup_download_errors = 0;
    contexts[i].camera_download_errors = 0;
    contexts[i].camera_retry_after_ms = 0;
    contexts[i].camera_entity_unavailable = false;
    contexts[i].image = next_image;
    contexts[i].modal_image = cfg.image_card_modal_image;
  }
}

inline ImageCardCtx *acquire_image_card_context(const GridConfig &cfg,
                                                const std::string &entity_id) {
  ImageCardCtx *contexts = image_card_contexts();
  int count = cfg.image_card_image_count;
  if (count > IMAGE_CARD_MAX_CONTEXTS) count = IMAGE_CARD_MAX_CONTEXTS;
  ImageCardCtx *selected = nullptr;
  for (int i = 0; i < count; i++) {
    if (!contexts[i].active && contexts[i].image && contexts[i].image_ready &&
        contexts[i].cached_entity_id == entity_id) {
      selected = &contexts[i];
      break;
    }
  }
  if (!selected) {
    for (int i = 0; i < count; i++) {
      if (!contexts[i].active && contexts[i].image) {
        selected = &contexts[i];
        break;
      }
    }
  }
  if (!selected) return nullptr;
  if (selected->cached_entity_id != entity_id) {
    selected->image->release();
    selected->source_url.clear();
    selected->url.clear();
    selected->modal_url.clear();
    selected->modal_source_url.clear();
    selected->requested_once = false;
    selected->image_ready = false;
    selected->last_download_completed_ms = 0;
  }
  selected->cached_entity_id = entity_id;
  selected->active = true;
  selected->modal_image = cfg.image_card_modal_image;
  image_card_bind_callbacks(selected);
  image_card_bind_modal_callbacks(selected->modal_image);
  return selected;
}

inline bool image_card_position_widget(lv_obj_t *btn, lv_obj_t *widget,
                                       lv_coord_t *target_width = nullptr,
                                       lv_coord_t *target_height = nullptr) {
  if (!btn || !widget) return false;
  lv_obj_update_layout(btn);
  lv_coord_t width = lv_obj_get_width(btn);
  lv_coord_t height = lv_obj_get_height(btn);
  if (width <= 0 || height <= 0) return false;
  lv_coord_t pad_left = lv_obj_get_style_pad_left(btn, LV_PART_MAIN);
  lv_coord_t pad_top = lv_obj_get_style_pad_top(btn, LV_PART_MAIN);
  lv_obj_set_pos(widget, -pad_left, -pad_top);
  lv_obj_set_size(widget, width, height);
  image_card_sync_tile_corners(btn, widget);
  if (target_width) *target_width = width;
  if (target_height) *target_height = height;
  return true;
}

inline lv_obj_t *image_card_label_shadow(lv_obj_t *label, lv_obj_t *btn);
inline void image_card_delete_label_shadow(lv_obj_t *label, lv_obj_t *btn);
inline void image_card_parent_offset_from_button(lv_obj_t *obj, lv_obj_t *btn,
                                                 lv_coord_t &x, lv_coord_t &y,
                                                 lv_coord_t &height);

inline void image_card_apply_widget_geometry(lv_obj_t *btn, lv_obj_t *widget,
                                             esphome::artwork_image::ArtworkImage *image,
                                             lv_coord_t target_width_override = 0) {
  if (!image) return;
  lv_coord_t width = 0;
  lv_coord_t height = 0;
  if (!image_card_position_widget(btn, widget, &width, &height)) return;
  lv_coord_t target_width = target_width_override > 0 ? target_width_override : width;
  image_card_apply_tile_image_align(widget);
  lv_obj_t *loading = image_card_loading_widget(widget);
  image_card_position_widget(btn, loading);
  image_card_refresh_loading_layout(loading);
  image->set_target_size(target_width, height);
  image->set_resize_mode(esphome::artwork_image::ImageResizeMode::COVER);
}

inline lv_coord_t image_card_media_artwork_target_width(ImageCardCtx *ctx, lv_coord_t width) {
  if (!ctx || !ctx->media_artwork || width <= 0) return width;
  int percent = normalize_width_compensation_percent(ctx->media_artwork_width_compensation_percent);
  return std::max<lv_coord_t>(1, static_cast<lv_coord_t>(
    (static_cast<int64_t>(width) * percent + 50) / 100));
}

inline bool image_card_position_context_widget(ImageCardCtx *ctx,
                                               lv_coord_t *target_width = nullptr,
                                               lv_coord_t *target_height = nullptr) {
  if (!ctx) return false;
  lv_coord_t width = 0;
  lv_coord_t height = 0;
  if (!image_card_position_widget(ctx->btn, ctx->widget, &width, &height)) return false;
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
  lv_coord_t artwork_width = image_card_media_artwork_target_width(ctx, width);
  uint32_t overscan = esphome::artwork_image::cover_alignment_edge_overscan(
    artwork_width, height, width, height, LV_SCALE_NONE);
  if (overscan > 0) lv_obj_set_width(ctx->widget, width + static_cast<lv_coord_t>(overscan));
#endif
  if (target_width) *target_width = width;
  if (target_height) *target_height = height;
  return true;
}

inline void image_card_apply_context_widget_geometry(ImageCardCtx *ctx) {
  if (!ctx || !ctx->image) return;
  lv_coord_t width = 0;
  lv_coord_t height = 0;
  if (!image_card_position_context_widget(ctx, &width, &height)) return;
  const auto resize_mode = image_card_tile_resize_mode(ctx);
  image_card_apply_tile_image_align(ctx->widget, resize_mode == esphome::artwork_image::ImageResizeMode::FIT);
  lv_obj_t *loading = image_card_loading_widget(ctx->widget);
  image_card_position_widget(ctx->btn, loading);
  image_card_refresh_loading_layout(loading);
  ctx->image->set_target_size(image_card_media_artwork_target_width(ctx, width), height);
  ctx->image->set_fit_background_color(ctx->fit_background_color);
  ctx->image->set_resize_mode(resize_mode);
}

inline void image_card_reset_resized_tile(ImageCardCtx *ctx) {
  if (!ctx || !ctx->image) return;
  image_card_clear_widget_source(ctx->widget);
  ctx->image->release();
  ctx->url.clear();
  ctx->requested_once = false;
  ctx->image_ready = false;
  image_card_set_loading_state(ctx, "Loading", true);
}

inline bool image_card_reset_cached_tile_if_changed(
    ImageCardCtx *ctx, int previous_width, int previous_height,
    esphome::artwork_image::ImageResizeMode previous_mode,
    uint32_t previous_fit_background_color) {
  if (!ctx || !ctx->image || !ctx->image_ready) return false;
  if (!esphome::artwork_image::image_pipeline_cached_target_changed(
        true, previous_width, previous_height,
        ctx->image->get_fixed_width(), ctx->image->get_fixed_height()) &&
      previous_mode == ctx->image->get_resize_mode() &&
      (ctx->image->get_resize_mode() != esphome::artwork_image::ImageResizeMode::FIT ||
       previous_fit_background_color == ctx->fit_background_color)) return false;
  // Rebuild the fitted buffer so its letterboxed pixels use the current card
  // surface color instead of preserving the previous decode's background.
  image_card_reset_resized_tile(ctx);
  ctx->last_download_completed_ms = 0;
  return true;
}

inline void image_card_refresh_tile_geometry(ImageCardCtx *ctx) {
  if (!ctx || !ctx->image) return;
  int previous_width = ctx->image->get_fixed_width();
  int previous_height = ctx->image->get_fixed_height();
  const auto previous_mode = ctx->image->get_resize_mode();
  const uint32_t previous_fit_background_color = ctx->image->get_fit_background_color();
  image_card_apply_context_widget_geometry(ctx);
  const int current_width = ctx->image->get_fixed_width();
  const int current_height = ctx->image->get_fixed_height();
  if (current_width <= 0 || current_height <= 0 ||
      (current_width == previous_width && current_height == previous_height &&
       previous_mode == ctx->image->get_resize_mode() &&
       (ctx->image->get_resize_mode() != esphome::artwork_image::ImageResizeMode::FIT ||
        previous_fit_background_color == ctx->fit_background_color)) ||
      ctx->source_url.empty()) {
    return;
  }
  if (image_card_modal_active_for(ctx)) {
    image_card_schedule_source_refresh(ctx, IMAGE_CARD_MODAL_REFRESH_DELAY_MS, "resized tile");
  } else {
    image_card_reset_resized_tile(ctx);
    image_card_schedule_source_refresh(ctx, 1, "resized tile");
  }
}

inline bool image_card_apply_modal_geometry(ImageCardCtx *ctx,
                                            esphome::artwork_image::ArtworkImage *image,
                                            lv_coord_t *target_width,
                                            lv_coord_t *target_height) {
  ImageCardModalUi &ui = image_card_modal_ui();
  if (!ctx || ui.active != ctx || !ui.panel || !ui.image_widget || !image) return false;
  lv_obj_update_layout(ui.panel);
  lv_coord_t width = lv_obj_get_width(ui.panel);
  lv_coord_t height = lv_obj_get_height(ui.panel);
  if (width <= 0 || height <= 0) return false;
  lv_obj_set_style_clip_corner(ui.panel, true, LV_PART_MAIN);
  lv_obj_set_pos(ui.image_widget, 0, 0);
  lv_obj_set_size(ui.image_widget, width, height);
  lv_obj_set_style_radius(
    ui.image_widget, lv_obj_get_style_radius(ui.panel, LV_PART_MAIN), LV_PART_MAIN);
  lv_obj_set_style_clip_corner(ui.image_widget, true, LV_PART_MAIN);
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
  lv_image_set_inner_align(
    ui.image_widget, ctx->modal_fit ? LV_IMAGE_ALIGN_CONTAIN : LV_IMAGE_ALIGN_COVER);
#else
  int source_width = image->get_fixed_width();
  int source_height = image->get_fixed_height();
  uint32_t zoom = image_card_scale_for_size(width, height, source_width, source_height, ctx->modal_fit);
  lv_coord_t scaled_width = static_cast<lv_coord_t>(static_cast<int64_t>(source_width) * zoom / 256);
  lv_coord_t scaled_height = static_cast<lv_coord_t>(static_cast<int64_t>(source_height) * zoom / 256);
  lv_img_set_pivot(ui.image_widget, 0, 0);
  lv_img_set_zoom(ui.image_widget, zoom);
  lv_obj_set_pos(ui.image_widget, (width - scaled_width) / 2, (height - scaled_height) / 2);
  lv_obj_set_size(ui.image_widget, source_width, source_height);
#endif
  image_card_layout_modal_loading(ctx);
  if (target_width) *target_width = width;
  if (target_height) *target_height = height;
  return true;
}

inline bool image_card_modal_has_tile_fallback(ImageCardCtx *ctx) {
  return ctx && ctx->image && ctx->image_ready &&
         !ctx->camera_entity_unavailable && ctx->camera_download_errors == 0;
}

inline bool image_card_modal_cache_matches(ImageCardCtx *ctx) {
  if (!ctx) return false;
  ImageCardModalCache &cache = image_card_modal_cache();
  return esphome::artwork_image::image_pipeline_modal_cache_matches(
      cache.ready && cache.modal_fit == ctx->modal_fit, cache.image == ctx->modal_image,
      cache.entity_id == ctx->entity_id, cache.source_url == ctx->source_url &&
        cache.fit_background_color == ctx->fit_background_color,
      image_card_constrained_memory_profile(), image_card_modal_cache_expired());
}

inline bool image_card_modal_needs_open_refresh(ImageCardCtx *ctx) {
  return !image_card_constrained_memory_profile() || !image_card_modal_cache_matches(ctx);
}

inline bool image_card_modal_has_preview(ImageCardCtx *ctx) {
  return image_card_modal_cache_matches(ctx) || image_card_modal_has_tile_fallback(ctx);
}

inline void image_card_show_modal_image(ImageCardCtx *ctx,
                                        esphome::artwork_image::ArtworkImage *image) {
  ImageCardModalUi &ui = image_card_modal_ui();
  if (!ctx || !image_card_modal_active_for(ctx) || !image) return;
  if (!image_card_apply_modal_geometry(ctx, image)) return;
  image_card_set_widget_source(ui.image_widget, image);
  lv_obj_move_background(ui.image_widget);
  if (ui.loading_widget && !espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(ui.loading_widget)) {
    lv_obj_move_foreground(ui.loading_widget);
  }
  if (ui.back_btn) lv_obj_move_foreground(ui.back_btn);
  if (ui.panel) lv_obj_invalidate(ui.panel);
}

inline bool image_card_modal_refresh_supported() {
  return true;
}

inline void image_card_limit_target_size(lv_coord_t source_width, lv_coord_t source_height,
                                         int *target_width, int *target_height) {
  int width = source_width > 0 ? static_cast<int>(source_width) : 1;
  int height = source_height > 0 ? static_cast<int>(source_height) : 1;
  int long_side = width > height ? width : height;
  int max_target_side = esphome::artwork_image::image_pipeline_modal_max_target_side(
      image_card_constrained_memory_profile());
  if (long_side > max_target_side) {
    width = std::max(1, width * max_target_side / long_side);
    height = std::max(1, height * max_target_side / long_side);
  }
  if (target_width) *target_width = width;
  if (target_height) *target_height = height;
}

inline void image_card_tile_request_size(lv_coord_t target_width, lv_coord_t target_height,
                                         int *request_width, int *request_height) {
  image_card_limit_target_size(target_width, target_height, request_width, request_height);
}

inline void image_card_apply_active_geometry(ImageCardCtx *ctx) {
  if (!ctx || !ctx->image) return;
  if (image_card_modal_active_for(ctx) && image_card_apply_modal_geometry(ctx, ctx->image)) return;
  image_card_apply_context_widget_geometry(ctx);
}

inline void setup_image_card(BtnSlot &s, const CardPalette &palette) {
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(s.btn, false);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(s.btn, false);
  clear_push_button_transition(s.btn);
  if (s.icon_lbl) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(s.icon_lbl, true);
  if (s.sensor_container) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(s.sensor_container, true);
  if (s.text_lbl) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(s.text_lbl, true);
  if (s.subpage_lbl) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(s.subpage_lbl, true);
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
  lv_obj_t *img = lv_image_create(s.btn);
#else
  lv_obj_t *img = lv_img_create(s.btn);
#endif
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(img, true);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(img, false);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(img, false);
  lv_obj_set_style_pad_all(img, 0, LV_PART_MAIN);
  lv_obj_set_style_border_width(img, 0, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(img, LV_OPA_TRANSP, LV_PART_MAIN);
  image_card_apply_tile_image_align(img);

  lv_obj_t *loading = lv_obj_create(s.btn);
  lv_obj_set_size(loading, lv_pct(100), lv_pct(100));
  const uint32_t loading_background = palette.custom_background
    ? palette.off_val : theme_display_color(current_theme().surface_secondary);
  const uint32_t loading_text = palette.custom_background
    ? display_text_color_for_bg(loading_background) : current_theme().text_primary;
  theme_set_content_background(loading, palette.custom_background);
  lv_obj_set_style_bg_color(loading, lv_color_hex(loading_background), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(loading, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(loading, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(loading, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(loading, 0, LV_PART_MAIN);
  lv_obj_set_layout(loading, 0);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(loading, false);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(loading, false);

  lv_obj_t *loading_icon = lv_label_create(loading);
  const lv_font_t *loading_icon_font = image_card_icon_font_for_slot(s);
  const lv_font_t *loading_label_font = image_card_label_font_for_slot(s);
  image_card_apply_loading_fonts(loading, loading_icon_font, loading_label_font);
  if (palette.custom_background) theme_set_content_foreground(loading_icon);
  lv_obj_set_style_text_color(loading_icon, lv_color_hex(loading_text), LV_PART_MAIN);
  lv_obj_set_style_text_opa(loading_icon, LV_OPA_COVER, LV_PART_MAIN);
  lv_label_set_display_text(loading_icon, IMAGE_CARD_LOADING_ICON);
  apply_icon_width_compensation(loading_icon);

  lv_obj_t *loading_label = lv_label_create(loading);
  image_card_apply_loading_fonts(loading, loading_icon_font, loading_label_font);
  if (palette.custom_background) theme_set_content_foreground(loading_label);
  lv_obj_set_style_text_color(loading_label, lv_color_hex(loading_text), LV_PART_MAIN);
  lv_obj_set_style_text_opa(loading_label, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_text_align(loading_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
  lv_label_set_display_text(loading_label, espcontrol_i18n("Loading"));

  lv_obj_set_user_data(img, loading);
  lv_obj_set_user_data(loading, s.text_lbl);
  lv_obj_set_user_data(s.sensor_container, img);
  image_card_sync_tile_corners(s.btn, img);
}

inline lv_obj_t *image_card_label_shadow(lv_obj_t *label, lv_obj_t *btn) {
  if (!label || !btn) return nullptr;
  int32_t count = static_cast<int32_t>(lv_obj_get_child_cnt(btn));
  for (int32_t i = 0; i < count; i++) {
    lv_obj_t *child = lv_obj_get_child(btn, i);
    if (child && child != label && lv_obj_check_type(child, &lv_label_class) &&
        lv_obj_get_user_data(child) == label) {
      return child;
    }
  }
  return nullptr;
}

inline void image_card_delete_label_shadow(lv_obj_t *label, lv_obj_t *btn) {
  lv_obj_t *shadow = image_card_label_shadow(label, btn);
  if (shadow) lv_obj_del(shadow);
}

inline void image_card_parent_offset_from_button(lv_obj_t *obj, lv_obj_t *btn,
                                                 lv_coord_t &x, lv_coord_t &y,
                                                 lv_coord_t &height) {
  x = 0;
  y = 0;
  height = btn ? lv_obj_get_height(btn) : 0;
  if (!obj || !btn) return;
  lv_obj_t *parent = lv_obj_get_parent(obj);
  while (parent && parent != btn) {
    x += lv_obj_get_x(parent);
    y += lv_obj_get_y(parent);
    height = lv_obj_get_height(parent);
    parent = lv_obj_get_parent(parent);
  }
}

inline void image_card_align_label(lv_obj_t *label, lv_obj_t *btn,
                                   lv_coord_t x_offset,
                                   lv_coord_t y_offset) {
  if (!label || !btn) return;
  // Mirror the standard card label layout (configure_button_label_wrap plus a
  // bottom-left align). The previous version forced the label to the button's
  // full width and copied the button's 16px padding onto the label, which -
  // combined with the label's fixed height - squeezed the text area below the
  // font's line height so LV_LABEL_LONG_WRAP clipped the bottom of the glyphs.
  // Using a percentage width and the label's natural content height keeps image
  // tile labels at the same height as every other card, with no clipping.
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(label, lv_pct(100));
  lv_obj_set_height(label, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(label, 0, LV_PART_MAIN);
  lv_obj_align(label, LV_ALIGN_BOTTOM_LEFT, x_offset, y_offset);
  lv_obj_move_foreground(label);
}

inline void image_card_align_label_stack(lv_obj_t *label, lv_obj_t *btn,
                                         lv_obj_t *icon = nullptr) {
  if (!label || !btn) return;
  (void) icon;
  image_card_align_label(label, btn);
  lv_obj_t *shadow = image_card_label_shadow(label, btn);
  if (shadow) {
    // The shadow gets the same layout as the label, then a one-pixel style
    // translate. Translate is re-applied every time LVGL resolves the layout,
    // so the shadow stays locked one pixel below and right of the text instead
    // of drifting the way two independent bottom-left aligns did.
    image_card_align_label(shadow, btn, 0, 0);
    lv_obj_set_style_translate_x(shadow, 1, LV_PART_MAIN);
    lv_obj_set_style_translate_y(shadow, 1, LV_PART_MAIN);
    lv_obj_move_foreground(shadow);
  }
  lv_obj_move_foreground(label);
}

inline void image_card_set_configured_label_visible(lv_obj_t *loading_widget,
                                                     bool visible) {
  if (!loading_widget) return;
  lv_obj_t *label = static_cast<lv_obj_t *>(lv_obj_get_user_data(loading_widget));
  lv_obj_t *btn = lv_obj_get_parent(loading_widget);
  if (!label || !btn) return;
  lv_obj_t *shadow = image_card_label_shadow(label, btn);
  if (visible) {
    if (shadow) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(shadow, false);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(label, false);
    image_card_align_label_stack(label, btn,
      static_cast<lv_obj_t *>(lv_obj_get_user_data(label)));
  } else {
    if (shadow) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(shadow, true);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(label, true);
  }
}

inline void image_card_move_label_foreground(lv_obj_t *loading_widget) {
  if (!loading_widget) return;
  lv_obj_t *label = static_cast<lv_obj_t *>(lv_obj_get_user_data(loading_widget));
  lv_obj_t *btn = lv_obj_get_parent(loading_widget);
  if (!label || !btn || espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(label)) return;
  lv_obj_t *shadow = image_card_label_shadow(label, btn);
  if (shadow) lv_obj_move_foreground(shadow);
  lv_obj_move_foreground(label);
  lv_obj_t *icon = static_cast<lv_obj_t *>(lv_obj_get_user_data(label));
  image_card_align_label_stack(label, btn, icon);
}

inline void image_card_align_icon(lv_obj_t *icon, lv_obj_t *btn) {
  if (!icon || !btn) return;
  lv_coord_t parent_x = 0;
  lv_coord_t parent_y = 0;
  lv_coord_t parent_height = 0;
  image_card_parent_offset_from_button(icon, btn, parent_x, parent_y, parent_height);
  lv_obj_align(icon, LV_ALIGN_TOP_LEFT, -parent_x, -parent_y);
  lv_obj_move_foreground(icon);
}

inline bool image_card_entity_supported(const std::string &entity_id) {
  return entity_id.rfind("camera.", 0) == 0 || entity_id.rfind("image.", 0) == 0;
}

inline void image_card_set_label_text(lv_obj_t *label, lv_obj_t *btn,
                                      const char *text,
                                      lv_obj_t *icon = nullptr) {
  if (!label) return;
  const char *safe_text = text ? text : "";
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
  lv_label_set_display_text(label, safe_text);
  lv_obj_t *shadow = image_card_label_shadow(label, btn);
  if (shadow) {
    lv_label_set_long_mode(shadow, LV_LABEL_LONG_WRAP);
    lv_label_set_display_text(shadow, safe_text);
  }
  image_card_align_label_stack(label, btn, icon);
}

inline void subscribe_image_card_label(lv_obj_t *label, lv_obj_t *btn,
                                       lv_obj_t *icon,
                                       const std::string &entity_id) {
  const uint32_t generation = ha_subscription_generation();
  ha_subscribe_attribute(
    entity_id, std::string("friendly_name"),
    std::function<void(esphome::StringRef)>([label, btn, icon, generation](esphome::StringRef name) {
      if (generation != ha_subscription_generation()) return;
      image_card_set_label_text(
        label, btn, string_ref_limited(name, HA_FRIENDLY_NAME_MAX_LEN).c_str(), icon);
    })
  );
}

inline void image_card_configure_label(BtnSlot &s, const ParsedCfg &p) {
  if (!s.text_lbl) return;
  if (!image_card_label_enabled(p)) {
    image_card_delete_label_shadow(s.text_lbl, s.btn);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(s.text_lbl, true);
    return;
  }
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(s.text_lbl, false);
  lv_obj_set_style_bg_opa(s.text_lbl, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_radius(s.text_lbl, 0, LV_PART_MAIN);
  lv_label_set_long_mode(s.text_lbl, LV_LABEL_LONG_WRAP);

  lv_obj_t *shadow = image_card_label_shadow(s.text_lbl, s.btn);
  if (!shadow) {
    shadow = lv_label_create(s.btn);
    lv_obj_set_user_data(shadow, s.text_lbl);
  }
  lv_obj_add_flag(shadow, CARD_TEXT_COLOR_PROTECTED_FLAG);
  const lv_font_t *font = lv_obj_get_style_text_font(s.text_lbl, LV_PART_MAIN);
  if (font) lv_obj_set_style_text_font(shadow, font, LV_PART_MAIN);
  lv_obj_set_style_text_color(shadow, lv_color_hex(0x000000), LV_PART_MAIN);
  lv_obj_set_style_text_opa(shadow, LV_OPA_80, LV_PART_MAIN);
  lv_obj_set_style_text_align(shadow, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(shadow, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_radius(shadow, 0, LV_PART_MAIN);
  lv_label_set_long_mode(shadow, LV_LABEL_LONG_WRAP);
  image_card_set_label_text(
    s.text_lbl, s.btn, (p.label.empty() ? p.entity : p.label).c_str(), s.icon_lbl);
  if (p.label.empty() && !p.entity.empty()) {
    subscribe_image_card_label(s.text_lbl, s.btn, s.icon_lbl, p.entity);
  }
}

inline void image_card_configure_icon(BtnSlot &s, const ParsedCfg &p) {
  if (!s.icon_lbl) return;
  if (!image_card_icon_enabled(p)) {
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(s.icon_lbl, true);
    return;
  }
  const char *glyph = find_icon(
    p.icon.empty() || p.icon == "Auto" ? "Camera" : p.icon.c_str());
  lv_label_set_display_text(s.icon_lbl, glyph);
  lv_obj_t *widget = s.sensor_container
    ? static_cast<lv_obj_t *>(lv_obj_get_user_data(s.sensor_container))
    : nullptr;
  lv_obj_t *loading_icon = image_card_loading_icon(image_card_loading_widget(widget));
  if (loading_icon) lv_label_set_display_text(loading_icon, glyph);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(s.icon_lbl, false);
  image_card_align_icon(s.icon_lbl, s.btn);
}

inline std::string image_card_join_url(const std::string &base, const std::string &path) {
  if (path.empty() || path == "unknown" || path == "unavailable" || path == "None") return "";
  if (path.rfind("http://", 0) == 0 || path.rfind("https://", 0) == 0) return path;
  if (base.empty() || path[0] != '/') return "";
  return base + path;
}

inline std::string image_card_base_url(ImageCardCtx *ctx) {
  if (!ctx) return "";
  return ctx->base_url_provider ? ctx->base_url_provider() : ctx->base_url;
}

inline std::string image_card_entity_proxy_path(const std::string &entity_id) {
  if (entity_id.rfind("camera.", 0) == 0) return "/api/camera_proxy/" + entity_id;
  if (entity_id.rfind("image.", 0) == 0) return "/api/image_proxy/" + entity_id;
  return "";
}

inline bool image_card_prefer_local_picture(ImageCardCtx *ctx) {
  return ctx && ctx->media_artwork;
}

inline std::string image_card_entity_proxy_url(ImageCardCtx *ctx) {
  if (!ctx) return "";
  return image_card_join_url(image_card_base_url(ctx), image_card_entity_proxy_path(ctx->entity_id));
}

inline std::string image_card_proxy_path_with_token(const std::string &proxy_path,
                                                    const std::string &token) {
  if (proxy_path.empty() || token.empty()) return proxy_path;
  std::string path = proxy_path;
  path += (path.find('?') == std::string::npos) ? "?token=" : "&token=";
  path += token;
  return path;
}

inline bool image_card_valid_access_token(const std::string &token) {
  return !token.empty() && token != "unknown" && token != "unavailable";
}

inline bool image_card_query_has_param(const std::string &url, const std::string &param,
                                       std::string_view *value = nullptr) {
  size_t query = url.find('?');
  if (query == std::string::npos) return false;
  size_t fragment = url.find('#', query + 1);
  if (fragment == std::string::npos) fragment = url.size();
  size_t pos = query + 1;
  while (pos < fragment) {
    size_t next = url.find('&', pos);
    if (next == std::string::npos || next > fragment) next = fragment;
    size_t eq = url.find('=', pos);
    if (eq != std::string::npos && eq < next &&
        eq - pos == param.size() &&
        url.compare(pos, param.size(), param) == 0) {
      if (value) *value = std::string_view(url).substr(eq + 1, next - eq - 1);
      return true;
    }
    pos = next + 1;
  }
  return false;
}

inline std::string_view image_card_camera_proxy_token(const ImageCardCtx *ctx,
                                                      const std::string &url) {
  if (ctx->media_artwork || ctx->entity_id.rfind("camera.", 0) != 0) return {};
  const size_t scheme = url.find("://");
  if (scheme == std::string::npos) return {};
  const size_t path = url.find('/', scheme + 3);
  const size_t query = url.find('?', path);
  if (query == std::string::npos ||
      url.compare(path, query - path, image_card_entity_proxy_path(ctx->entity_id)) != 0) return {};
  std::string_view token;
  image_card_query_has_param(url, "token", &token);
  return token;
}

inline bool image_card_uses_rejected_camera_token(const ImageCardCtx *ctx, const std::string &url) {
  return !ctx->rejected_camera_token.empty() &&
         image_card_camera_proxy_token(ctx, url) == ctx->rejected_camera_token;
}

inline void image_card_reject_camera_token(ImageCardCtx *ctx, int status,
                                           const std::string &url) {
  if (status != 401 || !ctx->active) return;
  const auto token = image_card_camera_proxy_token(ctx, url);
  if (token.empty()) return;

  // Tile and expanded requests use different sizes but share the same token.
  // Remove the rejected source from both retry paths and ignore retained copies.
  ctx->rejected_camera_token.assign(token);
  if (image_card_uses_rejected_camera_token(ctx, ctx->source_url)) {
    ctx->source_url.clear();
    ctx->next_download_retry_ms = 0;
  }
  ha_schedule_metadata_refresh(ctx->entity_id, {"entity_picture"}, HA_SUBSCRIPTION_SCOPE_DEFAULT);
}

inline std::string image_card_append_query_param(const std::string &url,
                                                const std::string &param,
                                                int value) {
  if (image_card_query_has_param(url, param)) return url;
  std::string next = url;
  std::string fragment;
  size_t fragment_pos = next.find('#');
  if (fragment_pos != std::string::npos) {
    fragment = next.substr(fragment_pos);
    next.erase(fragment_pos);
  }
  next += (next.find('?') == std::string::npos) ? "?" : "&";
  next += param;
  next += "=";
  next += std::to_string(value);
  next += fragment;
  return next;
}

inline bool image_card_home_assistant_proxy_url(const std::string &url) {
  return url.find("/api/camera_proxy/") != std::string::npos ||
         url.find("/api/image_proxy/") != std::string::npos ||
         url.find("/api/media_player_proxy/") != std::string::npos;
}

inline bool image_card_protected_home_assistant_proxy_url(const std::string &url) {
  return url.find("/api/camera_proxy/") != std::string::npos ||
         url.find("/api/image_proxy/") != std::string::npos;
}

inline bool image_card_home_assistant_proxy_authed(const std::string &url) {
  return !image_card_protected_home_assistant_proxy_url(url) || image_card_query_has_param(url, "token");
}

inline std::string image_card_sized_url(const std::string &url,
                                        lv_coord_t width,
                                        lv_coord_t height) {
  if (!image_card_protected_home_assistant_proxy_url(url) || width <= 0 || height <= 0) {
    return url;
  }
  std::string next = image_card_append_query_param(url, "width", static_cast<int>(width));
  return image_card_append_query_param(next, "height", static_cast<int>(height));
}

inline void image_card_handle_picture(ImageCardCtx *ctx, esphome::StringRef picture);
inline void image_card_handle_media_artwork_picture(ImageCardCtx *ctx,
                                                    esphome::StringRef picture,
                                                    bool local,
                                                    uint32_t request_generation);
inline void image_card_request_picture(ImageCardCtx *ctx);
inline void image_card_request_media_artwork(ImageCardCtx *ctx,
                                             bool force_refresh = false);
inline void image_card_schedule_media_artwork_refresh(ImageCardCtx *ctx,
                                                      bool force_refresh = false);
inline bool image_card_context_current(ImageCardCtx *ctx,
                                       const std::string &entity_id,
                                       uint32_t generation);

inline void image_card_request_current_picture(ImageCardCtx *ctx) {
  if (!ctx) return;
  if (ctx->media_artwork) {
    // Failed reads keep their existing immediate retry path. Ordinary triggers
    // are coalesced separately before starting a new paired read.
    if (ctx->media_artwork_retry_mask != 0) {
      // A missing companion attribute is not a new track. Retain any force
      // already in flight, but do not create another forced image download.
      image_card_request_media_artwork(ctx, false);
    } else {
      image_card_schedule_media_artwork_refresh(ctx);
    }
  } else {
    image_card_request_picture(ctx);
  }
}

// Explicit refreshes (for example after Home Assistant reconnects) must read
// both artwork attributes. Timed retries keep the mask so they only resubmit
// the source that previously failed to queue.
inline void image_card_refresh_current_picture(ImageCardCtx *ctx) {
  if (!ctx) return;
  if (!ctx->media_artwork) ctx->explicit_picture_refresh = true;
  const bool force_refresh = !ctx->image_ready || ctx->media_artwork_refresh.forced;
  if (ctx->media_artwork) {
    ctx->media_artwork_retry_mask = 0;
    ctx->media_artwork_timeout_retries = 0;
    ctx->pending_fallback_picture.clear();
    // Explicit recovery refreshes (notably after reconnect) supersede an
    // incomplete batch whose callbacks may have been lost with the old API
    // connection. The next begin() advances the generation, so any late
    // callback from that connection remains stale.
    ctx->media_artwork_refresh.reset();
    if (ctx->media_artwork_timer) {
      lv_timer_del(ctx->media_artwork_timer);
      ctx->media_artwork_timer = nullptr;
    }
  }
  if (ctx->media_artwork) {
    // Reconnect recovery rechecks the URLs; unchanged, healthy artwork stays
    // cached. A pending metadata trigger still retains its forced refresh.
    image_card_schedule_media_artwork_refresh(ctx, force_refresh);
  } else {
    image_card_request_current_picture(ctx);
  }
}

inline void image_card_schedule_picture_retry(ImageCardCtx *ctx, uint32_t delay_ms) {
  if (!ctx || !ctx->active || image_card_pipeline_suspended()) return;
  ctx->next_picture_retry_ms = esphome::millis() + delay_ms;
}

inline bool image_card_access_token_request_expired(const ImageCardCtx *ctx,
                                                     uint32_t now = esphome::millis()) {
  return ctx && ctx->access_token_request_pending &&
      now - ctx->access_token_request_started_ms >=
          IMAGE_CARD_ATTRIBUTE_REQUEST_TIMEOUT_MS;
}

// Keep a short startup grace period, then stop leaving an empty card in a
// permanent loading state while Home Assistant state/attributes are missing.
// A previously loaded image stays visible during transient API outages.
inline void image_card_wait_for_picture(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active) return;
  if (ctx->camera_entity_unavailable) {
    image_card_show_camera_unavailable(ctx);
    return;
  }
  image_card_schedule_picture_retry(ctx, IMAGE_CARD_RETRY_INTERVAL_MS);
  if (ctx->image_ready) {
    image_card_hide_loading(ctx);
    return;
  }
  if (image_card_startup_retry_active(ctx)) {
    image_card_set_loading_state(ctx, "Loading", true);
  } else {
    image_card_hide(ctx);
    image_card_set_loading_state(ctx, "Unavailable", true);
  }
}

inline void image_card_request_picture(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active || ctx->entity_id.empty() ||
      image_card_pipeline_suspended()) return;
  if (ctx->camera_entity_unavailable) {
    image_card_show_camera_unavailable(ctx);
    return;
  }
  image_card_log_diagnostics(ctx, "picture-request");
  if (!ha_api_connected()) {
    image_card_log_diagnostics(ctx, "picture-waiting-ha-api");
    image_card_wait_for_picture(ctx);
    return;
  }
  const std::string entity_id = ctx->entity_id;
  std::string proxy_path = image_card_entity_proxy_path(entity_id);
  if (!proxy_path.empty()) {
    if (image_card_base_url(ctx).empty()) {
      image_card_log_diagnostics(ctx, "picture-waiting-base-url");
      image_card_wait_for_picture(ctx);
      return;
    }
    if (image_card_valid_access_token(ctx->access_token)) {
      std::string authed_path = image_card_proxy_path_with_token(proxy_path, ctx->access_token);
      image_card_handle_picture(ctx, esphome::StringRef(authed_path));
      return;
    }
    if (ctx->access_token_request_pending) {
      if (!image_card_access_token_request_expired(ctx)) {
        image_card_log_diagnostics(ctx, "picture-waiting-token-request");
        image_card_wait_for_picture(ctx);
        return;
      }
      ESP_LOGW("image_card", "Timed out waiting for access token for %s",
               ctx->entity_id.c_str());
      ctx->access_token_request_pending = false;
      ctx->access_token_request_started_ms = 0;
    }
    const uint32_t generation = ha_subscription_generation();
    ctx->access_token_request_pending = true;
    ctx->access_token_request_started_ms = esphome::millis();
    bool requested = ha_read_retained_attribute(
      entity_id,
      std::string("access_token"),
      std::function<void(esphome::StringRef)>(
        [ctx, entity_id, generation, proxy_path](esphome::StringRef token_ref) {
          if (!image_card_context_current(ctx, entity_id, generation)) return;
          ctx->access_token_request_pending = false;
          ctx->access_token_request_started_ms = 0;
          std::string token = string_ref_limited(token_ref, 512);
          if (!image_card_valid_access_token(token)) {
            ctx->access_token.clear();
            image_card_log_diagnostics(ctx, "picture-waiting-token");
            image_card_wait_for_picture(ctx);
            return;
          }
          ctx->access_token = token;
          std::string authed_path = image_card_proxy_path_with_token(proxy_path, token);
          image_card_handle_picture(ctx, esphome::StringRef(authed_path));
        }),
      ctx
    );
    if (!requested) {
      ctx->access_token_request_pending = false;
      ctx->access_token_request_started_ms = 0;
      image_card_log_diagnostics(ctx, "picture-attribute-request-queued");
      image_card_wait_for_picture(ctx);
    } else {
      image_card_wait_for_picture(ctx);
    }
    return;
  }
  if (image_card_prefer_local_picture(ctx)) {
    const uint32_t generation = ha_subscription_generation();
    bool requested_local = ha_read_retained_attribute(
      entity_id,
      std::string("entity_picture_local"),
      std::function<void(esphome::StringRef)>(
        [ctx, entity_id, generation](esphome::StringRef picture) {
          if (!image_card_context_current(ctx, entity_id, generation)) return;
          std::string local = string_ref_limited(picture, 4096);
          if (!local.empty() && local != "unknown" && local != "unavailable" && local != "None") {
            ctx->pending_fallback_picture.clear();
            image_card_handle_picture(ctx, picture);
            return;
          }
          if (!ctx->pending_fallback_picture.empty()) {
            std::string fallback = ctx->pending_fallback_picture;
            ctx->pending_fallback_picture.clear();
            image_card_handle_picture(ctx, esphome::StringRef(fallback));
            return;
          }
          bool fallback_requested = ha_read_retained_attribute(
            entity_id,
            std::string("entity_picture"),
            std::function<void(esphome::StringRef)>(
              [ctx, entity_id, generation](esphome::StringRef fallback_picture) {
                if (!image_card_context_current(ctx, entity_id, generation)) return;
                image_card_handle_picture(ctx, fallback_picture);
              }),
            ctx
          );
          if (!fallback_requested) image_card_handle_picture(ctx, picture);
          else image_card_wait_for_picture(ctx);
        }),
      ctx
    );
    if (requested_local) {
      image_card_wait_for_picture(ctx);
      return;
    }
  }
  const uint32_t generation = ha_subscription_generation();
  bool requested = ha_read_retained_attribute(
    entity_id,
    std::string("entity_picture"),
    std::function<void(esphome::StringRef)>(
      [ctx, entity_id, generation](esphome::StringRef picture) {
        if (!image_card_context_current(ctx, entity_id, generation)) return;
        if (image_card_prefer_local_picture(ctx)) {
          ctx->pending_fallback_picture = string_ref_limited(picture, 4096);
          image_card_request_picture(ctx);
          return;
        }
        image_card_handle_picture(ctx, picture);
      }),
    ctx
  );
  if (!requested && (ha_api_connected() || image_card_startup_retry_active(ctx))) {
    ESP_LOGD("image_card", "Queued entity_picture retry for %s: connected=%d state_connected=%d",
             entity_id.c_str(), ha_api_connected(), ha_api_state_connected());
    image_card_log_diagnostics(ctx, "picture-retry-queued");
    image_card_wait_for_picture(ctx);
  } else if (requested) {
    image_card_wait_for_picture(ctx);
  }
}

inline void subscribe_image_card_access_token(ImageCardCtx *ctx,
                                              const std::string &entity_id) {
  if (!ctx || image_card_entity_proxy_path(entity_id).empty()) return;
  const uint32_t generation = ha_subscription_generation();
  ha_subscribe_attribute(
    entity_id,
    std::string("access_token"),
    std::function<void(esphome::StringRef)>(
      [ctx, entity_id, generation](esphome::StringRef token_ref) {
        if (!image_card_context_current(ctx, entity_id, generation)) return;
        ctx->access_token_request_pending = false;
        ctx->access_token_request_started_ms = 0;
        std::string token = string_ref_limited(token_ref, 512);
        if (!image_card_valid_access_token(token)) {
          ctx->access_token.clear();
          return;
        }
        if (token == ctx->access_token) return;
        ctx->access_token = token;
        image_card_request_picture(ctx);
      }),
    HA_SUBSCRIPTION_SCOPE_DEFAULT,
    true
  );
}

inline void image_card_apply_entity_state(ImageCardCtx *ctx,
                                          esphome::StringRef state) {
  if (!ctx) return;
  const std::string value = string_ref_limited(state, 64);
  const bool unavailable = value == "unavailable" || value == "unknown";
  if (ctx->entity_id.rfind("image.", 0) == 0) {
    if (unavailable) {
      // A recovered entity may report the same timestamp it had before going
      // unavailable. Forget that baseline so recovery triggers a fresh image.
      ctx->revision.invalidate();
    } else if (!ctx->revision.observe(string_ref_limited(state, 80))) {
      return;
    }
  }
  const bool recovered = ctx->camera_entity_unavailable && !unavailable;
  ctx->camera_entity_unavailable = unavailable;
  if (unavailable) {
    ctx->image->cancel_update();
    image_card_release_download_slot(ctx);
    if (image_card_modal_active_for(ctx) && ctx->modal_image)
      ctx->modal_image->cancel_update();
    ctx->next_download_retry_ms = 0;
    image_card_show_camera_unavailable(ctx);
    return;
  }
  if (recovered) {
    ctx->camera_download_errors = 0;
    ctx->camera_retry_after_ms = 0;
    ctx->last_download_completed_ms = 0;
  }
  image_card_request_picture(ctx);
}

inline void subscribe_image_card_entity_state(ImageCardCtx *ctx,
                                              const std::string &entity_id) {
  if (!ctx || entity_id.empty()) return;
  const uint32_t generation = ha_subscription_generation();
  ha_subscribe_state(
    entity_id,
    std::function<void(esphome::StringRef)>(
      [ctx, entity_id, generation](esphome::StringRef state) {
        if (!image_card_context_current(ctx, entity_id, generation)) return;
        image_card_apply_entity_state(ctx, state);
      }),
    HA_SUBSCRIPTION_SCOPE_DEFAULT, true
  );
}

inline void image_card_refresh_entity_state(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active || ctx->entity_id.empty() || image_card_pipeline_suspended()) return;
  const std::string entity_id = ctx->entity_id;
  const uint32_t generation = ha_subscription_generation();
  ha_read_retained_state(
    entity_id,
    std::function<void(esphome::StringRef)>(
      [ctx, entity_id, generation](esphome::StringRef state) {
        if (!image_card_context_current(ctx, entity_id, generation)) return;
        image_card_apply_entity_state(ctx, state);
      })
  );
}

inline bool image_card_context_current(ImageCardCtx *ctx,
                                       const std::string &entity_id,
                                       uint32_t generation) {
  return ctx && ctx->active && !image_card_pipeline_suspended() &&
         generation == ha_subscription_generation() &&
         ctx->entity_id == entity_id;
}

inline void image_card_cancel_scheduled_tile_request(ImageCardCtx *ctx) {
  if (!ctx->scheduled_tile_request) return;
  ctx->scheduled_tile_request = false;
  if (ctx->download_active && ctx->image) ctx->image->cancel_update();
  ctx->refresh_schedule.in_flight = false;
  ctx->next_download_retry_ms = 0;
  image_card_release_download_slot(ctx);
}

// A queued request may be resumed by another tile's completion callback.
inline bool image_card_scheduled_tile_request_allowed(ImageCardCtx *ctx) {
  if (!ctx->scheduled_tile_request || ctx->download_active) return true;
  if (!image_card_modal_active_for(ctx) && image_card_context_on_active_screen(ctx) &&
      ctx->refresh_schedule.due(esphome::millis(), ha_api_state_connected())) return true;
  image_card_cancel_scheduled_tile_request(ctx);
  return false;
}

inline void image_card_request_source_url(ImageCardCtx *ctx, bool source_changed) {
  if (!ctx || !ctx->active || !ctx->image || ctx->source_url.empty() ||
      image_card_pipeline_suspended()) return;
  if (!image_card_scheduled_tile_request_allowed(ctx)) return;
  uint32_t now = esphome::millis();
  if (image_card_camera_retry_blocked(ctx)) return;
  if (image_card_modal_active_for(ctx)) {
    ctx->next_download_retry_ms = now + IMAGE_CARD_MODAL_REFRESH_DELAY_MS;
    ESP_LOGD("image_card", "Deferring image refresh while modal is open for %s", ctx->entity_id.c_str());
    image_card_log_diagnostics(ctx, "tile-refresh-deferred-modal");
    return;
  }
  lv_coord_t width = 0;
  lv_coord_t height = 0;
  const auto resize_mode = image_card_tile_resize_mode(ctx);
  if (!image_card_position_context_widget(ctx, &width, &height)) return;
  lv_coord_t decode_width = image_card_media_artwork_target_width(ctx, width);
  lv_coord_t decode_height = height;
  lv_obj_t *loading = image_card_loading_widget(ctx->widget);
  image_card_position_widget(ctx->btn, loading);
  image_card_refresh_loading_layout(loading);
  const bool image_entity = ctx->entity_id.rfind("image.", 0) == 0;
  bool replace_pending_request = ctx->download_active && source_changed && !image_entity;
  if (ctx->download_active && (!source_changed || image_entity)) {
    ESP_LOGD("image_card", "Skipping duplicate image refresh while download is active for %s",
             ctx->entity_id.c_str());
    image_card_log_diagnostics(ctx, "tile-refresh-duplicate", width, height);
    return;
  }
  if (!replace_pending_request && !image_card_memory_available(ctx, "tile", decode_width, decode_height)) {
    ctx->next_download_retry_ms = now + IMAGE_CARD_RETRY_INTERVAL_MS;
    if (ctx->scheduled_tile_request) {
      image_card_finish_scheduled_tile_request(ctx, false);
      ctx->next_download_retry_ms = 0;
    }
    if (!ctx->image_ready) {
      image_card_hide(ctx);
      image_card_set_loading_state(ctx, "Unavailable", true);
    }
    return;
  }
  int request_width = 0;
  int request_height = 0;
  image_card_tile_request_size(decode_width, decode_height, &request_width, &request_height);
  ctx->url = image_card_sized_url(ctx->source_url, request_width, request_height);
  ctx->requested_once = true;
  ctx->download_active = true;
  ctx->next_download_retry_ms = 0;
  ctx->last_tile_request_started_ms = now;
  if (ctx->scheduled_tile_request) ctx->refresh_schedule.started();
  ctx->revision.tile_requested = ctx->revision.latest;
  ctx->explicit_picture_refresh = false;
  ctx->image->set_target_size(decode_width, decode_height);
  ctx->image->set_resize_mode(resize_mode);
  ESP_LOGI("image_card", "%s camera image for %s",
           replace_pending_request ? "Updating queued" : "Downloading", ctx->entity_id.c_str());
  image_card_log_diagnostics(ctx, "tile-download-start", request_width, request_height);
  int max_source_dim = request_width > request_height ? request_width : request_height;
  std::string effective_url = ctx->image->request_update_url(ctx->url, max_source_dim);
  if (effective_url.empty()) {
    image_card_finish_scheduled_tile_request(ctx, false);
    image_card_release_download_slot(ctx);
  }
  if (!effective_url.empty()) {
    ctx->url = effective_url;
  }
}

inline bool image_card_request_modal_source_url(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active || !image_card_has_separate_modal_image(ctx) ||
      ctx->source_url.empty() || !image_card_modal_active_for(ctx)) {
    return false;
  }
  if (image_card_camera_retry_blocked(ctx)) return false;
  if (image_card_pipeline_suspended()) return false;
  if (!image_card_modal_refresh_supported()) {
    ESP_LOGI("image_card", "Using cached tile image in modal for small P4 screen: %s",
             ctx->entity_id.c_str());
    image_card_log_diagnostics(ctx, "modal-refresh-unsupported");
    return false;
  }
  if (ctx->refresh_schedule.in_flight) return true;
  ImageCardModalUi &ui = image_card_modal_ui();
  lv_obj_update_layout(ui.panel);
  lv_coord_t panel_width = lv_obj_get_width(ui.panel);
  lv_coord_t panel_height = lv_obj_get_height(ui.panel);
  int width = 0;
  int height = 0;
  image_card_limit_target_size(panel_width, panel_height, &width, &height);
  if (width <= 0 || height <= 0) return false;
  if (!image_card_memory_available(ctx, "modal", width, height)) return false;
  ctx->modal_url = image_card_sized_url(ctx->source_url, width, height);
  ctx->modal_source_url = ctx->source_url;
  ctx->modal_image->set_target_size(width, height);
  ctx->modal_image->set_fit_background_color(ctx->fit_background_color);
  ctx->modal_image->set_resize_mode(
    ctx->modal_fit ? esphome::artwork_image::ImageResizeMode::FIT
                   : esphome::artwork_image::ImageResizeMode::COVER);
  if (!image_card_modal_has_preview(ctx)) image_card_show_modal_loading(ctx, "Loading");
  ESP_LOGI("image_card", "Downloading modal camera image for %s", ctx->entity_id.c_str());
  ctx->last_modal_request_started_ms = esphome::millis();
  image_card_log_diagnostics(ctx, "modal-download-start", width, height);
  int max_source_dim = width > height ? width : height;
  ctx->revision.modal_requested = ctx->revision.latest;
  ctx->explicit_picture_refresh = false;
  ctx->refresh_schedule.started();
  std::string effective_url = ctx->modal_image->request_update_url(ctx->modal_url, max_source_dim);
  if (effective_url.empty()) return false;
  ctx->modal_url = effective_url;
  // A retry is consumed only once the modal downloader accepts the request,
  // not when the delayed request timer is created.
  ctx->next_download_retry_ms = 0;
  image_card_preempt_active_tile_for_modal();
  return true;
}

inline void image_card_modal_request_timer_cb(lv_timer_t *timer) {
  ImageCardModalUi &ui = image_card_modal_ui();
  ImageCardCtx *ctx = static_cast<ImageCardCtx *>(lv_timer_get_user_data(timer));
  if (ui.request_timer == timer) ui.request_timer = nullptr;
  lv_timer_del(timer);
  if (!ctx || ctx->source_url.empty() || !image_card_modal_active_for(ctx) ||
      !image_card_context_on_active_screen(ctx) || !ha_api_state_connected()) return;
  if (!image_card_request_modal_source_url(ctx)) {
    image_card_handle_modal_download_error(ctx);
  }
}

inline void image_card_cancel_modal_request_timer() {
  ImageCardModalUi &ui = image_card_modal_ui();
  if (!ui.request_timer) return;
  lv_timer_del(ui.request_timer);
  ui.request_timer = nullptr;
}

inline bool image_card_queue_modal_source_request(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active || !image_card_has_separate_modal_image(ctx) ||
      ctx->source_url.empty() || !image_card_modal_active_for(ctx) ||
      !image_card_modal_refresh_supported() || image_card_pipeline_suspended()) {
    return false;
  }
  if (!image_card_context_on_active_screen(ctx) || !ha_api_state_connected()) return false;
  // The expanded view needs its own image and fit mode. A scheduled tile
  // download shares this refresh clock and would otherwise block that request,
  // leaving the already-cropped tile preview on screen indefinitely.
  image_card_cancel_scheduled_tile_request(ctx);
  if (ctx->refresh_schedule.in_flight) return true;
  ImageCardModalUi &ui = image_card_modal_ui();
  if (ui.request_timer) return true;
  if (!image_card_modal_has_preview(ctx)) image_card_show_modal_loading(ctx, "Loading");
  image_card_cancel_modal_request_timer();
  ui.request_timer = lv_timer_create(
    image_card_modal_request_timer_cb, IMAGE_CARD_MODAL_REQUEST_DELAY_MS, ctx);
  if (!ui.request_timer) {
    image_card_log_diagnostics(ctx, "modal-request-immediate");
    bool requested = image_card_request_modal_source_url(ctx);
    if (!requested) image_card_handle_modal_download_error(ctx);
    return requested;
  }
  image_card_log_diagnostics(ctx, "modal-request-timer-created");
  return true;
}

inline void image_card_schedule_source_refresh(ImageCardCtx *ctx, uint32_t delay_ms,
                                               const char *reason) {
  if (!ctx || !ctx->active || ctx->source_url.empty() ||
      image_card_pipeline_suspended()) return;
  ctx->next_download_retry_ms = esphome::millis() + delay_ms;
  ESP_LOGI("image_card", "Queued %s image refresh for %s in %lu ms",
           reason ? reason : "camera", ctx->entity_id.c_str(),
           static_cast<unsigned long>(delay_ms));
}

inline void image_card_finish_modal_cleanup(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active || !ctx->image || image_card_modal_active_for(ctx)) return;
  image_card_log_diagnostics(ctx, "modal-cleanup");
  ImageCardCtx *active_modal = image_card_modal_ui().active;
  bool shared_modal_in_use = active_modal && active_modal->modal_image == ctx->modal_image;
  if (esphome::artwork_image::image_pipeline_should_cancel_modal_cleanup(
        image_card_has_separate_modal_image(ctx), shared_modal_in_use)) {
    if (image_card_retain_modal_cache(ctx->modal_image)) {
      ctx->modal_image->cancel_update();
      image_card_schedule_modal_cache_expiry(ctx->modal_image);
    } else {
      image_card_release_modal_cache(ctx->modal_image);
      image_card_log_diagnostics(ctx, "modal-cache-released");
    }
  }
  image_card_apply_context_widget_geometry(ctx);
}

inline void image_card_modal_cleanup_timer_cb(lv_timer_t *timer) {
  ImageCardCtx *ctx = static_cast<ImageCardCtx *>(lv_timer_get_user_data(timer));
  if (ctx && ctx->modal_cleanup_timer == timer) ctx->modal_cleanup_timer = nullptr;
  lv_timer_del(timer);
  image_card_finish_modal_cleanup(ctx);
}

inline void image_card_schedule_modal_cleanup(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active) return;
  if (ctx->modal_cleanup_timer) {
    lv_timer_del(ctx->modal_cleanup_timer);
    ctx->modal_cleanup_timer = nullptr;
  }
  ctx->modal_cleanup_timer = lv_timer_create(
    image_card_modal_cleanup_timer_cb, IMAGE_CARD_MODAL_CLEANUP_DELAY_MS, ctx);
  if (!ctx->modal_cleanup_timer) image_card_finish_modal_cleanup(ctx);
}

inline void image_card_abort_modal_open(ImageCardCtx *ctx, const char *reason) {
  ESP_LOGW("image_card", "Unable to open image modal for %s: %s",
           ctx ? ctx->entity_id.c_str() : "(unknown)",
           reason ? reason : "modal setup failed");
  image_card_log_diagnostics(ctx, "modal-open-abort");
  ImageCardModalUi &ui = image_card_modal_ui();
  image_card_cancel_modal_request_timer();
  if (ctx) {
    ctx->refresh_schedule.leave_expanded();
    ctx->revision_retry_ms = 0;
    if (image_card_has_separate_modal_image(ctx)) ctx->modal_image->cancel_update();
  }
  image_card_clear_widget_source(ui.image_widget);
  control_modal_delete_overlay(ControlModalKind::IMAGE_CARD, ui.overlay);
  ui = ImageCardModalUi();
  if (ctx && ctx->end_display_takeover) {
    ctx->end_display_takeover(espcontrol::DisplayTakeoverKind::INTERACTIVE);
  }
  image_card_schedule_modal_cleanup(ctx);
}

inline void image_card_hide_modal() {
  ImageCardModalUi &ui = image_card_modal_ui();
  ImageCardCtx *ctx = ui.active;
  if (ctx) ESP_LOGI("image_card", "Closing image modal for %s", ctx->entity_id.c_str());
  image_card_log_diagnostics(ctx, "modal-close");
  ImageCardModalCache &cache = image_card_modal_cache();
  // Retention measures time away from the modal, not time spent viewing it.
  if (ctx && cache.ready && cache.image == ctx->modal_image &&
      cache.entity_id == ctx->entity_id && cache.source_url == ctx->source_url) {
    cache.cached_at_ms = esphome::millis();
  }
  image_card_cancel_modal_request_timer();
  if (ctx) {
    ctx->refresh_schedule.leave_expanded();
    ctx->revision_retry_ms = 0;
    if (image_card_has_separate_modal_image(ctx)) ctx->modal_image->cancel_update();
  }
  image_card_clear_widget_source(ui.image_widget);
  control_modal_delete_overlay(ControlModalKind::IMAGE_CARD, ui.overlay);
  ui = ImageCardModalUi();
  if (ctx && ctx->end_display_takeover) {
    ctx->end_display_takeover(espcontrol::DisplayTakeoverKind::INTERACTIVE);
  }
  image_card_schedule_modal_cleanup(ctx);
}

inline bool image_card_can_open_modal(ImageCardCtx *ctx) {
  return ctx && ctx->active && ctx->image &&
         esphome::artwork_image::image_pipeline_modal_can_open(
           ctx->image_ready, !ctx->source_url.empty());
}

inline void image_card_open_modal(ImageCardCtx *ctx) {
  if (!image_card_can_open_modal(ctx)) {
    ESP_LOGW("image_card", "No camera card is available to open");
    image_card_log_diagnostics(ctx, "modal-open-not-ready");
    return;
  }
  ESP_LOGI("image_card", "Opening image modal for %s", ctx->entity_id.c_str());
  ctx->modal_open_started_ms = esphome::millis();
  image_card_log_diagnostics(ctx, "modal-open-start");
  if (ctx->modal_cleanup_timer) {
    lv_timer_del(ctx->modal_cleanup_timer);
    ctx->modal_cleanup_timer = nullptr;
    image_card_finish_modal_cleanup(ctx);
  }
  image_card_cancel_stale_modal_download(ctx);
  // Keep any scheduled tile retry alive. While the modal is open the normal
  // refresh path defers it, then starts it shortly after the modal closes.

  ControlModalShell shell = control_modal_open_shell(
    ControlModalKind::IMAGE_CARD, ctx->btn, ctx->width_compensation_percent,
    ctx->icon_font, image_card_hide_modal);
  if (!shell.overlay || !shell.panel || !shell.close_btn) {
    ESP_LOGW("image_card", "Unable to open image modal for %s: modal shell setup failed",
             ctx->entity_id.c_str());
    return;
  }
  set_clock_bar_modal_label(ctx->camera_name);
  control_modal_block_close_for(IMAGE_CARD_MODAL_CLOSE_GUARD_MS);

  ImageCardModalUi &ui = image_card_modal_ui();
  ui.active = ctx;
  ctx->refresh_schedule.enter_expanded(esphome::millis(), ctx->activity_trigger.on(
      ha_read_coordinator().connection_generation()));
  ui.overlay = shell.overlay;
  ui.panel = shell.panel;
  ui.back_btn = shell.close_btn;
  if (ctx->begin_display_takeover) {
    ctx->begin_display_takeover(espcontrol::DisplayTakeoverKind::INTERACTIVE);
  }
  image_card_log_diagnostics(ctx, "modal-display-takeover-began");
  image_card_style_modal_back_button(ui.back_btn, shell.layout);

  lv_obj_set_style_bg_color(ui.panel, lv_color_hex(current_theme().overlay), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(ui.panel, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_clip_corner(ui.panel, true, LV_PART_MAIN);

#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
  ui.image_widget = lv_image_create(ui.panel);
#else
  ui.image_widget = lv_img_create(ui.panel);
#endif
  if (!ui.image_widget) {
    image_card_abort_modal_open(ctx, "image widget setup failed");
    return;
  }
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(ui.image_widget, false);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(ui.image_widget, false);
  lv_obj_set_style_pad_all(ui.image_widget, 0, LV_PART_MAIN);
  lv_obj_set_style_border_width(ui.image_widget, 0, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(ui.image_widget, LV_OPA_TRANSP, LV_PART_MAIN);

  ui.loading_widget = lv_obj_create(ui.panel);
  if (!ui.loading_widget) {
    image_card_abort_modal_open(ctx, "loading widget setup failed");
    return;
  }
  lv_obj_set_style_bg_color(ui.loading_widget, lv_color_hex(theme_display_color(current_theme().surface_primary)), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(ui.loading_widget, LV_OPA_70, LV_PART_MAIN);
  lv_obj_set_style_border_color(ui.loading_widget, lv_color_hex(theme_display_color(current_theme().border)), LV_PART_MAIN);
  lv_obj_set_style_border_width(ui.loading_widget, 1, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(ui.loading_widget, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(ui.loading_widget, 0, LV_PART_MAIN);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(ui.loading_widget, false);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(ui.loading_widget, false);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.loading_widget, true);

  lv_obj_t *loading_icon = lv_label_create(ui.loading_widget);
  if (!loading_icon) {
    image_card_abort_modal_open(ctx, "loading icon setup failed");
    return;
  }
  if (ctx->icon_font) lv_obj_set_style_text_font(loading_icon, ctx->icon_font, LV_PART_MAIN);
  lv_obj_set_style_text_color(loading_icon, lv_color_hex(current_theme().text_primary), LV_PART_MAIN);
  lv_obj_set_style_text_opa(loading_icon, LV_OPA_COVER, LV_PART_MAIN);
  lv_label_set_display_text(loading_icon, IMAGE_CARD_LOADING_ICON);
  apply_icon_width_compensation(loading_icon);

  lv_obj_t *loading_label = lv_label_create(ui.loading_widget);
  if (!loading_label) {
    image_card_abort_modal_open(ctx, "loading label setup failed");
    return;
  }
  if (ctx->label_font) lv_obj_set_style_text_font(loading_label, ctx->label_font, LV_PART_MAIN);
  lv_obj_set_style_text_color(loading_label, lv_color_hex(current_theme().text_primary), LV_PART_MAIN);
  lv_obj_set_style_text_opa(loading_label, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_text_align(loading_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
  lv_label_set_long_mode(loading_label, LV_LABEL_LONG_DOT);
  lv_label_set_display_text(loading_label, espcontrol_i18n("Loading"));

  ImageCardModalCache &modal_cache = image_card_modal_cache();
  if (image_card_modal_cache_matches(ctx)) {
    image_card_show_modal_image(ctx, modal_cache.image);
    image_card_log_diagnostics(ctx, "modal-cache-shown");
  } else if (image_card_modal_has_tile_fallback(ctx)) {
    image_card_show_modal_image(ctx, ctx->image);
    image_card_log_diagnostics(ctx, "modal-tile-fallback-shown");
  } else {
    image_card_show_modal_loading(ctx, "Loading");
    image_card_log_diagnostics(ctx, "modal-open-before-tile-ready");
  }
  if (image_card_modal_needs_open_refresh(ctx)) {
    image_card_queue_modal_source_request(ctx);
  }
  if (ctx->camera_entity_unavailable || ctx->camera_download_errors != 0)
    image_card_show_camera_unavailable(ctx);
  lv_obj_move_foreground(ui.back_btn);
  lv_obj_move_foreground(ui.overlay);
}

inline void image_card_handle_picture(ImageCardCtx *ctx, esphome::StringRef picture) {
  if (!ctx || !ctx->active || !ctx->image || image_card_pipeline_suspended()) return;
  if (ctx->camera_entity_unavailable) {
    image_card_show_camera_unavailable(ctx);
    return;
  }
  ctx->next_picture_retry_ms = 0;
  std::string raw = string_ref_limited(picture, 4096);
  std::string base_url = image_card_base_url(ctx);
  std::string url = image_card_join_url(base_url, raw);
  if (url.empty()) {
    std::string proxy_path = image_card_entity_proxy_path(ctx->entity_id);
    if (!proxy_path.empty() && base_url.empty()) {
      ESP_LOGD("image_card", "Waiting for Home Assistant base URL before loading %s",
               ctx->entity_id.c_str());
      image_card_log_diagnostics(ctx, "picture-empty-base-url");
      image_card_wait_for_picture(ctx);
      return;
    }
  }
  if (url.empty()) {
    ESP_LOGW("image_card", "No usable image URL for %s", ctx->entity_id.c_str());
    image_card_log_diagnostics(ctx, "picture-no-url");
    if (ctx->media_artwork) {
      image_card_clear_media_artwork(ctx);
      return;
    }
    if (ctx->image_ready) return;
    image_card_wait_for_picture(ctx);
    return;
  }
  if (!image_card_home_assistant_proxy_authed(url) &&
      image_card_valid_access_token(ctx->access_token)) {
    url = image_card_proxy_path_with_token(url, ctx->access_token);
  }
  if (!image_card_home_assistant_proxy_authed(url) &&
      ctx->access_token_request_pending) {
    if (!image_card_access_token_request_expired(ctx)) {
      image_card_wait_for_picture(ctx);
      return;
    }
    ESP_LOGW("image_card", "Timed out waiting for access token for %s",
             ctx->entity_id.c_str());
    ctx->access_token_request_pending = false;
    ctx->access_token_request_started_ms = 0;
  }
  if (!image_card_home_assistant_proxy_authed(url) &&
      !ctx->access_token_request_pending) {
    const std::string entity_id = ctx->entity_id;
    const std::string retry_picture = raw;
    const uint32_t generation = ha_subscription_generation();
    ctx->access_token_request_pending = true;
    ctx->access_token_request_started_ms = esphome::millis();
    bool requested = ha_read_retained_attribute(
      entity_id,
      std::string("access_token"),
      std::function<void(esphome::StringRef)>(
        [ctx, entity_id, retry_picture, generation](esphome::StringRef token_ref) {
          if (!image_card_context_current(ctx, entity_id, generation)) return;
          ctx->access_token_request_pending = false;
          ctx->access_token_request_started_ms = 0;
          std::string token = string_ref_limited(token_ref, 512);
          if (!image_card_valid_access_token(token)) {
            ctx->access_token.clear();
            image_card_schedule_picture_retry(ctx, IMAGE_CARD_RETRY_INTERVAL_MS);
            image_card_set_loading_state(ctx, "Loading", true);
            return;
          }
          ctx->access_token = token;
          image_card_handle_picture(ctx, esphome::StringRef(retry_picture));
        }),
      ctx
    );
    if (requested) {
      image_card_wait_for_picture(ctx);
      return;
    }
    ctx->access_token_request_pending = false;
    ctx->access_token_request_started_ms = 0;
  }
  if (!image_card_home_assistant_proxy_authed(url)) {
    ESP_LOGW("image_card", "Skipping unauthenticated Home Assistant image proxy for %s",
             ctx->entity_id.c_str());
    image_card_log_diagnostics(ctx, "picture-unauthenticated-proxy");
    if (ctx->image_ready) return;
    image_card_wait_for_picture(ctx);
    return;
  }
  if (image_card_uses_rejected_camera_token(ctx, url)) return;
  if (espcontrol::artwork::artwork_picture_response_clears_retry(
        ctx->media_artwork, ctx->media_artwork_retry_mask)) {
    ctx->next_picture_retry_ms = 0;
  }
  uint32_t now = esphome::millis();
  bool source_changed = ctx->source_url != url;
  const bool recovering_camera_auth = ctx->source_url.empty() && !ctx->rejected_camera_token.empty();
  const bool image_entity = ctx->entity_id.rfind("image.", 0) == 0;
  const bool dirty = image_entity && (image_card_modal_active_for(ctx)
      ? ctx->revision.modal_dirty() : ctx->revision.tile_dirty());
  if (image_entity) {
    ctx->source_url = url;
    if (ctx->image_ready && !dirty && !ctx->explicit_picture_refresh) return;
  }
  if (!dirty && !ctx->media_artwork && ctx->image_ready &&
      ctx->camera_download_errors == 0 && !ctx->camera_entity_unavailable && !source_changed &&
      ctx->last_download_completed_ms != 0 &&
      (uint32_t)(now - ctx->last_download_completed_ms) <
        IMAGE_CARD_MIN_REPEAT_REFRESH_MS) {
    ESP_LOGD("image_card", "Skipping recent image refresh for %s",
             ctx->entity_id.c_str());
    image_card_log_diagnostics(ctx, "picture-recent-refresh-skipped");
    ctx->explicit_picture_refresh = false;
    return;
  }
  ctx->source_url = url;
  image_card_log_diagnostics(ctx, "picture-url-ready");
  if (image_card_modal_active_for(ctx)) {
    if (recovering_camera_auth && image_card_camera_retry_blocked(ctx)) return;
    // Configured camera modes control repeated downloads; HA token/state events
    // may update credentials but must not defeat activity windows or rate limits.
    if (image_entity || ctx->explicit_picture_refresh ||
        ctx->refresh_schedule.mode == espcontrol::camera::RefreshMode::OFF ||
        ctx->refresh_schedule.due(now, ha_api_state_connected())) {
      image_card_queue_modal_source_request(ctx);
    }
    image_card_schedule_source_refresh(ctx, IMAGE_CARD_MODAL_REFRESH_DELAY_MS, "tile");
    return;
  }
  image_card_request_source_url(ctx, source_changed);
}

inline void image_card_process_media_artwork(ImageCardCtx *ctx,
                                             bool response_window_expired = false) {
  if (!ctx || !ctx->active || !ctx->media_artwork) return;
  const bool batch_complete = ctx->media_artwork_refresh.complete();
  const bool response_received = ctx->media_artwork_refresh.received_mask != 0;
  const bool refresh_forced = ctx->media_artwork_refresh.forced;
  const bool prefer_refreshed_remote =
    ctx->media_artwork_sources.remote_changed_in_refresh();
  const espcontrol::artwork::SourceSelection selection =
      ctx->media_artwork_sources.select(ctx->source_url, prefer_refreshed_remote);
  const std::string &chosen = selection.primary;
  bool timeout_retry_exhausted = false;
  if (espcontrol::artwork::artwork_batch_waits_for_companion(
          batch_complete, chosen.empty(), response_window_expired)) {
    image_card_log_diagnostics(ctx, "media-artwork-waiting-for-companion");
    return;
  }
  if (response_window_expired) {
    const uint8_t missing_mask = ctx->media_artwork_refresh.missing_mask();
    const bool replacement_refresh_scheduled =
      ctx->media_artwork_trigger.pending &&
      ctx->media_artwork_trigger_timer != nullptr;
    if (replacement_refresh_scheduled) {
      ctx->media_artwork_retry_mask = 0;
    } else if (missing_mask != 0 &&
               espcontrol::artwork::artwork_timeout_retry_allowed(
                 ctx->media_artwork_timeout_retries,
                 IMAGE_CARD_MEDIA_ARTWORK_MAX_TIMEOUT_RETRIES)) {
      ctx->media_artwork_retry_mask = espcontrol::artwork::artwork_timeout_retry_mask(
        ctx->media_artwork_retry_mask, missing_mask, false);
      ++ctx->media_artwork_timeout_retries;
    } else if (missing_mask != 0) {
      ctx->media_artwork_retry_mask = 0;
      ctx->next_picture_retry_ms = 0;
      timeout_retry_exhausted = true;
    }
    if (replacement_refresh_scheduled) ctx->next_picture_retry_ms = 0;
  }
  if (batch_complete) ctx->media_artwork_timeout_retries = 0;
  ctx->media_artwork_refresh.finish();
  // Settling an attribute batch does not satisfy a track-change refresh when
  // no usable response arrived. Carry it into a retry or reconnect recovery;
  // clear it only once the selected artwork is handed to the download path.
  ctx->media_artwork_refresh_forced |= refresh_forced;
  ctx->media_artwork_sources.finish_refresh();
  if (espcontrol::artwork::artwork_pending_refresh_needs_reschedule(
        ctx->media_artwork_trigger.pending,
        ctx->media_artwork_trigger_timer != nullptr)) {
    const bool force_refresh =
      espcontrol::artwork::artwork_rescheduled_refresh_forced(
        refresh_forced, ctx->media_artwork_trigger.forced);
    ctx->media_artwork_retry_mask = 0;
    ctx->next_picture_retry_ms = 0;
    image_card_schedule_media_artwork_refresh(ctx, force_refresh);
    image_card_log_diagnostics(ctx, "media-artwork-pending-refresh-rescheduled");
    return;
  }
  if (ctx->media_artwork_retry_mask != 0) {
    image_card_schedule_picture_retry(
      ctx,
      ha_api_connected() ? IMAGE_CARD_API_RETRY_INTERVAL_MS : IMAGE_CARD_RETRY_INTERVAL_MS);
    if (!ctx->image_ready) image_card_set_loading_state(ctx, "Loading", true);
  }
  if (chosen.empty()) {
    if (timeout_retry_exhausted && !ctx->image_ready) {
      image_card_clear_media_artwork(ctx);
      image_card_set_loading_state(ctx, "Unavailable", true);
      image_card_log_diagnostics(ctx, "media-artwork-timeout-unavailable");
      return;
    }
    if (espcontrol::artwork::artwork_empty_selection_preserves_pending_refresh(
          true, ctx->media_artwork_trigger.pending) ||
        espcontrol::artwork::artwork_empty_selection_preserves_retry(
          true, ctx->media_artwork_retry_mask) ||
        espcontrol::artwork::artwork_timeout_exhaustion_preserves_current(
          timeout_retry_exhausted, ctx->image_ready)) {
      image_card_log_diagnostics(ctx, "media-artwork-pending-refresh-preserved");
      return;
    }
    image_card_clear_media_artwork(ctx);
    return;
  }
  if (espcontrol::artwork::artwork_timeout_preserves_displayed_image(
        response_window_expired, response_received, ctx->image_ready)) {
    image_card_log_diagnostics(ctx, "media-artwork-timeout-current-preserved");
    return;
  }
  if (!espcontrol::artwork::artwork_selection_needs_download(
          refresh_forced, chosen == ctx->source_url)) {
    image_card_log_diagnostics(ctx, "media-artwork-unchanged");
    return;
  }
  ctx->media_artwork_refresh_forced = false;
  image_card_handle_picture(ctx, esphome::StringRef(chosen));
}

inline void image_card_media_artwork_timer_cb(lv_timer_t *timer) {
  ImageCardCtx *ctx = static_cast<ImageCardCtx *>(lv_timer_get_user_data(timer));
  if (ctx && ctx->media_artwork_timer == timer) ctx->media_artwork_timer = nullptr;
  lv_timer_del(timer);
  image_card_process_media_artwork(ctx, true);
}

inline void image_card_schedule_media_artwork_process(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active || !ctx->media_artwork) return;
  if (ctx->media_artwork_timer) lv_timer_del(ctx->media_artwork_timer);
  ctx->media_artwork_timer = lv_timer_create(
    image_card_media_artwork_timer_cb, IMAGE_CARD_MEDIA_ARTWORK_RESPONSE_DEBOUNCE_MS, ctx);
  if (!ctx->media_artwork_timer) image_card_process_media_artwork(ctx, true);
}

inline void image_card_handle_media_artwork_picture(ImageCardCtx *ctx,
                                                    esphome::StringRef picture,
                                                    bool local,
                                                    uint32_t request_generation) {
  if (!ctx || !ctx->active || !ctx->media_artwork) return;
  if (!ctx->media_artwork_refresh.receive(request_generation, local)) {
    ESP_LOGD("image_card", "Ignoring stale media artwork response for %s", ctx->entity_id.c_str());
    return;
  }
  ctx->media_artwork_retry_mask = espcontrol::artwork::artwork_source_mark_received(
    ctx->media_artwork_retry_mask, local);
  std::string raw = string_ref_limited(picture, 4096);
  if (!local &&
      !espcontrol::artwork::artwork_entity_picture_present(raw)) {
    ESP_LOGD("image_card", "Clearing artwork for %s because entity_picture is empty",
             ctx->entity_id.c_str());
    image_card_clear_media_artwork(ctx);
    return;
  }
  std::string url = image_card_join_url(image_card_base_url(ctx), raw);
  ESP_LOGD("image_card", "Artwork %s response for %s: value=%s base_url=%s",
           local ? "local" : "remote", ctx->entity_id.c_str(),
           raw.empty() || raw == "unknown" || raw == "unavailable" ? "empty" : "present",
           image_card_base_url(ctx).empty() ? "missing" : "ready");
  // These two attribute requests run independently. A delayed remote callback
  // must not discard a newer local proxy URL that has already arrived.
  bool source_changed = ctx->media_artwork_sources.update(
      local, url,
      espcontrol::artwork::RemoteUpdatePolicy::PRESERVE_LOCAL);
  if (local) {
    if (!url.empty() && url != ctx->source_url) ctx->startup_download_errors = 0;
    if (!url.empty()) ctx->pending_fallback_picture.clear();
  } else {
    ctx->pending_fallback_picture = raw;
    if (!url.empty() && url != ctx->source_url) {
      ctx->startup_download_errors = 0;
    }
  }
  const bool batch_complete = ctx->media_artwork_refresh.complete();
  if (!espcontrol::artwork::artwork_response_needs_processing(
          source_changed, ctx->media_artwork_refresh.forced) && !batch_complete) {
    image_card_schedule_media_artwork_process(ctx);
    return;
  }
  if (batch_complete) {
    if (ctx->media_artwork_timer) {
      lv_timer_del(ctx->media_artwork_timer);
      ctx->media_artwork_timer = nullptr;
    }
    image_card_log_diagnostics(ctx, "media-artwork-batch-complete");
    image_card_process_media_artwork(ctx);
    return;
  }
  image_card_schedule_media_artwork_process(ctx);
}

inline void image_card_request_media_artwork(ImageCardCtx *ctx, bool force_refresh) {
  if (!ctx || !ctx->active || !ctx->media_artwork || ctx->entity_id.empty()) return;
  const std::string entity_id = ctx->entity_id;
  const uint32_t generation = ha_subscription_generation();
  uint8_t request_mask = espcontrol::artwork::artwork_source_request_mask(
    ctx->media_artwork_retry_mask);
  const bool retry_request = ctx->media_artwork_retry_mask != 0;
  if (!retry_request) ctx->media_artwork_timeout_retries = 0;
  const bool refresh_forced = espcontrol::artwork::artwork_refresh_forced(
    ctx->media_artwork_refresh.forced,
    ctx->media_artwork_refresh_forced,
    force_refresh);
  ctx->media_artwork_refresh_forced = false;
  // Preserve the last paired candidates so an unchanged remote favicon is not
  // mistaken for new artwork merely because the selected local proxy differs.
  // Empty responses still clear each candidate explicitly.
  ctx->media_artwork_sources.begin_refresh();
  // A response-window timer belongs to the batch that created it. A partial
  // queue retry can begin a new batch before that timer expires, so cancel it
  // here rather than allowing the old timeout to settle the new generation.
  if (ctx->media_artwork_timer) {
    lv_timer_del(ctx->media_artwork_timer);
    ctx->media_artwork_timer = nullptr;
  }
  const uint32_t request_generation = ctx->media_artwork_refresh.begin(
    request_mask, refresh_forced);
  ESP_LOGD("image_card", "Requesting artwork pair for %s: mask=%u forced=%d state_connected=%d",
           entity_id.c_str(), static_cast<unsigned>(request_mask), refresh_forced,
           ha_api_state_connected());
  bool remote_queued = true;
  if ((request_mask & espcontrol::artwork::ARTWORK_SOURCE_REMOTE) != 0) {
    remote_queued = ha_read_retained_attribute(
      entity_id,
      std::string("entity_picture"),
      std::function<void(esphome::StringRef)>(
        [ctx, entity_id, generation, request_generation](esphome::StringRef picture) {
          if (!image_card_context_current(ctx, entity_id, generation)) return;
          image_card_handle_media_artwork_picture(ctx, picture, false, request_generation);
        }),
      ctx
    );
  }
  bool local_queued = true;
  if ((request_mask & espcontrol::artwork::ARTWORK_SOURCE_LOCAL) != 0) {
    local_queued = ha_read_retained_attribute(
      entity_id,
      std::string("entity_picture_local"),
      std::function<void(esphome::StringRef)>(
        [ctx, entity_id, generation, request_generation](esphome::StringRef picture) {
          if (!image_card_context_current(ctx, entity_id, generation)) return;
          image_card_handle_media_artwork_picture(ctx, picture, true, request_generation);
        }),
      ctx
    );
  }
  ctx->media_artwork_retry_mask = espcontrol::artwork::artwork_source_failed_mask(
    request_mask, remote_queued, local_queued);
  if (ctx->media_artwork_retry_mask != 0) {
    image_card_log_diagnostics(ctx, "media-artwork-retry-queued");
    image_card_schedule_picture_retry(
      ctx,
      ha_api_connected() ? IMAGE_CARD_API_RETRY_INTERVAL_MS : IMAGE_CARD_RETRY_INTERVAL_MS);
    if (!ctx->image_ready) image_card_set_loading_state(ctx, "Loading", true);
  }
  if (espcontrol::artwork::artwork_batch_needs_response_timer(
        ctx->media_artwork_refresh.active(), ctx->media_artwork_timer != nullptr)) {
    image_card_schedule_media_artwork_process(ctx);
  }
}

inline void image_card_media_artwork_trigger_timer_cb(lv_timer_t *timer) {
  ImageCardCtx *ctx = static_cast<ImageCardCtx *>(lv_timer_get_user_data(timer));
  if (ctx && ctx->media_artwork_trigger_timer == timer) {
    ctx->media_artwork_trigger_timer = nullptr;
  }
  lv_timer_del(timer);
  if (!ctx || !ctx->active || !ctx->media_artwork) return;
  // Notifications produced while Home Assistant is returning the current
  // remote/local pair belong to the active batch. Keep their coalesced trigger
  // pending until that batch settles; starting another read here would advance
  // the generation and reject both in-flight replies as stale.
  if (ctx->media_artwork_refresh.active()) {
    ctx->media_artwork_trigger_timer = lv_timer_create(
      image_card_media_artwork_trigger_timer_cb,
      IMAGE_CARD_MEDIA_ARTWORK_TRIGGER_DEBOUNCE_MS, ctx);
    return;
  }
  image_card_request_media_artwork(ctx, ctx->media_artwork_trigger.consume());
}

inline void image_card_schedule_media_artwork_refresh(ImageCardCtx *ctx,
                                                      bool force_refresh) {
  if (!ctx || !ctx->active || !ctx->media_artwork || ctx->entity_id.empty()) return;
  ctx->media_artwork_trigger.schedule(force_refresh);
  if (ctx->media_artwork_trigger_timer) lv_timer_del(ctx->media_artwork_trigger_timer);
  ctx->media_artwork_trigger_timer = lv_timer_create(
    image_card_media_artwork_trigger_timer_cb,
    IMAGE_CARD_MEDIA_ARTWORK_TRIGGER_DEBOUNCE_MS, ctx);
  if (!ctx->media_artwork_trigger_timer) {
    image_card_request_media_artwork(ctx, ctx->media_artwork_trigger.consume());
  }
}

inline void image_card_refresh_media_artwork_on_metadata_change(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active || !ctx->media_artwork) return;
  if (espcontrol::artwork::artwork_metadata_refresh_clears_retry(
        ctx->media_artwork_retry_mask)) {
    ctx->media_artwork_retry_mask = 0;
    ctx->media_artwork_timeout_retries = 0;
    ctx->next_picture_retry_ms = 0;
  }
  image_card_schedule_media_artwork_refresh(ctx, true);
}

inline std::function<bool()> &image_card_page_visible() {
  static std::function<bool()> visible;
  return visible;
}

inline bool image_card_context_visible_on_active_screen(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active || !ctx->btn ||
      espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(ctx->btn)) {
    return false;
  }
  if (image_card_page_visible() && !image_card_page_visible()()) return false;
  const ControlModalActive &active_modal = control_modal_active();
  if (active_modal.kind != ControlModalKind::NONE &&
      (active_modal.kind != ControlModalKind::IMAGE_CARD ||
       !image_card_modal_active_for(ctx))) {
    return false;
  }
  // Remote entity controls can be visible over a different grid page.
  if (image_card_modal_active_for(ctx)) return true;
  lv_obj_t *screen = ctx->btn;
  while (lv_obj_get_parent(screen) != nullptr) screen = lv_obj_get_parent(screen);
  return screen == lv_scr_act();
}

inline bool image_card_context_on_active_screen(ImageCardCtx *ctx) {
  return ctx && !ctx->media_artwork &&
         image_card_context_visible_on_active_screen(ctx);
}

inline void image_card_request_camera_picture_attribute(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active || ctx->media_artwork || ctx->entity_id.empty() ||
      image_card_pipeline_suspended()) return;
  const std::string entity_id = ctx->entity_id;
  const uint32_t generation = ha_subscription_generation();
  bool requested = ha_read_retained_attribute(
    entity_id,
    std::string("entity_picture"),
    std::function<void(esphome::StringRef)>(
      [ctx, entity_id, generation](esphome::StringRef picture) {
        if (!image_card_context_current(ctx, entity_id, generation)) return;
        ctx->camera_refresh_pending = false;
        image_card_handle_picture(ctx, picture);
      })
  );
  if (!requested) {
    ctx->camera_refresh_pending = false;
    image_card_log_diagnostics(ctx, "camera-action-picture-request-failed");
  }
}

inline void image_card_refresh_camera_attributes(ImageCardCtx *ctx) {
  if (!ctx || !ctx->active || ctx->media_artwork || ctx->entity_id.empty() ||
      ctx->camera_refresh_pending || image_card_pipeline_suspended()) {
    return;
  }
  ctx->camera_refresh_pending = true;
  if (!ctx->media_artwork) ctx->explicit_picture_refresh = true;
  const std::string entity_id = ctx->entity_id;
  const uint32_t generation = ha_subscription_generation();
  bool requested = ha_read_retained_attribute(
    entity_id,
    std::string("access_token"),
    std::function<void(esphome::StringRef)>(
      [ctx, entity_id, generation](esphome::StringRef token_ref) {
        if (!image_card_context_current(ctx, entity_id, generation)) return;
        std::string token = string_ref_limited(token_ref, 512);
        if (image_card_valid_access_token(token)) {
          ctx->access_token = token;
        } else {
          ctx->access_token.clear();
        }
        image_card_request_camera_picture_attribute(ctx);
      })
  );
  if (!requested) image_card_request_camera_picture_attribute(ctx);
}

inline void refresh_visible_camera_cards() {
  if (espcontrol::pooled_application_selected()) {
    if (auto* scene = espcontrol::application_scene_navigation()) scene->refresh_images(false);
    return;
  }
  if (!ha_api_connected()) return;
  if (image_card_pipeline_suspended()) return;
  ImageCardCtx *contexts = image_card_contexts();
  for (int i = 0; i < IMAGE_CARD_MAX_CONTEXTS; i++) {
    ImageCardCtx *ctx = &contexts[i];
    if (!image_card_context_on_active_screen(ctx)) continue;
    image_card_refresh_camera_attributes(ctx);
  }
}

// Re-entering a subpage after the S3 camera screensaver suspended the image
// pipeline must explicitly rebuild any image or media-artwork card that was
// hidden while the dashboard was handed back to the camera.
inline void refresh_visible_image_cards() {
  if (espcontrol::pooled_application_selected()) {
    if (auto* scene = espcontrol::application_scene_navigation()) scene->refresh_images(true);
    return;
  }
  if (!ha_api_connected() || image_card_pipeline_suspended()) return;
  ImageCardCtx *contexts = image_card_contexts();
  const uint32_t now = esphome::millis();
  for (int i = 0; i < IMAGE_CARD_MAX_CONTEXTS; i++) {
    ImageCardCtx *ctx = &contexts[i];
    if (!image_card_context_visible_on_active_screen(ctx)) continue;
    if (!ctx->image_ready) {
      ctx->retry_deadline_ms = now + IMAGE_CARD_STARTUP_RETRY_MS;
      image_card_set_loading_state(ctx, "Loading", true);
    }
    ctx->next_picture_retry_ms = 0;
    ctx->next_download_retry_ms = 0;
    if (!ctx->media_artwork) image_card_refresh_entity_state(ctx);
    image_card_refresh_current_picture(ctx);
  }
}

inline void refresh_image_cards() {
  if (espcontrol::pooled_application_selected()) {
    if (auto* scene = espcontrol::application_scene_navigation()) scene->refresh_images(true);
    return;
  }
  if (!ha_api_connected()) return;
  if (image_card_pipeline_suspended()) return;
  ImageCardCtx *contexts = image_card_contexts();
  uint32_t now = esphome::millis();
  for (int i = 0; i < IMAGE_CARD_MAX_CONTEXTS; i++) {
    ImageCardCtx *ctx = &contexts[i];
    if (!ctx->active) continue;
    if (!ctx->image_ready) {
      ctx->retry_deadline_ms = now + IMAGE_CARD_STARTUP_RETRY_MS;
      image_card_set_loading_state(ctx, "Loading", true);
    }
    ctx->next_picture_retry_ms = 0;
    image_card_refresh_current_picture(ctx);
  }
}

inline void image_card_begin_refresh_schedule(ImageCardCtx *ctx) {
  ctx->refresh_schedule.begin(esphome::millis(), false);
  if (ctx->image_ready && ctx->last_download_completed_ms != 0)
    ctx->refresh_schedule.finished(ctx->last_download_completed_ms, true);
}

inline void image_card_refresh_due(std::function<bool()> page_visible = nullptr) {
  // The selected scene pumps its own bounded visible-image policies.
  if (espcontrol::pooled_application_selected()) return;
  if (page_visible) image_card_page_visible() = page_visible;
  card_background_refresh_due();
  ImageCardCtx *contexts = image_card_contexts();
  uint32_t now = esphome::millis();
  for (int i = 0; i < IMAGE_CARD_MAX_CONTEXTS; i++) {
    ImageCardCtx *ctx = &contexts[i];
    if (!ctx->active) continue;
    const bool connected = ha_api_state_connected();
    const bool visible = image_card_context_on_active_screen(ctx);
    const bool visible_modal = image_card_modal_active_for(ctx) && visible;
    // Subpages retain their picture when inactive. A still whose playback data
    // was discarded must reacquire the source even when HA's revision is unchanged.
    // The image owns slot eligibility; this shared path also covers Media Cover Art.
    if (connected && image_card_context_visible_on_active_screen(ctx) && ctx->image_ready && !ctx->download_active &&
        ctx->next_download_retry_ms == 0 && !ctx->camera_entity_unavailable &&
        ctx->image && ctx->image->animation_needs_reload()) {
      image_card_request_source_url(ctx);
    }
    const bool activity = ctx->refresh_schedule.mode == espcontrol::camera::RefreshMode::ACTIVITY;
    const bool periodic = ctx->refresh_schedule.mode == espcontrol::camera::RefreshMode::PERIODIC;
    const bool schedule_visible = visible_modal || ((activity || periodic) && visible);
    if (ctx->refresh_schedule.open && !schedule_visible) {
      // A hidden tile must not cancel another camera's expanded request.
      if (image_card_modal_active_for(ctx)) {
        image_card_cancel_modal_request_timer();
        if (image_card_has_separate_modal_image(ctx)) ctx->modal_image->cancel_update();
      }
      image_card_cancel_scheduled_tile_request(ctx);
      ctx->refresh_schedule.close();
    }
    if ((activity || periodic) && visible && !ctx->refresh_schedule.open)
      image_card_begin_refresh_schedule(ctx); // Hidden events never replay on return.
    if (schedule_visible && ctx->refresh_schedule.due(now, connected) && !ctx->source_url.empty()) {
      if (visible_modal) image_card_queue_modal_source_request(ctx);
      else if (!ctx->download_active && ctx->next_download_retry_ms == 0) {
        ctx->scheduled_tile_request = true;
        image_card_request_source_url(ctx);
      }
    }
    if (connected && ctx->entity_id.rfind("image.", 0) == 0 && !ctx->source_url.empty()) {
      if (visible_modal && ctx->revision.modal_dirty() && !ctx->refresh_schedule.in_flight &&
          (ctx->revision_retry_ms == 0 || static_cast<int32_t>(now - ctx->revision_retry_ms) >= 0)) {
        image_card_queue_modal_source_request(ctx);
      } else if (!image_card_modal_active_for(ctx) && ctx->revision.tile_dirty() &&
                 !ctx->download_active && ctx->next_download_retry_ms == 0) {
        image_card_request_source_url(ctx);
      }
    }
    if (!ctx->camera_entity_unavailable && ctx->camera_download_errors == 0 &&
        esphome::artwork_image::image_pipeline_completion_needs_recovery(
          ctx->image_ready, ctx->image && ctx->image->has_image(),
          ctx->image && ctx->image->get_url() == ctx->url)) {
      image_card_apply_downloaded(ctx);
    }
    if (ctx->next_picture_retry_ms != 0 &&
        (int32_t)(now - ctx->next_picture_retry_ms) >= 0) {
      ctx->next_picture_retry_ms = 0;
      image_card_request_current_picture(ctx);
    }
    if (ctx->next_download_retry_ms != 0 &&
        (int32_t)(now - ctx->next_download_retry_ms) >= 0) {
      if (image_card_modal_active_for(ctx) && ctx->camera_download_errors != 0) {
        // Leave the failed retry deadline in place until the delayed modal
        // request actually starts. If the modal closes during that delay, the
        // normal tile request path can still retry the camera.
        if (!image_card_modal_ui().request_timer &&
            !image_card_queue_modal_source_request(ctx)) {
          ctx->next_download_retry_ms = now + IMAGE_CARD_RETRY_INTERVAL_MS;
        }
      } else {
        ctx->next_download_retry_ms = 0;
        image_card_request_source_url(ctx);
      }
    }
  }
}

// The ESP32-S3 releases dashboard image memory while its camera screensaver owns the display.
inline void image_card_suspend_pipeline() {
  if (espcontrol::pooled_application_selected()) {
    if (auto *scene = espcontrol::application_scene_navigation())
      scene->display_takeover();
    return;
  }
  if (!image_card_constrained_memory_profile()) return;
  if (image_card_pipeline_suspended()) return;
  image_card_pipeline_suspended_state() = true;

  if (control_modal_active().kind == ControlModalKind::IMAGE_CARD) image_card_hide_modal();
  image_card_cancel_modal_request_timer();

  ImageCardCtx *contexts = image_card_contexts();
  esphome::artwork_image::ArtworkImage *shared_modal_image = nullptr;
  for (int i = 0; i < IMAGE_CARD_MAX_CONTEXTS; i++) {
    ImageCardCtx *ctx = &contexts[i];
    if (!shared_modal_image && image_card_has_separate_modal_image(ctx)) shared_modal_image = ctx->modal_image;
    if (ctx->image) {
      ctx->image->cancel_update();
      image_card_clear_widget_source(ctx->widget);
      ctx->image->release();
    }
    image_card_release_download_slot(ctx);
    ctx->image_ready = false;
    ctx->requested_once = false;
    ctx->url.clear();
    ctx->modal_url.clear();
    ctx->modal_source_url.clear();
    ctx->retry_deadline_ms = 0;
    ctx->next_picture_retry_ms = 0;
    ctx->next_download_retry_ms = 0;
    ctx->last_download_completed_ms = 0;
    ctx->access_token.clear();
    ctx->access_token_request_pending = false;
    ctx->access_token_request_started_ms = 0;
    ctx->camera_refresh_pending = false;
    ctx->startup_download_errors = 0;
    ctx->pending_fallback_picture.clear();
    ctx->media_artwork_refresh.reset();
    ctx->media_artwork_trigger.reset();
    ctx->media_artwork_retry_mask = 0;
    ctx->media_artwork_timeout_retries = 0;
    ctx->media_artwork_refresh_forced = false;
    if (ctx->modal_cleanup_timer) { lv_timer_del(ctx->modal_cleanup_timer); ctx->modal_cleanup_timer = nullptr; }
    if (ctx->media_artwork_trigger_timer) { lv_timer_del(ctx->media_artwork_trigger_timer); ctx->media_artwork_trigger_timer = nullptr; }
    if (ctx->media_artwork_timer) { lv_timer_del(ctx->media_artwork_timer); ctx->media_artwork_timer = nullptr; }
    ctx->active = false;
  }
  if (shared_modal_image) { shared_modal_image->cancel_update(); shared_modal_image->release(); }
  image_card_cancel_modal_cache_expiry();
  image_card_modal_cache() = ImageCardModalCache{};
  ESP_LOGI("image_card", "Suspended dashboard image pipeline for camera screensaver");
}

inline void image_card_resume_pipeline() {
  if (espcontrol::pooled_application_selected())
    return;
  if (!image_card_pipeline_suspended()) return;
  image_card_pipeline_suspended_state() = false;
  ImageCardCtx *contexts = image_card_contexts();
  const uint32_t now = esphome::millis();
  int reload_count = 0;
  for (int i = 0; i < IMAGE_CARD_MAX_CONTEXTS; i++) {
    ImageCardCtx *ctx = &contexts[i];
    if (!ctx->widget) continue;
    ctx->active = true;
    if (!image_card_context_visible_on_active_screen(ctx)) continue;
    ctx->retry_deadline_ms = now + IMAGE_CARD_STARTUP_RETRY_MS;
    ctx->next_picture_retry_ms = 0;
    ctx->next_download_retry_ms = 0;
    if (!ctx->media_artwork) {
      image_card_refresh_entity_state(ctx);
      image_card_hide(ctx);
      image_card_set_loading_state(ctx, "Loading", true);
    }
    image_card_refresh_current_picture(ctx);
    reload_count++;
  }
  ESP_LOGI("image_card", "Resumed dashboard image pipeline; reloading %d visible card(s)", reload_count);
}

inline void image_card_handle_activity_state(ImageCardCtx *ctx, const std::string &value,
                                             bool binary, uint32_t connection) {
  const bool activated = ctx->activity_trigger.observe(value, binary, connection);
  if (!activated || !image_card_context_on_active_screen(ctx)) return;
  if (!ctx->refresh_schedule.open) image_card_begin_refresh_schedule(ctx);
  ctx->refresh_schedule.activate(esphome::millis());
}

inline void image_card_refresh_theme(uint32_t fit_background_color) {
  if (espcontrol::pooled_application_selected()) {
    if (auto* scene = espcontrol::application_scene_navigation()) scene->refresh_content();
    return;
  }
  ImageCardCtx *contexts = image_card_contexts();
  for (int i = 0; i < IMAGE_CARD_MAX_CONTEXTS; ++i) {
    ImageCardCtx *ctx = &contexts[i];
    if (!ctx->active || ctx->media_artwork || !ctx->modal_fit || !ctx->image ||
        ctx->fit_background_color == fit_background_color) continue;
    ctx->fit_background_color = fit_background_color;
    ctx->image->set_fit_background_color(fit_background_color);
    if (ctx->btn) lv_obj_set_style_bg_color(ctx->btn, lv_color_hex(fit_background_color), LV_PART_MAIN);
    if (ctx->widget) lv_obj_invalidate(ctx->widget);
    if (image_card_modal_active_for(ctx)) {
      if (image_card_has_separate_modal_image(ctx))
        ctx->modal_image->set_fit_background_color(fit_background_color);
      if (image_card_modal_ui().image_widget) lv_obj_invalidate(image_card_modal_ui().image_widget);
    }
  }
  // The expanded decoder is shared and can retain an image from an inactive
  // subpage. Update that cache as well so reopening it uses the new palette.
  ImageCardModalCache &cache = image_card_modal_cache();
  if (cache.ready && cache.modal_fit && cache.image) {
    cache.image->set_fit_background_color(fit_background_color);
    cache.fit_background_color = fit_background_color;
  }
}

inline bool image_card_bind_runtime(BtnSlot &s, const ParsedCfg &p,
                                    const GridConfig &cfg,
                                    uint32_t fit_background_color,
                                    bool bind_click_handler = false) {
  lv_obj_t *widget = s.sensor_container
    ? static_cast<lv_obj_t *>(lv_obj_get_user_data(s.sensor_container))
    : nullptr;
  lv_obj_t *loading = image_card_loading_widget(widget);
  if (p.entity.empty()) {
    image_card_set_loading_state(loading, "Configure");
    return true;
  }
  if (!image_card_entity_supported(p.entity)) {
    ESP_LOGW("image_card", "Image card only supports camera and image entities: %s", p.entity.c_str());
    image_card_set_loading_state(loading, "Unavailable");
    return true;
  }
  image_card_configure_icon(s, p);
  image_card_configure_label(s, p);
  ImageCardCtx *ctx = acquire_image_card_context(cfg, p.entity);
  if (!ctx) {
    ESP_LOGW("image_card", "No image card downloader available for %s", p.entity.c_str());
    image_card_set_loading_state(loading, "Too many");
    return true;
  }
  ctx->widget = widget;
  ctx->btn = s.btn;
  ctx->loading_widget = loading;
  ctx->loading_label = image_card_loading_label(loading);
  ctx->icon_font = image_card_icon_font_for_slot(s);
  ctx->label_font = image_card_label_font_for_slot(s);
  image_card_apply_loading_fonts(loading, ctx->icon_font, ctx->label_font);
  ctx->entity_id = p.entity;
  ctx->camera_name = p.label.empty() ? p.entity : p.label;
  if (p.label.empty()) {
    const uint32_t generation = ha_subscription_generation();
    const std::string entity_id = p.entity;
    ha_subscribe_attribute(entity_id, std::string("friendly_name"),
      std::function<void(esphome::StringRef)>([ctx, entity_id, generation](esphome::StringRef name) {
        if (!image_card_context_current(ctx, entity_id, generation)) return;
        const std::string friendly_name = string_ref_limited(name, HA_FRIENDLY_NAME_MAX_LEN);
        ctx->camera_name = friendly_name.empty() ? entity_id : friendly_name;
        if (image_card_modal_active_for(ctx)) set_clock_bar_modal_label(ctx->camera_name);
      }));
  }
  ctx->base_url = cfg.home_assistant_base_url ? cfg.home_assistant_base_url() : "";
  ctx->base_url_provider = cfg.home_assistant_base_url;
  ctx->begin_display_takeover = cfg.begin_display_takeover;
  ctx->end_display_takeover = cfg.end_display_takeover;
  ctx->modal_fit = image_card_modal_fit_enabled(p);
  ctx->fit_background_color = fit_background_color & 0xFFFFFF;
  ctx->refresh_schedule = {};
  ctx->scheduled_tile_request = false;
  ctx->activity_trigger = {};
  ctx->refresh_trigger_entity.clear();
  if (p.entity.rfind("camera.", 0) == 0) {
    ctx->refresh_schedule.mode = espcontrol::camera::refresh_mode(
        cfg_option_value(p.options, "image_modal_refresh_mode"));
    ctx->refresh_schedule.interval_ms = espcontrol::camera::refresh_interval_ms(
        cfg_option_value(p.options, "image_modal_refresh_interval"));
    ctx->refresh_trigger_entity = cfg_option_value(p.options, "image_modal_refresh_trigger");
    if (ctx->refresh_schedule.mode == espcontrol::camera::RefreshMode::ACTIVITY &&
        !espcontrol::camera::valid_trigger(ctx->refresh_trigger_entity)) {
      ctx->refresh_schedule.mode = espcontrol::camera::RefreshMode::OFF;
    }
  }
  ctx->media_artwork = false;
  ctx->media_artwork_suppressed = false;
  ctx->media_artwork_refresh_forced = false;
  ctx->media_artwork_refresh.reset();
  ctx->media_overlay = nullptr;
  ctx->pending_fallback_picture.clear();
  ctx->media_artwork_retry_mask = 0;
  ctx->media_artwork_timeout_retries = 0;
  ctx->diagnostics_enabled = cfg.image_card_diagnostics;
  ctx->retry_deadline_ms = esphome::millis() + IMAGE_CARD_STARTUP_RETRY_MS;
  ctx->width_compensation_percent = cfg.width_compensation_percent;
  ctx->media_artwork_width_compensation_percent = 100;
  ctx->show_label = image_card_label_enabled(p);
  image_card_log_diagnostics(ctx, "bind-card");
  int cached_target_width = ctx->image->get_fixed_width();
  int cached_target_height = ctx->image->get_fixed_height();
  const auto cached_resize_mode = ctx->image->get_resize_mode();
  const uint32_t cached_fit_background_color = ctx->image->get_fit_background_color();
  image_card_apply_context_widget_geometry(ctx);
  if (image_card_reset_cached_tile_if_changed(
        ctx, cached_target_width, cached_target_height, cached_resize_mode,
        cached_fit_background_color)) {
    image_card_log_diagnostics(ctx, "cached-tile-resize-refresh");
  }
  if (ctx->image_ready) {
    image_card_hide_loading(ctx);
    image_card_set_widget_source(ctx->widget, ctx->image);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ctx->widget, false);
    lv_obj_move_background(ctx->widget);
  } else {
    image_card_set_loading_state(ctx, "Loading", true);
  }
  lv_obj_set_user_data(s.btn, ctx);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(s.btn, true);
  if (bind_click_handler) {
    bind_navigation_button_action(s.btn, [](lv_event_t *e) {
      ImageCardCtx *ctx = static_cast<ImageCardCtx *>(lv_event_get_user_data(e));
      image_card_open_modal(ctx);
    }, ctx);
  }

  const std::string image_card_entity_id = p.entity;
  const uint32_t image_card_generation = ha_subscription_generation();
  ha_subscribe_attribute(
    image_card_entity_id,
    std::string("entity_picture"),
    std::function<void(esphome::StringRef)>(
      [ctx, image_card_entity_id, image_card_generation](esphome::StringRef picture) {
        if (!image_card_context_current(ctx, image_card_entity_id, image_card_generation)) return;
        image_card_handle_picture(ctx, picture);
      }),
    HA_SUBSCRIPTION_SCOPE_DEFAULT,
    true
  );
  subscribe_image_card_access_token(ctx, image_card_entity_id);
  subscribe_image_card_entity_state(ctx, p.entity);
  if (ctx->refresh_schedule.mode == espcontrol::camera::RefreshMode::ACTIVITY) {
    HaCallbackOwnerScope trigger_owner(ctx);
    const std::string trigger_entity = ctx->refresh_trigger_entity;
    ha_subscribe_state(trigger_entity, [ctx, image_card_entity_id, image_card_generation, trigger_entity](esphome::StringRef value) {
      if (!image_card_context_current(ctx, image_card_entity_id, image_card_generation) ||
          ctx->refresh_trigger_entity != trigger_entity) return;
      image_card_handle_activity_state(ctx, string_ref_limited(value, 80),
          trigger_entity.rfind("binary_sensor.", 0) == 0,
          ha_read_coordinator().connection_generation());
    });
  }
  image_card_request_picture(ctx);
  return true;
}
