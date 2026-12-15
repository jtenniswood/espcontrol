#pragma once

#include "page_image_tile_runtime.h"

namespace espcontrol::pages {
class PageExpandedImageEnvironment : public PageImageEnvironment {
 public:
  virtual bool visible(PageModalToken) const = 0;
  virtual uint16_t maximum_source_side() const = 0;
  // Concrete scene delegates to the existing PSRAM retention policy. Disabled
  // by default until that device environment is wired. Zero TTL is persistent.
  virtual bool retain_cache(uint16_t, uint16_t) const {
    return false;
  }
  virtual uint32_t cache_ttl_ms() const {
    return 0;
  }
  virtual PageImageTargetSize preload_size(PageModalToken, uint32_t&) const { return {}; }
};
struct PageExpandedImageSnapshot {
  bool bound{false}, pending{false};
  PageImageTileStatus status{PageImageTileStatus::UNAVAILABLE};
  uint64_t asset{0};
  PageBindingToken preview;
};
// Borrowed cache-key candidate. Copy only during safe maintenance and before
// the next source delivery/loop/unbind; this does not park or retain any pixels.
struct PageExpandedImageContent {
  PageModalToken token;
  uint64_t asset{0};
  std::string_view entity, url;
  uint16_t width{0}, height{0};
  uint32_t background{0}, endpoint{0}, connection{0};
  bool fit{false};
};
// One fixed demanded-source record, not one per configured image. Entity and
// trigger views belong to the modal context; unbind before that context retires.
// Register this observer once. Pump raw/source maintenance before modal painting,
// outside native/HA/LVGL dispatch, after all configuration owners activate.
template <size_t TileSlots>
class PageExpandedImageSource final : public PageEntityObserver {
 public:
  using Now = uint32_t (*)();
  PageExpandedImageSource(PageEntityStateRuntime& graph, PageImageTileRuntime<TileSlots>& tiles,
                          PageModalImageRuntime& images, PageModalImageOrigin& origin,
                          PageExpandedImageEnvironment& environment, Now now)
      : graph_(graph),
        tiles_(tiles),
        images_(images),
        origin_(origin),
        environment_(environment),
        now_(now) {}
  ~PageExpandedImageSource() override {
    retire();
  }
  bool available() const {
    return now_ && images_.available();
  }
  bool bind(PageModalToken token, PageImageTileSource source) {
    if (retiring_ || !available() || !PageModalImageIdentity::eligible(token) || !origin_.valid(token) ||
        page_image_entity_kind(source.entity) == PageImageEntityKind::UNSUPPORTED)
      return false;
    if (same(record_.token, token)) return true;
    if (record_.token.opening) unbind(record_.token);
    if (record_.token.opening) return false;
    const bool claimed = preload_.opening && preload_.configuration == token.configuration &&
        preload_.card == token.card && images_.claim_preload(0, preload_, token);
    cancel_preload();
    if (images_.acquire(token) != 0) return false;
    if (!origin_.valid(token)) {
      if (images_.bound_to(0, token)) images_.unbind(0);
      return false;
    }
    reset();
    auto& r = record_;
    r.token = token;
    r.check_preload = claimed;
    r.source = source;
    r.kind = page_image_entity_kind(source.entity);
    r.started = now_();
    r.endpoint = environment_.endpoint_generation();
    r.options.cover = !source.fit;
    r.options.retain_completed = true;
    r.options.priority = PageImagePriority::MODAL;
    r.policy.connection = graph_.connection_generation();
    r.policy.schedule.mode =
        r.kind == PageImageEntityKind::CAMERA ? source.refresh : camera::RefreshMode::OFF;
    if (r.policy.schedule.mode == camera::RefreshMode::ACTIVITY && !page_image_trigger_valid(source.trigger))
      r.policy.schedule.mode = camera::RefreshMode::OFF;
    r.policy.schedule.interval_ms =
        source.interval_ms == 5000 || source.interval_ms == 30000 ? source.interval_ms : 10000;
    const auto serial = r.serial;
    r.dirty = r.forced = true;
    if (tiles_.has_tile({token.configuration, token.card})) {
      const auto transfer = tiles_.begin_expanded(token, origin_, r.policy);
      if (!current(serial, token)) return false;
      r.transfer = transfer;
      if (!transfer.transfer) {
        unbind(token);
        return false;
      }
    } else {
      seed();
      r.policy.schedule.enter_expanded(now_(), r.policy.activity.on(r.policy.connection));
    }
    if (!tiles_.defer_for_expanded(token, origin_) || !current(serial, token)) {
      if (current_record(serial, token)) unbind(token);
      return false;
    }
    return true;
  }
  void unbind(PageModalToken token) {
    if (!same(record_.token, token)) return;
    const auto transfer = record_.transfer;
    const auto policy = record_.policy;
    if (!retiring_) {
      preferred_ = {token.configuration, token.card};
      preferred_closed_at_ = now_();
    }
    const bool owned = images_.bound_to(0, token);
    const bool retain = owned && same(cache_.candidate, token) && cache_.asset == record_.handled_asset &&
                        cache_.asset && !record_.dirty && !record_.forced && !record_.queued &&
                        !record_.retry && !record_.geometry_stale && !record_.policy.unavailable &&
                        !record_.stale_unavailable && !record_.policy.camera_errors &&
                        cache_.endpoint == environment_.endpoint_generation() &&
                        cache_.connection == graph_.connection_generation() &&
                        environment_.retain_cache(cache_.width, cache_.height);
    reset();  // Forget borrowed metadata before cancellation can replace context.
    tiles_.end_expanded(transfer, policy);
    if (retain && images_.bound_to(0, token)) {
      cache_.closed_at = now_();
      images_.park(0, token, cache_.lease);
    }
    // Parking/cancellation may synchronously admit a different opening.
    if (owned && images_.bound_to(0, token)) images_.unbind(0);
  }
  void retire() {
    if (retiring_) return;
    retiring_ = true;
    cancel_preload();
    attempted_asset_ = 0;
    preloaded_binding_ = 0;
    preferred_ = {};
    if (record_.token.opening) unbind(record_.token);
    purge_cache();
    retiring_ = false;
  }
  void purge_cache() {
    const auto id = cache_.lease;
    cache_.lease = cache_.asset = 0;
    cache_.candidate = {};
    if (id) images_.discard(0, id);
  }
  void size(PageModalToken token, uint16_t width, uint16_t height, uint32_t background) {
    if (!same(record_.token, token)) return;
    const auto target = page_image_limit_size(width, height, environment_.maximum_source_side());
    auto& r = record_;
    if (r.options.width == target.width && r.options.height == target.height &&
        (!r.source.fit || r.options.background == background))
      return;
    cache_.candidate = {};
    r.geometry_stale = r.options.width && r.options.height;
    r.options.width = target.width;
    r.options.height = target.height;
    r.options.background = background;
    r.dirty = r.forced = true;
    ++revision_;
  }
  PageExpandedImageSnapshot snapshot(PageModalToken token) const {
    if (!same(record_.token, token) || !images_.owns(0, token)) return {};
    const auto& r = record_;
    const auto image = images_.snapshot(0, token);
    PageExpandedImageSnapshot result;
    result.bound = true;
    result.pending = image.pending || r.queued;
    if (r.exhausted || r.policy.unavailable || r.geometry_stale ||
        r.endpoint != environment_.endpoint_generation())
      return result;
    const bool healthy = !r.stale_unavailable && !r.policy.camera_errors && !image.failed;
    if (healthy && !r.check_preload && image.ready && image.asset) {
      result.status = PageImageTileStatus::READY;
      result.asset = image.asset;
      return result;
    }
    if (healthy && !r.policy.tile_invalidated) {
      const auto preview = tiles_.expanded_tile(r.transfer);
      if (preview.binding && tiles_.snapshot(preview).status == PageImageTileStatus::READY) {
        result.status = PageImageTileStatus::READY;
        result.preview = preview;
        return result;
      }
    }
    if (result.pending ||
        (!r.stale_unavailable && !r.policy.camera_errors && !image.failed && !due(now_(), r.started + 45000)))
      result.status = PageImageTileStatus::LOADING;
    return result;
  }
  PageExpandedImageContent content(PageModalToken token) const {
    const auto frame = snapshot(token);
    const auto& r = record_;
    if (!frame.asset || frame.pending || r.dirty || r.forced || r.retry ||
        r.applied_source != r.source_version ||
        (r.kind == PageImageEntityKind::IMAGE && r.policy.picture.modal_dirty()))
      return {};
    return {token,
            frame.asset,
            r.source.entity,
            r.selected,
            r.options.width,
            r.options.height,
            r.options.background,
            r.endpoint,
            r.policy.connection,
            r.source.fit};
  }
  void refresh() {
    auto& r = record_;
    if (!retiring_ && r.token.opening && origin_.valid(r.token) &&
        environment_.visible(r.token) && images_.owns(0, r.token))
      r.dirty = r.forced = true;
  }
  uint64_t revision() const {
    return revision_ + images_.revision();
  }
  void observed(uint32_t generation, std::string_view entity, std::string_view attribute,
                std::string_view value, bool copied) override {
    observed_update(generation, entity, attribute, value, copied, {});
  }
  void observed_update(uint32_t generation, std::string_view entity, std::string_view attribute,
                       std::string_view value, bool copied, std::string_view previous) override {
    if (copied) return;
    // A hidden cache still observes its already-registered entity. Invalidation
    // only revokes value ownership here; pixel cleanup stays in maintenance.
    if (cache_.lease && entity == cache_.entity &&
        ((attribute.empty() &&
          (page_image_unavailable(value) || (page_image_entity_kind(entity) == PageImageEntityKind::IMAGE &&
                                             value.substr(0, 80) != cache_.picture.timestamp()))) ||
         (attribute == "access_token" && value.substr(0, 512) != previous.substr(0, 512)) ||
         (attribute == "entity_picture" && value != previous)))
      purge_cache();
    auto& r = record_;
    if (!r.token.opening || r.token.configuration != generation || !images_.owns(0, r.token)) return;
    if (r.policy.synchronize(graph_.connection_generation())) {
      r.dirty = r.forced = true;
      r.retry = r.waiting = false;
    }
    if (entity == r.source.entity) {
      if (attribute.empty()) {
        const auto update = r.policy.primary(r.kind, value, now_());
        if (update == PageImagePrimaryUpdate::IGNORED) return;
        if (update == PageImagePrimaryUpdate::UNAVAILABLE) {
          r.stale_unavailable = true;
          r.queued = false;
        }
        if (update == PageImagePrimaryUpdate::RECOVERED) {
          r.forced = true;
          r.retry = r.waiting = r.failure_seen = r.cancelled_unavailable = false;
        }
      } else if (attribute == "entity_picture")
        r.policy.picture_update(now_());
      else if (attribute == "access_token") {
        if (!r.policy.token_update(value, previous, now_())) return;
      } else
        return;
      cache_.candidate = {};
      r.dirty = true;
      r.waiting = false;
      ++revision_;
    } else if (attribute.empty() && !r.source.trigger.empty() && entity == r.source.trigger) {
      // An admitted opening owns fresh edges during initialization too; I/O
      // still waits for a visible, completed shell and its delayed request.
      r.policy.trigger(value, r.source.trigger.substr(0, 14) == "binary_sensor.", now_(), true);
    }
  }
  void loop() {
    maintain_cache();
    auto& r = record_;
    if (!now_) return;
    if (!r.token.opening) {
      maintain_preload();
      return;
    }
    const auto token = r.token;
    const auto serial = r.serial;
    if (!images_.owns(0, token)) {
      unbind(token);
      return;
    }
    seed();
    if (!images_.current_binding(0, token)) return;
    const auto now = now_();
    if (r.endpoint != environment_.endpoint_generation() || r.geometry_stale) {
      r.queued = false;
      r.policy.schedule.in_flight = false;
      images_.unbind(0);
      if (!current_record(serial, token) || !origin_.valid(token) || !images_.vacant(0)) return;
      if (!images_.bind(0, token)) return;
      r.endpoint = environment_.endpoint_generation();
      r.geometry_stale = false;
      r.handled_asset = 0;
      r.failure_seen = false;
      r.dirty = r.forced = true;
    }
    if (r.policy.unavailable) {
      r.queued = false;
      r.retry = false;
      r.policy.schedule.in_flight = false;
      if (!r.cancelled_unavailable) {
        r.cancelled_unavailable = true;
        images_.cancel_request(0, token, true);
      }
      return;
    }
    if (r.check_preload && r.options.width && r.options.height) {
      r.check_preload = false;
      const auto url = page_image_select_source(graph_, {token.configuration, token.card}, r.source.entity,
                                                r.kind, r.policy.picture_event, environment_.base_url());
      const auto frame = images_.snapshot(0, token);
      if (matches_cache_key() && url == cache_.url && (frame.pending || frame.ready) && !frame.failed) {
        r.selected = url;
        r.source_version = r.requested_source = 1;
        r.policy.picture.modal_requested = r.policy.picture.latest;
        r.policy.schedule.started();
        r.dirty = r.forced = false;
      } else {
        images_.cancel_request(0, token, false);
        if (!current(serial, token)) return;
      }
    }
    if (cache_.lease && r.options.width && r.options.height) try_cache();
    const auto image = images_.snapshot(0, token);
    if (image.ready && !image.pending && !image.failed && image.asset != r.handled_asset) {
      cache_.fetched_at = now;
      r.handled_asset = image.asset;
      r.policy.picture.modal_applied = r.policy.picture.modal_requested;
      r.policy.expanded_finished(now, true);
      r.applied_source = r.requested_source;
      r.stale_unavailable = r.failure_seen = r.retry = false;
      ++revision_;
    }
    if (image.failed && !r.failure_seen) {
      r.failure_seen = true;
      failed(now, image.resource_failure);
    }
    remember_cache();
    if (!environment_.visible(token) || image.pending || !r.options.width || !r.options.height || r.exhausted)
      return;
    if (r.resource_wait) {
      if (!due(now, r.wake)) return;
      r.resource_wait = false;
    }
    if (r.retry && r.policy.camera_errors && !due(now, r.policy.camera_retry_after)) return;
    if (r.waiting && !due(now, r.wake)) return;
    if (r.queued && !due(now, r.wake)) return;
    const bool image_dirty = r.kind == PageImageEntityKind::IMAGE && r.policy.picture.modal_dirty();
    const bool scheduled = r.policy.schedule.due(now, true);
    if (!r.queued && !r.dirty && !r.forced && !r.retry && !image_dirty && !scheduled) return;
    auto url = page_image_select_source(graph_, {token.configuration, token.card}, r.source.entity, r.kind,
                                        r.policy.picture_event, environment_.base_url());
    if (url.empty()) {
      r.queued = false;
      r.waiting = true;
      r.wake = now + 2000;
      return;
    }
    const bool changed = url != r.selected;
    if (changed) {
      if (r.source_version == UINT64_MAX) {
        r.exhausted = true;
        r.queued = false;
        ++revision_;
        return;
      }
      r.selected = url;
      ++r.source_version;
    }
    r.waiting = false;
    if (!r.queued) {
      if (!r.forced && !r.retry) {
        if (r.kind == PageImageEntityKind::IMAGE && !image_dirty) {
          r.dirty = false;
          return;
        }
        if (r.kind == PageImageEntityKind::CAMERA && r.policy.schedule.mode != camera::RefreshMode::OFF &&
            !scheduled) {
          r.dirty = false;
          return;
        }
        if (!scheduled && !image_dirty && !changed && !r.policy.camera_errors &&
            ((r.policy.last_tile_completed && now - r.policy.last_tile_completed < 30000) ||
             (image.ready && r.handled_asset == image.asset && now - cache_.fetched_at < 30000))) {
          r.dirty = false;
          return;
        }
      }
      r.queued = true;
      r.wake = now + 100;
      ++revision_;
      return;
    }
    if (!environment_.request_allowed(r.options.width, r.options.height)) {
      r.queued = false;
      failed(now, true);
      return;
    }
    if (!images_.requestable()) {
      r.queued = false;
      r.exhausted = true;
      ++revision_;
      return;
    }
    cache_.candidate = {};
    r.options.max_source_dimension =
        page_image_size_source(url, r.options.width, r.options.height, environment_.maximum_source_side());
    r.queued = r.retry = r.dirty = r.forced = r.failure_seen = false;
    r.policy.picture.modal_requested = r.policy.picture.latest;
    r.requested_source = r.source_version;
#ifdef USE_ESP32
    ESP_LOGD("image_cache", "foreground fetch");
#endif
    r.policy.schedule.started();
    images_.request(0, token, url, r.options);
    // Transport callbacks can replace the scene; no borrowed state is used now.
  }

