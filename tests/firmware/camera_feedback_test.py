#!/usr/bin/env python3
"""Exercise production camera cache/availability callbacks with host UI doubles."""
from pathlib import Path
import re
import os,shlex
import subprocess
import sys
import tempfile
import textwrap

root = Path(__file__).resolve().parents[2]
header = (root / 'components/espcontrol/button_grid_image.h').read_text()

def definition(name):
    matches = re.findall(rf'^inline [^\n]*\b{name}\([^;]*?\{{\n.*?^\}}', header, re.M | re.S)
    assert len(matches) == 1, name
    return matches[0]

picture_handler = definition('image_card_handle_picture')
assert re.search(
    r'ha_read_retained_attribute\(\s*entity_id,\s*std::string\("access_token"\),'
    r'.*?\n\s*\}\),\s*ctx\s*\);',
    picture_handler,
    re.S,
), 'picture retry access-token reads must be coalesced per card owner'

source = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <functional>
#include <string>
#include "page_scene_selection.h"
#include "camera_refresh_policy.h"
#include "image_pipeline_policy.h"
uint32_t now_ms = 0;
namespace esphome {
uint32_t millis() { return now_ms; }
using StringRef = std::string;
namespace artwork_image {
struct ArtworkImage {
 bool available = true; int released = 0, cancelled = 0;
 bool animation_needs_reload() const { return false; }
 uint32_t fit_background_color = 0;
 void set_fit_background_color(uint32_t color) { fit_background_color = color; }
 bool has_image() { return available; }
 int get_width() { return 320; } int get_height() { return 240; }
 void release() { available = false; ++released; }
 void cancel_update() { ++cancelled; }
};
}
}
namespace espcontrol { enum class DisplayTakeoverKind { INTERACTIVE }; }
using Image = esphome::artwork_image::ArtworkImage;
struct Timer { void *data; uint32_t delay; };
using lv_timer_t = Timer;
struct Widget { bool hidden = false; uint32_t background = 0; int invalidations = 0; };
struct Resettable { void reset() {} };
struct ImageCardCtx {
 bool active = true, media_artwork = false, image_ready = true;
 bool camera_entity_unavailable = false, download_active = false, modal_fit = false;
 uint32_t fit_background_color = 0;
 bool diagnostics_enabled = false; uint32_t last_modal_request_started_ms = 0;
 uint8_t camera_download_errors = 0, startup_download_errors = 0;
 uint32_t camera_retry_after_ms = 0, next_download_retry_ms = 0;
 uint32_t access_token_request_started_ms = 0;
 uint32_t next_picture_retry_ms = 0, last_download_completed_ms = 0;
 Image *image = nullptr, *modal_image = nullptr;
 Widget *widget = nullptr, *btn = nullptr;
 std::string entity_id = "camera.front", source_url = "snapshot", url = "snapshot";
 std::string modal_url = "snapshot", modal_source_url = "snapshot";
 std::function<void(espcontrol::DisplayTakeoverKind)> end_display_takeover;
 bool requested_once = false, access_token_request_pending = false, camera_refresh_pending = false;
 bool scheduled_tile_request = false;
 bool media_artwork_refresh_forced = false;
 uint32_t retry_deadline_ms = 0, media_artwork_retry_mask = 0, media_artwork_timeout_retries = 0;
 uint32_t revision_retry_ms = 0;
 espcontrol::camera::RefreshSchedule refresh_schedule;
 espcontrol::camera::ActivityTrigger activity_trigger;
 espcontrol::camera::ImageRevision revision;
 std::string refresh_trigger_entity;
 std::string access_token, pending_fallback_picture;
 Resettable media_artwork_refresh, media_artwork_trigger;
 Timer *modal_cleanup_timer = nullptr, *media_artwork_trigger_timer = nullptr, *media_artwork_timer = nullptr;
};
struct ImageCardModalUi {
 ImageCardCtx *active = nullptr; Widget *image_widget = nullptr, *overlay = nullptr;
 Widget *panel = nullptr, *back_btn = nullptr;
 Timer *request_timer = nullptr;
};
struct ImageCardModalCache {
 Image *image = nullptr; std::string entity_id, source_url;
 uint32_t cached_at_ms = 0; bool modal_fit = false; Timer *expiry_timer = nullptr; bool ready = false;
 uint32_t fit_background_color = 0;
};
ImageCardModalUi ui;
ImageCardModalCache cache;
ImageCardCtx contexts[1];
ImageCardCtx *image_card_contexts() { return contexts; }
ImageCardModalUi &image_card_modal_ui() { return ui; }
ImageCardModalCache &image_card_modal_cache() { return cache; }
void image_card_schedule_modal_cache_expiry(Image *);
bool constrained = true;
bool image_card_constrained_memory_profile() { return constrained; }
bool suspended = false;
bool &image_card_pipeline_suspended_state() { return suspended; }
bool image_card_pipeline_suspended() { return suspended; }
bool ha_api_connected() { return true; }
bool ha_api_state_connected() { return true; }
bool image_card_context_visible_on_active_screen(ImageCardCtx *) { return true; }
bool image_card_context_on_active_screen(ImageCardCtx *ctx) {
 return image_card_context_visible_on_active_screen(ctx);
}
std::function<bool()> &image_card_page_visible() { static std::function<bool()> page; return page; }
bool image_card_modal_active_for(ImageCardCtx *ctx) { return ui.active == ctx; }
std::string tile_status, modal_status;
int cleared = 0, pictures = 0, tile_requests = 0, modal_requests = 0, recovered = 0;
int retained_state_reads = 0;
std::string retained_state = "idle";
void image_card_hide(ImageCardCtx *ctx) { if (ctx->widget) ctx->widget->hidden = true; }
void image_card_set_loading_state(ImageCardCtx *, const char *s, bool) { tile_status = s; }
void image_card_show_modal_loading(ImageCardCtx *, const char *s) { modal_status = s; }
void image_card_clear_widget_source(Widget *) { ++cleared; }
void image_card_hide_loading(ImageCardCtx *) { tile_status.clear(); }
void image_card_release_download_slot(ImageCardCtx *c) { c->download_active = false; }
void image_card_log_diagnostics(ImageCardCtx *, const char *) {}
void image_card_cancel_modal_request_timer() {}
enum class ControlModalKind { NONE, IMAGE_CARD };
struct Modal { ControlModalKind kind = ControlModalKind::NONE; } active_modal;
Modal &control_modal_active() { return active_modal; }
void control_modal_delete_overlay(ControlModalKind, Widget *) {}
void image_card_schedule_modal_cleanup(ImageCardCtx *) {}
void *lv_timer_get_user_data(Timer *t) { return t->data; }
void lv_timer_del(Timer *t) { delete t; }
Timer *lv_timer_create(void (*)(Timer *), uint32_t delay, void *data) {
 return new Timer{data, delay};
}
constexpr uint32_t IMAGE_CARD_CONSTRAINED_MODAL_CACHE_TTL_MS = 15000;
constexpr uint32_t IMAGE_CARD_RETRY_INTERVAL_MS = 2000;
constexpr uint32_t IMAGE_CARD_STARTUP_RETRY_MS = 30000;
constexpr uint32_t IMAGE_CARD_ATTRIBUTE_REQUEST_TIMEOUT_MS = 10000;
constexpr uint32_t IMAGE_CARD_MODAL_REFRESH_DELAY_MS = 1000;
constexpr int LV_OBJ_FLAG_HIDDEN = 1;
bool lv_obj_has_flag(Widget *w, int) { return w->hidden; }
void lv_obj_move_background(Widget *) {}
void lv_obj_move_foreground(Widget *) {}
constexpr int LV_PART_MAIN = 0;
uint32_t lv_color_hex(uint32_t color) { return color; }
void lv_obj_set_style_bg_color(Widget *w, uint32_t color, int) { w->background = color; }
void lv_obj_invalidate(Widget *w) { ++w->invalidations; }
void image_card_set_widget_source(Widget *, Image *) {}
void image_card_hide_modal_loading(ImageCardCtx *) { modal_status.clear(); }
bool image_card_has_separate_modal_image(ImageCardCtx *ctx) { return ctx->modal_image != ctx->image; }
bool image_card_apply_modal_geometry(ImageCardCtx *, Image *) { return true; }
void notify_dashboard_content_changed() {}
constexpr uint32_t IMAGE_CARD_STARTUP_DOWNLOAD_RETRIES = 10;
constexpr int IMAGE_CARD_MAX_CONTEXTS = 1;
constexpr uint32_t HA_SUBSCRIPTION_SCOPE_DEFAULT = 1;
uint32_t ha_subscription_generation() { return 1; }
bool image_card_context_current(ImageCardCtx *, const std::string &, uint32_t) { return true; }
std::string string_ref_limited(const std::string &v, size_t n) { return v.substr(0,n); }
std::function<void(std::string)> state_callback;
void ha_subscribe_state(const std::string &, std::function<void(std::string)> cb,
                        uint32_t = HA_SUBSCRIPTION_SCOPE_DEFAULT, bool = false) {
 state_callback = cb;
}
bool ha_read_retained_state(const std::string &, std::function<void(std::string)> cb,
                            void * = nullptr) {
 ++retained_state_reads;
 cb(retained_state);
 return true;
}
void card_background_refresh_due() {}
void image_card_request_picture(ImageCardCtx *) { ++pictures; }
void image_card_request_current_picture(ImageCardCtx *) { ++pictures; }
void image_card_refresh_current_picture(ImageCardCtx *) { ++pictures; }
void image_card_request_source_url(ImageCardCtx *) { ++tile_requests; }
bool image_card_queue_modal_source_request(ImageCardCtx *) { ++modal_requests; return true; }
void image_card_cancel_scheduled_tile_request(ImageCardCtx *ctx) {
 ctx->scheduled_tile_request = false;
 ctx->refresh_schedule.in_flight = false;
}
void image_card_begin_refresh_schedule(ImageCardCtx *ctx) {
 ctx->refresh_schedule.begin(now_ms, false);
}
void image_card_apply_downloaded(ImageCardCtx *) { ++recovered; }
template<typename... T> void consume_log(T&&...) {}
#define ESP_LOGI(...) consume_log(__VA_ARGS__)
#define ESP_LOGW(...) consume_log(__VA_ARGS__)
'''
# Use unchanged production definitions, rather than reproducing their logic.
for name in ('image_card_startup_retry_active', 'image_card_schedule_picture_retry',
             'image_card_access_token_request_expired', 'image_card_show_camera_unavailable',
             'image_card_wait_for_picture',
             'image_card_modal_cache_expired', 'image_card_cancel_modal_cache_expiry',
             'image_card_release_modal_cache', 'image_card_modal_cache_expiry_timer_cb',
             'image_card_schedule_modal_cache_expiry',
             'image_card_camera_retry_blocked', 'image_card_camera_download_failed',
             'image_card_finish_scheduled_tile_request', 'image_card_handle_download_error',
             'image_card_modal_has_tile_fallback',
             'image_card_modal_cache_matches', 'image_card_modal_needs_open_refresh',
             'image_card_apply_entity_state', 'subscribe_image_card_entity_state',
             'image_card_refresh_entity_state',
             'image_card_hide_modal', 'image_card_apply_modal_downloaded',
             'image_card_refresh_theme'):
    source += definition(name) + '\n'
# The polling callback checks get_url as well as availability.
source = source.replace('bool has_image() {', 'std::string get_url() { return "snapshot"; }\n bool has_image() {')
source = '#include "page_scene_selection.h"\n' + source
source += definition('image_card_refresh_due')
source += definition('refresh_visible_image_cards')
source += 'inline void image_card_refresh_camera_attributes(ImageCardCtx*) { ++pictures; }\n'
source += definition('refresh_visible_camera_cards')
source += definition('refresh_image_cards')
source += 'struct Navigation final : espcontrol::ApplicationSceneNavigation {\n int paints=0, forecasts=0, units=0, image_calls=0; bool all=false;\n void refresh_images(bool value) override {++image_calls;all=value;}\n void refresh_content() override {++paints;}\n void refresh_weather_forecasts() override {++forecasts;}\n void refresh_temperature_unit(bool fahrenheit) override {assert(fahrenheit);++units;}\n bool navigation_ready() const override { return true; }\n bool grid_configured() const override { return true; }\n int subpage_slot() const override { return 0; }\n std::string_view subpage_label() const override { return {}; }\n bool critical_active() const override { return false; }\n bool can_open_modal(std::string_view) const override { return true; }\n bool open_modal(std::string_view) override { return true; }\n bool can_open_subpage(std::string_view) const override { return true; }\n bool open_subpage(std::string_view) override { return true; }\n bool close_subpage() override { return true; }\n bool navigate(std::string_view) override { return true; }\n bool home() override { return true; }\n void close_modal() override {}\n bool open_settings() override { return true; }\n void close_settings() override {}\n void display_takeover() override {}\n void refresh_chrome() override {}\n};\n'
source += definition('image_card_suspend_pipeline')
source += definition('image_card_resume_pipeline')
camera_yaml = (root / 'common/device/screen_camera_screensaver.yaml').read_text()
callback = re.search(
    r'std::function<void\(esphome::StringRef\)>\(\[entity, subscription_generation\]\(esphome::StringRef state\) \{.*?\}\)',
    camera_yaml, re.S)
assert callback, 'screensaver state callback'
preference_callback = re.search(
    r'std::function<void\(esphome::StringRef\)>\(\[entity, subscription_generation\]\(esphome::StringRef preference\) \{.*?\}\)',
    camera_yaml, re.S)
assert preference_callback, 'image crossfade preference callback'
speed_callback = re.search(
    r'std::function<void\(esphome::StringRef\)>\(\[entity, subscription_generation\]\(esphome::StringRef speed\) \{.*?\}\)',
    camera_yaml, re.S)
assert speed_callback, 'image crossfade speed callback'


source += r'''
struct Setting { std::string state = "camera.front"; } screensaver_camera_entity;
struct Script { int calls = 0; void execute() { ++calls; } };
Script camera_screensaver_show_unavailable, camera_screensaver_request_image, camera_screensaver_reset_photo;
Script camera_screensaver_render_slideshow_progress;
std::string camera_screensaver_slide_state, camera_screensaver_visible_slide;
Image *camera_screensaver_downloaded_image;
bool camera_screensaver_entity_unavailable = false;
bool camera_screensaver_request_pending = false, camera_screensaver_image_available = true;
#define id(x) x
auto screensaver_callback(std::string entity, uint32_t subscription_generation) {
  return ''' + callback[0] + r''';
}
bool camera_screensaver_crossfade = true;
auto crossfade_callback(std::string entity, uint32_t subscription_generation) {
  return ''' + preference_callback[0] + r''';
}
uint16_t camera_screensaver_crossfade_duration_ms = 1000;
auto crossfade_speed(std::string entity, uint32_t subscription_generation) {
  return ''' + speed_callback[0] + r''';
}
'''
error_callback = textwrap.dedent(camera_yaml.split('    on_error:\n      - lambda: |-\n', 1)[1]
                                 .split('\n      - if:', 1)[0])
source += r'''
namespace espcontrol { enum class DisplayMode { CAMERA }; }
struct CameraDisplay {
 bool active = true, current = true;
 bool target_mode_is(espcontrol::DisplayMode) { return active; }
 bool transition_is_current(uint32_t, espcontrol::DisplayMode) { return current; }
};
struct CameraApp { CameraDisplay state; CameraDisplay &display() { return state; } } espcontrol_app;
struct Retry { int delay_ms = -1; void execute(int delay) { delay_ms = delay; } } camera_screensaver_retry;
uint32_t camera_screensaver_transition_generation = 1;
bool camera_screensaver_use_sized_request = false;
void screensaver_download_error() {
''' + error_callback + '\n}\n'
source += r'''
void legacy_tests() {
 // Follow runtime palette changes on tiles, open expanded images, and a
 // retained modal cache. Crop and media artwork remain image-owned.
 for (bool fit : {false, true}) {
  for (bool media : {false, true}) {
   Image tile, expanded;
   Widget button, tile_widget, expanded_widget;
   auto &card = contexts[0]; card = {};
   card.image = &tile; card.modal_image = &expanded;
   card.btn = &button; card.widget = &tile_widget;
   card.modal_fit = fit; card.media_artwork = media;
   ui = {}; ui.active = &card; ui.image_widget = &expanded_widget;
   cache = {}; cache.image = &expanded;
   cache.ready = fit && !media; cache.modal_fit = fit;
   for (uint32_t color : {0x212121u, 0xffffffu, 0x212121u}) {
    image_card_refresh_theme(color);
    if (fit && !media) {
     assert(card.fit_background_color == color && tile.fit_background_color == color);
     assert(expanded.fit_background_color == color && cache.fit_background_color == color);
     assert(button.background == color && tile_widget.invalidations > 0);
     assert(expanded_widget.invalidations > 0);
    } else {
     assert(card.fit_background_color == 0 && tile.fit_background_color == 0);
     assert(expanded.fit_background_color == 0 && button.background == 0);
     assert(tile_widget.invalidations == 0 && expanded_widget.invalidations == 0);
    }
    const int invalidations = tile_widget.invalidations;
    image_card_refresh_theme(color);
    assert(tile_widget.invalidations == invalidations);
    assert(tile.released == 0 && expanded.released == 0);
    assert(tile.cancelled == 0 && expanded.cancelled == 0);
   }
   if (fit && !media) {
    card.active = false; ui.active = nullptr;
    image_card_refresh_theme(0xffffff);
    assert(expanded.fit_background_color == 0xffffff && cache.fit_background_color == 0xffffff);
    assert(tile.fit_background_color == 0x212121);
   }
  }
 }
 contexts[0] = {}; ui = {}; cache = {};
 // Pending camera cards leave the startup spinner after its grace period,
 // retry missing HA state, and preserve an already displayed image.
 ImageCardCtx waiting;
 Widget waiting_widget;
 waiting.widget = &waiting_widget;
 waiting.image_ready = false;
 waiting.retry_deadline_ms = 10000;
 now_ms = 0;
 image_card_wait_for_picture(&waiting);
 assert(tile_status == "Loading" && waiting.next_picture_retry_ms == 2000);
 assert(!waiting_widget.hidden);
 now_ms = 10000;
 image_card_wait_for_picture(&waiting);
 assert(tile_status == "Unavailable" && waiting.next_picture_retry_ms == 12000);
 assert(waiting_widget.hidden);
 waiting.image_ready = true;
 waiting_widget.hidden = false;
 image_card_wait_for_picture(&waiting);
 assert(tile_status.empty() && !waiting_widget.hidden);
 waiting.image_ready = false;
 waiting.camera_entity_unavailable = true;
 waiting.next_picture_retry_ms = 0;
 image_card_wait_for_picture(&waiting);
 assert(tile_status == "Unavailable" && waiting.next_picture_retry_ms == 0);
 waiting.access_token_request_pending = true;
 waiting.access_token_request_started_ms = now_ms;
 assert(!image_card_access_token_request_expired(&waiting, now_ms + 9999));
 assert(image_card_access_token_request_expired(&waiting, now_ms + 10000));

 // Original-image failures try a bounded snapshot on the next loop; bounded
 // failures retain backoff, and stale/inactive sessions cannot enable fallback.
 screensaver_download_error();
 assert(camera_screensaver_use_sized_request && camera_screensaver_retry.delay_ms == 1);
 screensaver_download_error();
 assert(camera_screensaver_retry.delay_ms == 10000);
 camera_screensaver_use_sized_request = false;
 espcontrol_app.state.current = false;
 screensaver_download_error();
 assert(!camera_screensaver_use_sized_request && camera_screensaver_retry.delay_ms == 10000);
 espcontrol_app.state.active = false;
 camera_screensaver_retry.delay_ms = -1;
 screensaver_download_error();
 assert(!camera_screensaver_use_sized_request && camera_screensaver_retry.delay_ms == -1);
 Image tile, modal; Widget widget;
 auto &ctx = contexts[0]; ctx.image = &tile; ctx.modal_image = &modal; ctx.widget = &widget;
 cache.image = &modal; cache.entity_id = ctx.entity_id; cache.source_url = ctx.source_url;
 cache.ready = true; cache.cached_at_ms = 1000;
 // A long viewing session still leaves a full 15 seconds after closing.
 now_ms = 60000; ui.active = &ctx;
 image_card_hide_modal();
 assert(cache.cached_at_ms == 60000);
 image_card_schedule_modal_cache_expiry(&modal);
 assert(cache.expiry_timer && cache.expiry_timer->delay == 15000);
 now_ms += 12900;
 assert(image_card_modal_cache_matches(&ctx));
 assert(!image_card_modal_needs_open_refresh(&ctx));
 ctx.modal_fit = true; assert(image_card_modal_needs_open_refresh(&ctx));
 ctx.modal_fit = false;
 ctx.fit_background_color = 0x304860;
 assert(!image_card_modal_cache_matches(&ctx));
 cache.fit_background_color = ctx.fit_background_color;
 assert(image_card_modal_cache_matches(&ctx));
 ctx.fit_background_color = cache.fit_background_color = 0;
 image_card_schedule_modal_cache_expiry(&modal);
 assert(cache.expiry_timer->delay == 2100);
 now_ms = 75000;
 assert(!image_card_modal_cache_matches(&ctx));
 image_card_modal_cache_expiry_timer_cb(cache.expiry_timer);
 assert(modal.released == 1 && !cache.ready);
 // A shared modal image remains alive while another card is using it when its
 // retention timer expires; the timer must be restarted until that modal closes.
 modal.available = true; modal.released = 0; cache.image = &modal; cache.ready = true;
 cache.entity_id = ctx.entity_id; cache.source_url = ctx.source_url;
 cache.cached_at_ms = 1000; now_ms = 2000; ui.active = &ctx;
 image_card_schedule_modal_cache_expiry(&modal);
 now_ms = 17000;
 image_card_modal_cache_expiry_timer_cb(cache.expiry_timer);
 assert(modal.released == 0 && cache.ready && cache.expiry_timer);
 assert(cache.cached_at_ms == now_ms);
 ui.active = nullptr;
 now_ms += 15000;
 image_card_modal_cache_expiry_timer_cb(cache.expiry_timer);
 assert(modal.released == 1 && !cache.ready);
 // Close near rollover, then reopen across rollover.
 modal.available = true; cache.image = &modal; cache.ready = true;
 cache.entity_id = ctx.entity_id; cache.source_url = ctx.source_url;
 now_ms = UINT32_MAX - 999; ui.active = &ctx; image_card_hide_modal();
 now_ms = 0; assert(image_card_modal_cache_matches(&ctx));
 ctx.source_url = "new"; assert(!image_card_modal_cache_matches(&ctx));
 ctx.source_url = "snapshot";
 constrained = false; now_ms = 60000; assert(image_card_modal_cache_matches(&ctx));
 assert(image_card_modal_needs_open_refresh(&ctx));
 constrained = true;
 // HTTP errors enter the same UI path regardless of status (including HA 401).
 ui.active = &ctx;
 for (uint32_t delay : {2000u, 4000u, 8000u, 16000u, 30000u, 30000u}) {
   image_card_handle_download_error(&ctx);
   assert(tile_status == "Unavailable" && modal_status == "Unavailable");
   assert(!cache.ready && !image_card_modal_has_tile_fallback(&ctx));
   assert(ctx.camera_retry_after_ms - now_ms == delay);
   ctx.next_download_retry_ms = 0; // A competing refresh must not erase backoff.
   assert(image_card_camera_retry_blocked(&ctx));
   assert(ctx.next_download_retry_ms == ctx.camera_retry_after_ms);
   now_ms += delay;
   assert(!image_card_camera_retry_blocked(&ctx));
 }
 image_card_refresh_due();
 assert(modal_requests == 1 && tile_requests == 0);
 assert(ctx.next_download_retry_ms == now_ms); // Keep retry alive until request starts.
 ctx.image_ready = false;
 image_card_refresh_due();
 assert(recovered == 0); // Never resurrect a failed transfer's old decoded frame.
 // A successful modal retry clears the warning and schedules tile recovery.
 image_card_apply_modal_downloaded(&ctx);
 assert(cache.ready && ctx.camera_download_errors == 0 && modal_status.empty());
 assert(ctx.next_download_retry_ms == now_ms + 1000);
 // Unavailable HA state cancels requests, waits, then restarts on recovery.
 subscribe_image_card_entity_state(&ctx, ctx.entity_id);
 const int tile_cancelled_before_unavailable = tile.cancelled;
 const int modal_cancelled_before_unavailable = modal.cancelled;
 state_callback("unavailable");
 assert(ctx.camera_entity_unavailable &&
        tile.cancelled == tile_cancelled_before_unavailable + 1 &&
        modal.cancelled == modal_cancelled_before_unavailable + 1);
 assert(image_card_camera_retry_blocked(&ctx));
 assert(ctx.next_download_retry_ms == 0 && pictures == 0);
 state_callback("idle");
 assert(!ctx.camera_entity_unavailable && ctx.camera_download_errors == 0);
 assert(!image_card_camera_retry_blocked(&ctx) && pictures == 1);
 // Resuming the shared image pipeline must revalidate retained availability.
 ctx.camera_entity_unavailable = true;
 ctx.active = true;
 image_card_refresh_entity_state(&ctx);
 assert(retained_state_reads == 1 && !ctx.camera_entity_unavailable);
 // A previously hidden subpage also recovers from retained HA state on entry.
 ctx.camera_entity_unavailable = true;
 refresh_visible_image_cards();
 assert(retained_state_reads == 2 && !ctx.camera_entity_unavailable);
 // P4 panels retain card images and credentials across camera screensaver entry.
 constrained = false;
 ctx.access_token = "p4-token";
 ctx.image_ready = true;
 const int releases_before_p4 = tile.released + modal.released;
 const int pictures_before_p4 = pictures;
 image_card_suspend_pipeline();
 image_card_resume_pipeline();
 assert(!suspended && ctx.active && ctx.image_ready);
 assert(ctx.access_token == "p4-token");
 assert(tile.released + modal.released == releases_before_p4);
 assert(pictures == pictures_before_p4 && retained_state_reads == 2);
 constrained = true;
 // Tokens may rotate while callbacks are suspended; never reuse the old token.
 ctx.access_token = "old-token";
 image_card_suspend_pipeline();
 assert(suspended && !ctx.active && ctx.access_token.empty());
 assert(!ctx.access_token_request_pending);
 // Visible cameras revalidate availability when the real resume path runs.
 ctx.camera_entity_unavailable = true;
 image_card_resume_pipeline();
 assert(!suspended && ctx.active && !ctx.camera_entity_unavailable);
 assert(retained_state_reads == 3);
 // An unavailable media player must not acquire the camera-only blocker on wake.
 ctx.media_artwork = true; ctx.entity_id = "media_player.lounge";
 image_card_suspend_pipeline();
 retained_state = "unavailable";
 const int pictures_before_media_resume = pictures;
 image_card_resume_pipeline();
 assert(ctx.active && !ctx.camera_entity_unavailable);
 assert(retained_state_reads == 3 && pictures > pictures_before_media_resume);
 retained_state = "playing";
 refresh_visible_image_cards();
 assert(!ctx.camera_entity_unavailable && pictures > pictures_before_media_resume + 1);
 // Media Cover Art keeps its separate existing retry behavior.
 ctx.media_artwork = true; ctx.image_ready = true; tile_status.clear();
 image_card_handle_download_error(&ctx);
 assert(ctx.camera_download_errors == 0 && tile_status.empty());
 // A definitive unavailable state discards the displayed frame, then recovers.
 camera_screensaver_downloaded_image = &tile;
 auto camera_state = screensaver_callback("camera.front", 1);
 for (const auto *status : {"unavailable", "unknown"}) {
   camera_screensaver_image_available = true;
   camera_screensaver_request_pending = true;
   const int cancelled = tile.cancelled;
   camera_state(status);
   assert(camera_screensaver_entity_unavailable && !camera_screensaver_image_available);
   assert(!camera_screensaver_request_pending && tile.cancelled == cancelled + 1);
 }
 assert(camera_screensaver_show_unavailable.calls == 2 && camera_screensaver_reset_photo.calls == 2);
 camera_state("idle");
 assert(!camera_screensaver_entity_unavailable && camera_screensaver_request_image.calls == 1);
 auto preference = crossfade_callback("camera.front", 1);
 preference("off"); assert(!camera_screensaver_crossfade);
 crossfade_callback("image.other", 1)("on");
 crossfade_callback("camera.front", 0)("on");
 assert(!camera_screensaver_crossfade);
 preference("on"); assert(camera_screensaver_crossfade);
 auto speed = crossfade_speed("camera.front", 1);
 speed("slow"); assert(camera_screensaver_crossfade_duration_ms == 2000);
 crossfade_speed("image.old", 1)("fast"); crossfade_speed("camera.front", 0)("fast");
 assert(camera_screensaver_crossfade_duration_ms == 2000);
 speed("fast"); assert(camera_screensaver_crossfade_duration_ms == 500);
 speed("medium"); assert(camera_screensaver_crossfade_duration_ms == 1000);
 speed("fast"); speed("unknown"); assert(camera_screensaver_crossfade_duration_ms == 1000);
 // Old subscriptions cannot hide the new entity's image or restart requests.
 screensaver_callback("camera.old", 1)("unavailable");
 screensaver_callback("camera.front", 0)("unavailable");
 assert(!camera_screensaver_entity_unavailable && camera_screensaver_show_unavailable.calls == 2);
}
'''

# Compile the complete actual platform bridge against a scheduling boundary.
platform = (root / 'components/espcontrol/page_native_device_platform.h').read_text()
start = platform.index('  void refresh_camera_metadata(std::string_view entity) override {')
brace = platform.index('{', start); end = brace + 1; depth = 1
while depth:
    depth += (platform[end] == '{') - (platform[end] == '}'); end += 1
method = platform[start:end].replace(' override', '')
scope = re.search(r'static constexpr uint32_t SUBSCRIPTION_SCOPE = [^;]+;',
                  (root / 'components/espcontrol/page_native_scene_state.h').read_text()).group()
source += r"""
#include <initializer_list>
static std::string metadata_entity;
static std::vector<std::string> metadata_attributes;
static uint32_t metadata_scope=0;
void ha_schedule_metadata_refresh(const std::string& entity,
                                 std::initializer_list<const char*> attributes,uint32_t scope) {
  metadata_entity=entity;metadata_scope=scope;metadata_attributes.clear();
  for(auto* attribute:attributes) metadata_attributes.emplace_back(attribute);
}
"""
source += 'struct PageNativeSceneState {' + scope + '};\nstruct MetadataBridge {' + method + '};\n'

source += r"""
void native_image_dispatch() {
  MetadataBridge bridge;bridge.refresh_camera_metadata("camera.front");
  assert(metadata_entity=="camera.front"&&metadata_scope==(1u<<4));
  assert((metadata_attributes==std::vector<std::string>{"access_token","entity_picture"}));
  Navigation scene;
  espcontrol::select_pooled_application();
  espcontrol::application_scene_navigation()=&scene;
  const auto old_pictures=pictures;
  int sampled_visibility=0;
  image_card_refresh_due([&](){++sampled_visibility;return true;});
  assert(!sampled_visibility&&pictures==old_pictures);
  refresh_image_cards();assert(scene.image_calls==1&&scene.all);
  refresh_visible_image_cards();assert(scene.image_calls==2&&scene.all);
  refresh_visible_camera_cards();assert(scene.image_calls==3&&!scene.all);
  image_card_refresh_theme(0xffffff);assert(scene.paints==1);
  assert(pictures==old_pictures);
  espcontrol::application_scene_navigation()=nullptr;
  // Allocation-failed startup never falls back into the retired image bank.
  refresh_image_cards();refresh_visible_image_cards();refresh_visible_camera_cards();
  image_card_refresh_theme(0xffffff);image_card_refresh_due();
  assert(pictures==old_pictures&&scene.image_calls==3&&scene.paints==1);
}
int main() {
#ifndef ESPCONTROL_DEVICE_UI_SLOT_COUNT
  legacy_tests();
#endif
  native_image_dispatch();
}
"""

with tempfile.TemporaryDirectory(prefix='camera-feedback-') as temp:
    cpp = Path(temp) / 'test.cpp'
    binary = Path(temp) / 'test'
    cpp.write_text(source)
    profiles = re.findall(r'^#(?:if|elif) defined\((ESPCONTROL_UI_PROFILE_[A-Z0-9_]+)\)',
                          (root / 'components/espcontrol/device_ui_limits_generated.h').read_text(), re.M)
    assert profiles
    for profile in [None, *profiles]:
        subprocess.run([*shlex.split(os.environ.get('CXX', sys.argv[1] if len(sys.argv) > 1 else 'c++')), '-std=c++17', "-include", str(Path(__file__).with_name("lvgl_flag_stubs.h")),
                        '-Wall', '-Wextra', '-Werror', '-I', str(root / 'components/artwork_image'),
                        '-I', str(root / 'components/espcontrol'),
                        *(['-D' + profile] if profile else []), str(cpp), '-o', str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
print('Camera cache lifecycle, availability, retry backoff and recovery passed.')
