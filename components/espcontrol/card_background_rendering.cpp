#include "button_grid.h"
#include "card_background_controller.h"
#include <cassert>
#include <memory>

namespace espcontrol::card_background {

constexpr int CARD_BACKGROUND_IMAGE_MAX_CONTEXTS = MAX_GRID_SLOTS;
constexpr int CARD_BACKGROUND_IMAGE_MAX_BINDINGS = MAX_GRID_SLOTS;
// A cache read completes inline. Bound each burst even on a fast panel,
// and yield sooner if one large flash read already used the time budget.
constexpr size_t CARD_BACKGROUND_BATCH_FRAMES = 4;
constexpr uint32_t CARD_BACKGROUND_BATCH_MS = 6;
constexpr uint8_t CARD_BACKGROUND_IMAGE_MAX_RETRIES = 3;
constexpr uint32_t CARD_BACKGROUND_IMAGE_RETRY_DELAY_MS = 750;

struct CardBackgroundImageCtx {
  esphome::artwork_image::ArtworkImage *image = nullptr;
  std::string url;
  bool callbacks_bound = false;
};

// Only the visible grid owns decoded frames. Cards with the same picture
// and dimensions share a decoder through these per-card bindings.
struct CardBackgroundBinding {
  lv_obj_t *btn;
  lv_obj_t *widget;
  CardBackgroundImageCtx *ctx;
};

struct CardBackgroundWidgetRef {
  lv_obj_t *btn = nullptr;
  lv_obj_t *widget = nullptr;
  std::string id;
};

using CardBackgroundController =
  espcontrol::card_background::Controller<CARD_BACKGROUND_IMAGE_MAX_CONTEXTS>;

struct CardBackgroundRuntimeState {
  std::shared_ptr<uint8_t> callback_lifetime = std::make_shared<uint8_t>(0);
  CardBackgroundImageCtx contexts[CARD_BACKGROUND_IMAGE_MAX_CONTEXTS];
  CardBackgroundController controller;
  std::vector<CardBackgroundWidgetRef> widget_refs;
  std::vector<CardBackgroundBinding> bindings;
  lv_obj_t *active_page = nullptr;
  lv_timer_t *final_refresh_timer = nullptr;
  lv_timer_t *cache_write_timer = nullptr;
  lv_timer_t *next_download_timer = nullptr;
  bool processing_queue = false;
};

void card_background_detach_grid(CardBackgroundRuntimeState &runtime) {
  for (const auto &binding : runtime.bindings) image_card_clear_widget_source(binding.widget);
  runtime.bindings.clear();
}

void card_background_runtime_shutdown(CardBackgroundRuntimeState &runtime) {
  runtime.callback_lifetime.reset();
  if (runtime.final_refresh_timer) lv_timer_del(runtime.final_refresh_timer);
  if (runtime.cache_write_timer) lv_timer_del(runtime.cache_write_timer);
  if (runtime.next_download_timer) lv_timer_del(runtime.next_download_timer);
  runtime.final_refresh_timer = nullptr;
  runtime.cache_write_timer = nullptr;
  runtime.next_download_timer = nullptr;
  card_background_detach_grid(runtime);
  for (auto &context : runtime.contexts) {
    if (context.image) context.image->release();
    context.image = nullptr;
  }
}

CardBackgroundRuntimeState &card_background_runtime() {
  auto *assets = espcontrol::card_asset_service();
  assert(assets != nullptr);
  return assets->ensure_card_background_runtime<CardBackgroundRuntimeState>(
      card_background_runtime_shutdown);
}

CardBackgroundImageCtx *card_background_image_contexts() {
  return card_background_runtime().contexts;
}

CardBackgroundController &card_background_controller() {
  return card_background_runtime().controller;
}

int card_background_context_index(const CardBackgroundImageCtx *ctx) {
  if (!ctx) return CardBackgroundController::NO_RESOURCE;
  return static_cast<int>(ctx - card_background_image_contexts());
}

espcontrol::card_background::ResourceState &card_background_state(
    CardBackgroundImageCtx *ctx) {
  return card_background_controller().resource(
    static_cast<size_t>(card_background_context_index(ctx)));
}

const espcontrol::card_background::ResourceState &card_background_state(
    const CardBackgroundImageCtx *ctx) {
  return card_background_controller().resource(
    static_cast<size_t>(card_background_context_index(ctx)));
}

CardBackgroundImageCtx *card_background_context_at(int index) {
  if (index < 0 || index >= CARD_BACKGROUND_IMAGE_MAX_CONTEXTS) return nullptr;
  return &card_background_image_contexts()[index];
}

std::vector<CardBackgroundWidgetRef> &card_background_widget_refs() {
  return card_background_runtime().widget_refs;
}

lv_obj_t *&card_background_active_page() {
  return card_background_runtime().active_page;
}

lv_timer_t *&card_background_final_refresh_timer() {
  return card_background_runtime().final_refresh_timer;
}

lv_timer_t *&card_background_cache_write_timer() {
  return card_background_runtime().cache_write_timer;
}

lv_timer_t *&card_background_next_download_timer() {
  return card_background_runtime().next_download_timer;
}

bool card_background_widget_on_page(lv_obj_t *btn, lv_obj_t *page);

bool card_background_text_on_image(lv_obj_t *object) {
  auto *assets = espcontrol::card_asset_service();
  const auto *runtime = assets
    ? assets->card_background_runtime_if_present<CardBackgroundRuntimeState>() : nullptr;
  if (!runtime || runtime->bindings.empty()) return false;
  for (auto *parent = object; parent; parent = lv_obj_get_parent(parent)) {
    for (const auto &ref : runtime->bindings) {
      if (ref.btn == parent && ref.widget &&
          !espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(ref.widget)) return true;
    }
  }
  return false;
}

void card_background_bind_text_tree(lv_obj_t *object) {
  if (!object) return;
  bool slider = false;
  for (uint32_t i = 0; i < lv_obj_get_event_count(object); ++i) {
    if (lv_event_dsc_get_cb(lv_obj_get_event_dsc(object, i)) == slider_text_contrast_event_cb) {
      slider = true;
      break;
    }
  }
  card_background_bind_text_label(object, slider);
  for (uint32_t i = 0; i < lv_obj_get_child_cnt(object); ++i)
    card_background_bind_text_tree(lv_obj_get_child(object, i));
}

void card_background_text_child_created(lv_event_t *event) {
  // CHILD_CREATED bubbles even through nested containers. Forecast columns and
  // other late-created labels receive the same rendering as initial labels.
  card_background_bind_text_tree(static_cast<lv_obj_t *>(lv_event_get_param(event)));
}

void card_background_unbind_text_tree(lv_obj_t *object) {
  if (!object) return;
  lv_obj_remove_event_cb(object, card_background_text_event_cb);
  lv_obj_remove_event_cb(object, card_background_text_child_created);
  for (uint32_t i = 0; i < lv_obj_get_child_cnt(object); ++i)
    card_background_unbind_text_tree(lv_obj_get_child(object, i));
}

void move_content_foreground(const BtnSlot &s) {
  card_background_text_query() = card_background_text_on_image;
  image_card_delete_label_shadow(s.icon_lbl, s.btn);
  image_card_delete_label_shadow(s.text_lbl, s.btn);
  image_card_delete_label_shadow(s.subpage_lbl, s.btn);
  card_background_bind_text_tree(s.btn);
  lv_obj_remove_event_cb(s.btn, card_background_text_child_created);
  lv_obj_add_event_cb(s.btn, card_background_text_child_created, LV_EVENT_CHILD_CREATED, nullptr);
  if (s.sensor_container) lv_obj_move_foreground(s.sensor_container);
  if (s.icon_lbl) lv_obj_move_foreground(s.icon_lbl);
  if (s.text_lbl) lv_obj_move_foreground(s.text_lbl);
  if (s.subpage_lbl) lv_obj_move_foreground(s.subpage_lbl);
}

bool configured_for_card(const ParsedCfg &p) {
  std::string id = cfg_option_value(p.options, CARD_BACKGROUND_IMAGE_OPTION);
  return card_background_supported_card(p) && card_background_image_id_valid(id);
}

void card_background_position_widget(lv_obj_t *btn, lv_obj_t *widget) {
  if (image_card_position_widget_after_layout(btn, widget)) image_card_apply_tile_image_align(widget);
}

CardBackgroundImageCtx *card_background_active_download_context() {
  return card_background_context_at(card_background_controller().active_download());
}

void card_background_release_download_slot(CardBackgroundImageCtx *ctx);
bool card_background_reveal_ready_widgets(CardBackgroundImageCtx *changed = nullptr);
void card_background_handle_download_error(CardBackgroundImageCtx *ctx);
void card_background_schedule_cache_writes();
void card_background_process_queue();

void card_background_request_download(CardBackgroundImageCtx *ctx, bool defer = false) {
  if (!ctx || !ctx->image || ctx->url.empty()) return;
  auto &state = card_background_state(ctx);
  auto action = card_background_controller().request(
    static_cast<size_t>(card_background_context_index(ctx)), defer);
  if (action != espcontrol::card_background::RequestAction::START) return;
  int width = ctx->image->get_fixed_width();
  int height = ctx->image->get_fixed_height();
  if (width <= 0 || height <= 0) {
    card_background_release_download_slot(ctx);
    ESP_LOGD("card_background", "Waiting for card size before downloading background image: %s", state.id.c_str());
    return;
  }
  auto *assets = espcontrol::card_asset_service();
  if (assets == nullptr) {
    card_background_handle_download_error(ctx);
    return;
  }
  esphome::card_image_store::CardImageInfo info;
  if (!assets->find(state.id, info)) {
    card_background_handle_download_error(ctx);
    return;
  }
  state.source_crc32 = info.crc32;
  // Probe metadata before allocating a full frame on a cold cache. The
  // loader still validates the data if it changes between probe and read.
  bool cache_started = assets->has_rgb565_cache(state.id, state.source_crc32, width, height) &&
      ctx->image->request_update_rgb565_frame(
          ctx->url, width, height, [assets, ctx, width, height](uint8_t *buffer, size_t size) {
            const auto &current = card_background_state(ctx);
            return assets->read_rgb565_cache(current.id, current.source_crc32,
                                             static_cast<uint16_t>(width), static_cast<uint16_t>(height),
                                             buffer, size);
          });
  if (cache_started) return;
  ESP_LOGD("card_background", "Decoding card background image: %s (%dx%d)", state.id.c_str(), width, height);
  auto reader = assets->open(state.id);
  if (!reader || !ctx->image->request_update_container(reader, ctx->url)) {
    card_background_handle_download_error(ctx);
    return;
  }
}

void card_background_schedule_next_download(uint32_t delay_ms) {
  auto &runtime = card_background_runtime();
  if (runtime.next_download_timer) return;
  if (runtime.controller.next_queued() == CardBackgroundController::NO_RESOURCE) {
    card_background_schedule_cache_writes();
    return;
  }
  runtime.next_download_timer = lv_timer_create([](lv_timer_t *timer) {
    lv_timer_del(timer);
    card_background_next_download_timer() = nullptr;
    card_background_process_queue();
  }, delay_ms, nullptr);
}

void card_background_process_queue() {
  auto &runtime = card_background_runtime();
  if (runtime.processing_queue || runtime.next_download_timer || card_background_active_download_context()) return;
  const uint32_t start = esphome::millis();
  runtime.processing_queue = true;
  for (size_t n = 0; n < CARD_BACKGROUND_BATCH_FRAMES; ++n) {
    const int next = runtime.controller.next_queued();
    if (next == CardBackgroundController::NO_RESOURCE) break;
    card_background_request_download(&runtime.contexts[next]);
    if (card_background_active_download_context() || esphome::millis() - start >= CARD_BACKGROUND_BATCH_MS) break;
  }
  runtime.processing_queue = false;
  if (!card_background_active_download_context()) card_background_schedule_next_download(5);
}

void card_background_release_download_slot(CardBackgroundImageCtx *ctx) {
  if (!ctx) return;
  auto &runtime = card_background_runtime();
  const bool was_active = card_background_active_download_context() == ctx;
  runtime.controller.release_download(static_cast<size_t>(card_background_context_index(ctx)));
  // Inline completions return directly to the loop above. After a JPEG
  // decode give LVGL a frame to paint before starting the next batch.
  if (was_active && !runtime.processing_queue) card_background_schedule_next_download(40);
}

void card_background_apply_downloaded(CardBackgroundImageCtx *ctx, bool cached) {
  if (!ctx || !ctx->image) return;
  auto &state = card_background_state(ctx);
  if (!state.active) return;
  if (ctx->image->get_url() != ctx->url) {
    card_background_release_download_slot(ctx);
    return;
  }
  card_background_controller().mark_ready(
    static_cast<size_t>(card_background_context_index(ctx)), cached);
  for (auto &binding : card_background_runtime().bindings) {
    if (binding.ctx != ctx || !binding.widget) continue;
    image_card_set_widget_source(binding.widget, ctx->image, false);
    lv_obj_move_background(binding.widget);
  }
  card_background_reveal_ready_widgets(ctx);
  notify_dashboard_content_changed();
  card_background_release_download_slot(ctx);
}

void card_background_schedule_cache_writes() {
  lv_timer_t *&timer = card_background_cache_write_timer();
  if (timer || !card_background_controller().has_pending_cache_write()) return;
  timer = lv_timer_create([](lv_timer_t *cache_timer) {
    // A retained frame can still be waiting to persist when a new page starts.
    if (card_background_active_download_context() || card_background_next_download_timer()) return;
    CardBackgroundImageCtx *contexts = card_background_image_contexts();
    for (int i = 0; i < CARD_BACKGROUND_IMAGE_MAX_CONTEXTS; i++) {
      CardBackgroundImageCtx *ctx = &contexts[i];
      auto &state = card_background_state(ctx);
      if (!state.active || !state.cache_write_pending || !ctx->image ||
          state.width <= 0 || state.height <= 0) {
        continue;
      }
      card_background_controller().mark_cache_written(static_cast<size_t>(i));
      const uint8_t *data = ctx->image->get_buffer_data();
      size_t size = ctx->image->get_active_buffer_size();
      if (data != nullptr && size == static_cast<size_t>(state.width) * state.height * 2) {
        auto *assets = espcontrol::card_asset_service();
        if (assets == nullptr) return;
        auto err = assets->write_rgb565_cache(
            state.id, state.source_crc32, static_cast<uint16_t>(state.width),
            static_cast<uint16_t>(state.height), data, size);
        if (err != ESP_OK) {
          ESP_LOGW("card_background", "Could not cache card background %s: %s",
                   state.id.c_str(), esp_err_to_name(err));
        }
      }
      return;
    }
    lv_timer_del(cache_timer);
    card_background_cache_write_timer() = nullptr;
  }, 75, nullptr);
}

bool card_background_reveal_ready_widgets(CardBackgroundImageCtx *changed) {
  lv_obj_t *page = card_background_active_page();
  if (!page) return false;
  if (lv_scr_act() != page) {
    lv_timer_t *&refresh_timer = card_background_final_refresh_timer();
    if (!refresh_timer) {
      refresh_timer = lv_timer_create([](lv_timer_t *) {
        card_background_reveal_ready_widgets();
      }, 50, nullptr);
    }
    return false;
  }

  lv_timer_t *&refresh_timer = card_background_final_refresh_timer();
  if (refresh_timer) {
    lv_timer_del(refresh_timer);
    refresh_timer = nullptr;
    // Other images may have finished while the new page was hidden.
    changed = nullptr;
  }

  bool revealed = false;
  auto &runtime = card_background_runtime();
  for (const auto &binding : runtime.bindings) {
    if (changed && binding.ctx != changed) continue;
    const auto &state = runtime.controller.resource(binding.ctx - runtime.contexts);
    if (!state.ready ||
        !espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(binding.widget) ||
        !card_background_widget_on_page(binding.btn, page)) continue;
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(binding.widget, false);
    lv_obj_invalidate(binding.btn);
    revealed = true;
  }
  return revealed;
}

void card_background_handle_download_error(CardBackgroundImageCtx *ctx) {
  if (!ctx) return;
  auto &state = card_background_state(ctx);
  if (!state.active) return;
  card_background_release_download_slot(ctx);
  bool retry = card_background_controller().mark_failed(
    static_cast<size_t>(card_background_context_index(ctx)), esphome::millis(),
    CARD_BACKGROUND_IMAGE_MAX_RETRIES, CARD_BACKGROUND_IMAGE_RETRY_DELAY_MS);
  if (retry) {
    ESP_LOGW("card_background", "Card background image download failed: %s; retry %u/%u scheduled",
             state.id.c_str(), state.retry_count, CARD_BACKGROUND_IMAGE_MAX_RETRIES);
  } else {
    ESP_LOGW("card_background", "Card background image download failed after %u retries: %s",
             CARD_BACKGROUND_IMAGE_MAX_RETRIES, state.id.c_str());
  }
  for (auto &binding : card_background_runtime().bindings) {
    if (binding.ctx != ctx) continue;
    if (binding.widget) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(binding.widget, true);
  }
}

void card_background_bind_callbacks(CardBackgroundImageCtx *ctx) {
  if (!ctx || !ctx->image || ctx->callbacks_bound) return;
  ctx->callbacks_bound = true;
  // ArtworkImage outlives this service's runtime. Old callbacks must not touch
  // freed contexts if the service is stopped and started again.
  std::weak_ptr<uint8_t> lifetime = card_background_runtime().callback_lifetime;
  ctx->image->add_on_finished_callback([ctx, lifetime](bool cached) {
    if (lifetime.expired()) return;
    card_background_apply_downloaded(ctx, cached);
  });
  ctx->image->add_on_error_callback([ctx, lifetime]() {
    if (lifetime.expired()) return;
    card_background_handle_download_error(ctx);
  });
}

// A page change can reuse a decoded image directly. Never keep a decoder
// across a grid rebuild, a change of size, or replacement of the stored file.
bool card_background_frame_current(CardBackgroundImageCtx &ctx, const ResourceState &state) {
  if (!state.ready || !ctx.image || ctx.image->get_url() != ctx.url ||
      ctx.image->get_fixed_width() != state.width || ctx.image->get_fixed_height() != state.height ||
      !ctx.image->get_buffer_data() ||
      ctx.image->get_active_buffer_size() != static_cast<size_t>(state.width) * state.height * 2)
    return false;
  auto *assets = card_asset_service();
  esphome::card_image_store::CardImageInfo info;
  return assets && assets->find(state.id, info) && info.crc32 == state.source_crc32;
}

void card_background_release_contexts(const GridConfig &cfg, const bool *keep = nullptr) {
  auto &runtime = card_background_runtime();
  for (auto *timer : {runtime.final_refresh_timer, runtime.cache_write_timer, runtime.next_download_timer}) {
    if (timer) lv_timer_del(timer);
  }
  runtime.final_refresh_timer = runtime.cache_write_timer = runtime.next_download_timer = nullptr;
  card_background_detach_grid(runtime);

  const size_t count = bounded_grid_slots(cfg.card_background_image_count);
  for (size_t i = 0; i < CARD_BACKGROUND_IMAGE_MAX_CONTEXTS; ++i) {
    auto &ctx = runtime.contexts[i];
    auto &state = runtime.controller.resource(i);
    auto *image = i < count && cfg.card_background_images ? cfg.card_background_images[i] : nullptr;
    if (keep && keep[i] && runtime.controller.capacity() == count && image == ctx.image &&
        card_background_frame_current(ctx, state)) {
      state.binding_count = 0;
      continue;
    }
    if (state.active && ctx.image) ctx.image->release();
    runtime.controller.deactivate(i);
    ctx.url.clear();
    ctx.image = image;
  }
  if (runtime.controller.capacity() != count) runtime.controller.reset(count);
  card_background_schedule_cache_writes();
}

void reset_image_pool(const GridConfig &cfg) {
  card_background_release_contexts(cfg);
  card_background_active_page() = nullptr;
  card_background_widget_refs().clear();
}

void card_background_remove_binding(CardBackgroundImageCtx *ctx) {
  const size_t index = static_cast<size_t>(card_background_context_index(ctx));
  auto &controller = card_background_controller();
  controller.remove_binding(index);
  if (controller.has_bindings(index)) return;
  card_background_release_download_slot(ctx);
  ctx->url.clear();
  controller.deactivate(index);
  if (ctx->image) ctx->image->release();
}

void refresh_due() {
  auto *assets = card_asset_service();
  if (!assets || !assets->card_background_runtime_if_present<CardBackgroundRuntimeState>()) return;
  CardBackgroundImageCtx *contexts = card_background_image_contexts();
  uint32_t now = esphome::millis();
  for (int i = 0; i < CARD_BACKGROUND_IMAGE_MAX_CONTEXTS; i++) {
    CardBackgroundImageCtx *ctx = &contexts[i];
    if (!card_background_controller().retry_due(static_cast<size_t>(i), now)) continue;
    card_background_controller().consume_retry(static_cast<size_t>(i));
    card_background_request_download(ctx);
  }
}

void card_background_detach_widget(lv_obj_t *widget) {
  auto &bindings = card_background_runtime().bindings;
  for (auto it = bindings.begin(); it != bindings.end(); ++it) {
    if (it->widget != widget) continue;
    // LVGL must forget the descriptor before the last owner frees the frame.
    image_card_clear_widget_source(widget);
    auto *ctx = it->ctx;
    bindings.erase(it);
    card_background_remove_binding(ctx);
    return;
  }
}

CardBackgroundImageCtx *acquire_card_background_image_context(const std::string &id,
                                                              int width, int height) {
  auto &runtime = card_background_runtime();
  const int index = runtime.controller.acquire(id, width, height);
  if (index == CardBackgroundController::NO_RESOURCE) return nullptr;
  auto &ctx = runtime.contexts[index];
  if (!ctx.image) {
    runtime.controller.deactivate(index);
    return nullptr;
  }
  if (ctx.url.empty()) {
    ctx.url = "card-image:" + id;
    ctx.image->set_target_size(width, height);
    ctx.image->set_resize_mode(esphome::artwork_image::ImageResizeMode::COVER);
    card_background_bind_callbacks(&ctx);
  }
  return &ctx;
}

bool card_background_bind_widget(lv_obj_t *btn, lv_obj_t *widget, const std::string &id,
                                 bool page_layout_ready = false) {
  if (!page_layout_ready) lv_obj_update_layout(btn);
  const int width = lv_obj_get_width(btn);
  const int height = lv_obj_get_height(btn);
  if (width <= 0 || height <= 0) return false;

  auto &runtime = card_background_runtime();
  auto &bindings = runtime.bindings;
  CardBackgroundImageCtx *previous = nullptr;
  for (const auto &binding : bindings) {
    if (binding.widget == widget) {
      previous = binding.ctx;
      break;
    }
  }
  if (previous && card_background_state(previous).matches(id, width, height)) {
    card_background_position_widget(btn, widget);
    if (previous->image->get_fixed_width() != width || previous->image->get_fixed_height() != height) {
      // A layout reset can invalidate a shared decoder's target independently
      // of the registered geometry. Detach all consumers before replacing it.
      for (const auto &attached : bindings)
        if (attached.ctx == previous) image_card_clear_widget_source(attached.widget);
      card_background_release_download_slot(previous);
      previous->image->release();
      auto &state = card_background_state(previous);
      state.ready = state.cache_write_pending = false;
      previous->image->set_target_size(width, height);
      card_background_request_download(previous, page_layout_ready);
    }
    return true;
  }
  if (!previous && bindings.size() >= CARD_BACKGROUND_IMAGE_MAX_BINDINGS) return false;

  // Make room before acquiring a replacement on a full grid. A shared
  // frame remains attached to its other cards when one card changes size.
  if (previous && card_background_state(previous).binding_count == 1) {
    card_background_detach_widget(widget);
    previous = nullptr;
  }
  auto *ctx = acquire_card_background_image_context(id, width, height);
  if (!ctx) {
    ESP_LOGW("card_background", "No decoder available for card background image %s", id.c_str());
    return false;
  }
  if (previous) card_background_detach_widget(widget);
  if (bindings.capacity() == 0) bindings.reserve(CARD_BACKGROUND_IMAGE_MAX_BINDINGS);
  bindings.push_back({btn, widget, ctx});
  runtime.controller.add_binding(static_cast<size_t>(card_background_context_index(ctx)));
  card_background_position_widget(btn, widget);
  auto &state = card_background_state(ctx);
  if (state.ready) {
    image_card_set_widget_source(widget, ctx->image, false);
    if (!page_layout_ready) card_background_reveal_ready_widgets(ctx);
  } else if (!state.download_active && !state.download_queued && !state.failed &&
             state.retry_deadline_ms == 0) {
    card_background_request_download(ctx, page_layout_ready);
  }
  return true;
}

void card_background_register_widget(lv_obj_t *btn, lv_obj_t *widget,
                                            const std::string &id) {
  if (!btn || !widget || id.empty()) return;
  for (auto &ref : card_background_widget_refs()) {
    if (ref.widget == widget) {
      ref.btn = btn;
      ref.id = id;
      return;
    }
  }
  card_background_widget_refs().push_back({btn, widget, id});
}

void card_background_unregister_widget(lv_obj_t *widget) {
  if (!widget) return;
  auto &refs = card_background_widget_refs();
  refs.erase(
    std::remove_if(refs.begin(), refs.end(),
                   [widget](const CardBackgroundWidgetRef &ref) { return ref.widget == widget; }),
    refs.end());
}

bool card_background_widget_on_page(lv_obj_t *btn, lv_obj_t *page) {
  if (!btn || !page) return false;
  lv_obj_t *obj = btn;
  while (obj) {
    if (obj == page) return true;
    obj = lv_obj_get_parent(obj);
  }
  return false;
}

void unregister_page(lv_obj_t *page) {
  if (!page) return;
  auto &runtime = card_background_runtime();
  if (runtime.active_page == page) {
    runtime.active_page = nullptr;
    if (runtime.final_refresh_timer) {
      lv_timer_del(runtime.final_refresh_timer);
      runtime.final_refresh_timer = nullptr;
    }
    while (!runtime.bindings.empty())
      card_background_detach_widget(runtime.bindings.back().widget);
  }
  auto &refs = runtime.widget_refs;
  refs.erase(
    std::remove_if(refs.begin(), refs.end(), [page](const CardBackgroundWidgetRef &ref) {
      return card_background_widget_on_page(ref.btn, page);
    }), refs.end());
}

void activate_page(const GridConfig &cfg, lv_obj_t *page) {
  if (!page) return;
  auto &runtime = card_background_runtime();
  const bool switching = runtime.active_page != page;
  // Resolve the page layout once. A card on a hidden page has no live
  // binding, so switching only needs to detach the outgoing grid.
  const CardBackgroundWidgetRef *visible[MAX_GRID_SLOTS];
  size_t count = 0;
  bool keep[MAX_GRID_SLOTS]{};
  for (const auto &ref : runtime.widget_refs) {
    if (!card_background_widget_on_page(ref.btn, page)) continue;
    if (count == 0) lv_obj_update_layout(page);
    if (count == MAX_GRID_SLOTS) break;
    visible[count++] = &ref;
    if (switching) {
      const int index = runtime.controller.find(ref.id, lv_obj_get_width(ref.btn),
                                                lv_obj_get_height(ref.btn));
      if (index != CardBackgroundController::NO_RESOURCE) keep[index] = true;
    }
  }
  if (switching) {
    card_background_release_contexts(cfg, keep);
    runtime.active_page = page;
  }
  for (size_t i = 0; i < count; ++i) {
    const auto &ref = *visible[i];
    card_background_bind_widget(ref.btn, ref.widget, ref.id, true);
  }
  if (count) {
    card_background_process_queue();
    card_background_reveal_ready_widgets();
  }
}

void prepare_native_page() {
  // Native pages reuse the same screen and buttons. Detach the old LVGL
  // descriptors before deleting their widgets, but keep frames until the
  // replacement grid has registered all of its requested sizes.
  auto &runtime = card_background_runtime();
  if (!runtime.active_page) return;
  runtime.active_page = nullptr;
  card_background_detach_grid(runtime);
}

void apply_image(BtnSlot &s, const ParsedCfg &p) {
  if (!s.btn || !card_background_supported_card(p)) return;
  std::string id = cfg_option_value(p.options, CARD_BACKGROUND_IMAGE_OPTION);
  if (!card_background_image_id_valid(id)) return;

#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
  lv_obj_t *img = lv_image_create(s.btn);
#else
  lv_obj_t *img = lv_img_create(s.btn);
#endif
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(img, false);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(img, false);
  lv_obj_set_style_pad_all(img, 0, LV_PART_MAIN);
  lv_obj_set_style_border_width(img, 0, LV_PART_MAIN);
  // Image backgrounds stay solid even when the button changes state. Override
  // theme opacity and recolouring on both the card and its image widget.
  for (lv_state_t state : {LV_STATE_DEFAULT, LV_STATE_PRESSED,
                           LV_STATE_CHECKED, LV_STATE_DISABLED}) {
    const auto selector = static_cast<lv_style_selector_t>(LV_PART_MAIN) | state;
    lv_obj_set_style_opa(s.btn, LV_OPA_COVER, selector);
    lv_obj_set_style_bg_opa(s.btn, LV_OPA_COVER, selector);
    lv_obj_set_style_opa(img, LV_OPA_COVER, selector);
    lv_obj_set_style_bg_opa(img, LV_OPA_COVER, selector);
    lv_obj_set_style_img_opa(img, LV_OPA_COVER, selector);
    lv_obj_set_style_img_recolor_opa(img, LV_OPA_TRANSP, selector);
  }
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(img, true);
  image_card_apply_tile_image_align(img);
  card_background_register_widget(s.btn, img, id);

  lv_obj_t *active_page = card_background_active_page();
  if (card_background_widget_on_page(s.btn, active_page))
    card_background_bind_widget(s.btn, img, id);
  lv_obj_move_background(img);
  move_content_foreground(s);
}

void card_background_remove_widget(BtnSlot &s, lv_obj_t *existing_widget) {
  card_background_detach_widget(existing_widget);
  card_background_unregister_widget(existing_widget);
  lv_obj_del(existing_widget);
  image_card_delete_label_shadow(s.icon_lbl, s.btn);
  image_card_delete_label_shadow(s.text_lbl, s.btn);
  image_card_delete_label_shadow(s.subpage_lbl, s.btn);
  card_background_unbind_text_tree(s.btn);
}

void sync_image(BtnSlot &s, const ParsedCfg &p) {
  if (!s.btn) return;
  std::string desired_id = card_background_supported_card(p)
    ? cfg_option_value(p.options, CARD_BACKGROUND_IMAGE_OPTION) : "";
  if (!card_background_image_id_valid(desired_id)) desired_id.clear();

  lv_obj_t *existing_widget = nullptr;
  std::string existing_id;
  for (const auto &ref : card_background_widget_refs()) {
    if (ref.btn == s.btn) {
      existing_widget = ref.widget;
      existing_id = ref.id;
      break;
    }
  }
  if (existing_widget && existing_id == desired_id) {
    if (card_background_widget_on_page(s.btn, card_background_active_page()))
      card_background_bind_widget(s.btn, existing_widget, desired_id);
    if (!desired_id.empty()) move_content_foreground(s);
    return;
  }

  if (existing_widget) card_background_remove_widget(s, existing_widget);
  if (!desired_id.empty()) apply_image(s, p);
}

void clear_image(BtnSlot &s) {
  if (!s.btn) return;
  lv_obj_t *existing_widget = nullptr;
  for (const auto &ref : card_background_widget_refs()) {
    if (ref.btn == s.btn) {
      existing_widget = ref.widget;
      break;
    }
  }
  if (!existing_widget) return;

  card_background_remove_widget(s, existing_widget);
}

}  // namespace espcontrol::card_background