 private:
  struct Cache {
    std::string entity, url;
    PageImageRevision picture;
    PageModalToken candidate;
    uint64_t lease{0}, asset{0};
    uint16_t width{0}, height{0};
    uint32_t background{0}, endpoint{0}, connection{0}, closed_at{0}, fetched_at{0};
    bool fit{false};
  };
  void cancel_preload() {
    const auto token = preload_;
    preload_ = {};
    if (token.opening && images_.bound_to(0, token)) images_.unbind(0);
  }
  void maintain_preload() {
    const auto now = now_();
    if (!preload_.opening && static_cast<uint32_t>(now - preload_check_) < 250) return;
    preload_check_ = now;
    // Keep the last opened camera warm for quick reopens. Do not change
    // selection mid-transfer just because the preference window elapsed.
    if (!preload_.opening && preferred_.index != NO_CARD &&
        static_cast<uint32_t>(now - preferred_closed_at_) >= 30000)
      preferred_ = {};
    const auto tile = tiles_.preload_candidate(preferred_);
    const PageModalToken token{tile.token.configuration, tile.token.binding, tile.token.card,
                               ControlModalKind::IMAGE_CARD, true};
    if (preload_.opening) {
      if (!same(token, preload_) || !images_.current_binding(0, token) ||
          tile.asset != attempted_asset_ || cache_.endpoint != environment_.endpoint_generation() ||
          cache_.url != tile.url || cache_.picture.timestamp() != tile.picture->timestamp()) {
        cancel_preload();
        return;
      }
      const auto frame = images_.snapshot(0, token);
      if (frame.pending) return;
      if (frame.ready && !frame.failed && environment_.retain_cache(cache_.width, cache_.height)) {
        cache_.asset = frame.asset;
        cache_.fetched_at = cache_.closed_at = now;
        images_.park(0, token, cache_.lease);
      }
      cancel_preload();
      return;
    }
    if (!tile.asset || tile.asset == attempted_asset_ || !origin_.valid(token)) return;
    // Each page binding gets one speculative camera load. A new snapshot
    // alone is not a reason to keep downloading a second, larger image.
    const bool camera = page_image_entity_kind(tile.entity) == PageImageEntityKind::CAMERA;
    const bool recent = preferred_.generation == token.configuration && preferred_.index == token.card;
    if (camera && preloaded_binding_ == tile.token.binding && !recent) return;
    uint32_t background = 0;
    const auto size = environment_.preload_size(token, background);
    const auto target = page_image_limit_size(size.width, size.height, environment_.maximum_source_side());
    if (!target.width || !target.height) return;
    if (cache_.lease && cache_.entity == tile.entity && cache_.url == tile.url &&
        cache_.picture.timestamp() == tile.picture->timestamp() && cache_.width == target.width &&
        cache_.height == target.height && cache_.fit == tile.fit && (!tile.fit || cache_.background == background) &&
        (!camera || now - cache_.fetched_at <= now - tile.completed_at)) {
      if (camera) preloaded_binding_ = tile.token.binding;
      attempted_asset_ = tile.asset;
      return;
    }
    if (!environment_.retain_cache(target.width, target.height) ||
        !environment_.request_allowed(target.width, target.height) ||
        !images_.requestable() || !images_.vacant(0)) return;

    // Copy tile-owned metadata before acquisition can cancel an old lease.
    Cache next;
    next.entity = tile.entity;
    next.url = tile.url;
    next.picture = *tile.picture;
    next.fit = tile.fit;
    next.width = target.width;
    next.height = target.height;
    next.background = background;
    next.connection = graph_.connection_generation();
    next.endpoint = environment_.endpoint_generation();
    if (images_.acquire(token) != 0) return;
    if (camera) preloaded_binding_ = tile.token.binding;
    cache_ = std::move(next);  // request() replaces any previously parked surface.
    preload_ = token;
    attempted_asset_ = tile.asset;
    PageImageOptions options;
    options.width = target.width;
    options.height = target.height;
    options.background = background;
    options.cover = !tile.fit;
    options.priority = PageImagePriority::BACKGROUND;
    std::string url(cache_.url);
    options.max_source_dimension = page_image_size_source(url, target.width, target.height,
                                                         environment_.maximum_source_side());
    images_.request(0, token, url, options);
  }
  void maintain_cache() {
    if (!cache_.lease) return;
    const auto ttl = environment_.cache_ttl_ms();
    if (images_.parked(0) != cache_.lease || cache_.connection != graph_.connection_generation() ||
        cache_.endpoint != environment_.endpoint_generation() ||
        (ttl && static_cast<uint32_t>(now_() - cache_.closed_at) >= ttl) ||
        !environment_.retain_cache(cache_.width, cache_.height))
      purge_cache();
  }
  void remember_cache() {
    const auto frame = content(record_.token);
    if (!frame.asset || !environment_.retain_cache(frame.width, frame.height)) return;
    cache_.candidate = frame.token;
    cache_.asset = frame.asset;
    cache_.entity.assign(frame.entity.data(), frame.entity.size());
    cache_.url.assign(frame.url.data(), frame.url.size());
    cache_.width = frame.width;
    cache_.height = frame.height;
    cache_.background = frame.background;
    cache_.fit = frame.fit;
    cache_.endpoint = frame.endpoint;
    cache_.connection = frame.connection;
    cache_.picture = record_.policy.picture;
  }
  bool matches_cache_key() const {
    const auto& r = record_;
    return cache_.endpoint == environment_.endpoint_generation() &&
        cache_.connection == graph_.connection_generation() &&
        cache_.entity == r.source.entity && cache_.width == r.options.width &&
        cache_.height == r.options.height && cache_.fit == r.source.fit &&
        (!r.source.fit || cache_.background == r.options.background) && !r.policy.unavailable &&
        !r.stale_unavailable && !r.policy.camera_errors && r.policy.primary_seeded &&
        (r.kind != PageImageEntityKind::IMAGE || cache_.picture.timestamp() == r.policy.picture.timestamp());
  }
  void try_cache() {
    auto& r = record_;
    const auto now = now_();
    const uint32_t age = now - cache_.fetched_at;
    // Leave the newer tile on screen while fetching the full-size image.
    const bool newer_tile = r.kind == PageImageEntityKind::CAMERA && r.policy.last_tile_completed &&
                            now - r.policy.last_tile_completed < age;
    if (!matches_cache_key() || newer_tile) {
      purge_cache();
      return;
    }
    auto url = page_image_select_source(graph_, {r.token.configuration, r.token.card}, r.source.entity,
                                        r.kind, r.policy.picture_event, environment_.base_url());
    if (url != cache_.url || !images_.adopt(0, r.token, cache_.lease)) {
      purge_cache();
      return;
    }
    cache_.lease = 0;
    r.selected = std::move(url);
    r.source_version = r.requested_source = r.applied_source = 1;
    r.handled_asset = images_.snapshot(0, r.token).asset;
    r.policy.picture.modal_requested = r.policy.picture.modal_applied = r.policy.picture.latest;
    const auto& schedule = r.policy.schedule;
    const uint32_t lifetime = schedule.mode == camera::RefreshMode::OFF ? 30000u : schedule.interval();
    const bool waiting_for_activity = schedule.mode == camera::RefreshMode::ACTIVITY && !schedule.enabled(now);
    const bool fresh = r.kind == PageImageEntityKind::IMAGE || waiting_for_activity || age < lifetime;
#ifdef USE_ESP32
    ESP_LOGD("image_cache", "adopt fresh=%d age=%lu", fresh, (unsigned long)age);
#endif
    r.dirty = r.forced = !fresh;
    // Keep the frame's original completion time when resuming either schedule.
    if (fresh && schedule.mode != camera::RefreshMode::OFF)
      r.policy.schedule.finished(cache_.fetched_at, true);
    ++revision_;
  }
  struct Record {
    PageModalToken token;
    PageImageTileSource source;
    PageImageEntityKind kind{PageImageEntityKind::UNSUPPORTED};
    PageImageRefreshState policy;
    PageImageRefreshTransfer transfer;
    PageImageOptions options;
    std::string selected;
    uint64_t serial{0}, handled_asset{0}, source_version{0}, requested_source{0}, applied_source{0};
    uint32_t started{0}, wake{0}, endpoint{0};
    bool dirty{false}, forced{false}, queued{false}, waiting{false}, retry{false}, failure_seen{false},
        geometry_stale{false}, stale_unavailable{false}, cancelled_unavailable{false}, exhausted{false},
        resource_wait{false}, check_preload{false};
  };
  static bool same(PageModalToken a, PageModalToken b) {
    return PageModalImageIdentity::same(a, b);
  }
  static bool due(uint32_t now, uint32_t deadline) {
    return static_cast<int32_t>(now - deadline) >= 0;
  }
  bool current_record(uint64_t serial, PageModalToken token) const {
    return record_.serial == serial && same(record_.token, token);
  }
  bool current(uint64_t serial, PageModalToken token) const {
    return current_record(serial, token) && images_.owns(0, token);
  }
  void reset() {
    auto selected = std::move(record_.selected);
    selected.clear();
    record_ = {};
    record_.selected = std::move(selected);
    record_.serial = ++serial_;
    ++revision_;
  }
  void failed(uint32_t now, bool resource_failure = false) {
    auto& r = record_;
    if (resource_failure) {
      // Keep local admission/allocator pressure out of the tile's source
      // failure state. A covered complete tile remains valid after close.
      r.policy.schedule.finished(now, false);
      r.policy.expanded_completed = true;
      r.policy.expanded_success = false;
    } else {
      r.policy.expanded_finished(now, false);
    }
    r.stale_unavailable = true;
    r.retry = true;
    r.queued = false;
    r.waiting = false;
    r.resource_wait = resource_failure;
    if (resource_failure) r.wake = now + 2000;
    ++revision_;
  }
  void seed() {
    auto& r = record_;
    const ConfigurationHandle card{r.token.configuration, r.token.card};
    if (!r.policy.primary_seeded) {
      const auto value = graph_.read_attribute(card, r.source.entity, {});
      if (value.status == PageEntityStatus::AVAILABLE) r.policy.primary(r.kind, value.value, now_());
    }
    if (!r.policy.activity_seeded && !r.source.trigger.empty()) {
      const auto value = graph_.read_attribute(card, r.source.trigger, {});
      if (value.status == PageEntityStatus::AVAILABLE) {
        r.policy.activity.observe(value.value, r.source.trigger.substr(0, 14) == "binary_sensor.",
                                  r.policy.connection);
        r.policy.activity_seeded = true;
      }
    }
  }
  PageEntityStateRuntime& graph_;
  PageImageTileRuntime<TileSlots>& tiles_;
  PageModalImageRuntime& images_;
  PageModalImageOrigin& origin_;
  PageExpandedImageEnvironment& environment_;
  Now now_;
  ConfigurationHandle preferred_;
  PageModalToken preload_;
  uint64_t attempted_asset_{0};
  uint32_t preload_check_{0}, preloaded_binding_{0}, preferred_closed_at_{0};
  Record record_;
  Cache cache_;
  bool retiring_{false};
  uint64_t serial_{0}, revision_{0};
};
}  // namespace espcontrol::pages
