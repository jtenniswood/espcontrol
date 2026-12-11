#pragma once

#include <algorithm>
#include <array>
#include <string>

#include "page_entity_state_runtime.h"
#include "page_image_environment.h"
#include "page_image_refresh_state.h"
#include "page_image_runtime.h"
#include "page_image_source_url.h"
#include "page_image_tile_policy.h"
#include "page_modal_image_runtime.h"
#include "timer_state_policy.h"

namespace espcontrol::pages {
struct PageImageTileSource {
  // Borrowed prepared metadata: clear the lease before its prepared bank retires.
  std::string_view entity, trigger;
  camera::RefreshMode refresh{camera::RefreshMode::OFF};
  uint32_t interval_ms{10000};
  bool fit{false}, show_age{false}, show_image_age{false};
};
class PageImageTileEnvironment : public PageImageEnvironment {
 public:
  virtual bool visible(PageBindingToken) const = 0;
  virtual bool expanded(PageBindingToken) const {
    return false;
  }
  virtual uint16_t maximum_source_side() const = 0;
};
enum class PageImageTileStatus : uint8_t { LOADING, UNAVAILABLE, READY };
struct PageImageRefreshTransfer {
  PageModalToken modal;
  uint64_t transfer{0};
};
struct PageImageTileSnapshot {
  bool bound{false}, pending{false}, can_open{false}, animated{false};
  PageImageTileStatus status{PageImageTileStatus::UNAVAILABLE};
  uint64_t asset{0};
  uint32_t age_seconds{UINT32_MAX};
};
// A fixed policy record per leased downloader, sharing the pool with cover art.
// Bind/unbind/observer work never allocates or starts I/O. Pump image maintenance,
// this maintenance, then the renderer, outside native/coordinator/LVGL dispatch.
template <size_t Slots>
class PageImageTileRuntime final : public PageEntityObserver {
 public:
  using Now = uint32_t (*)();
  using Epoch = int64_t (*)();
  PageImageTileRuntime(PageEntityStateRuntime& state, PageImageRuntime<Slots>& images,
                       PageImageTileEnvironment& environment, Now now, uint64_t first_transfer = 1, Epoch epoch = nullptr)
      : state_(state),
        images_(images),
        environment_(environment),
        now_(now),
        epoch_(epoch),
        next_transfer_(first_transfer) {}
  ~PageImageTileRuntime() override {
    retire();
  }
  bool available() const {
    return now_ && images_.available();
  }
  size_t bind(PageBindingToken token, PageImageTileSource source) {
    if (!available() || page_image_entity_kind(source.entity) == PageImageEntityKind::UNSUPPORTED)
      return Slots;
    size_t slot = Slots;
    for (size_t i = 0; i < Slots; ++i) {
      const auto& frame = previews_[i];
      if (frame.lease && images_.parked(i) == frame.lease && images_.vacant(i) &&
          frame.card.generation == token.configuration && frame.card.index == token.card &&
          frame.endpoint == environment_.endpoint_generation() && images_.bind(i, token)) {
        slot = i;
        break;
      }
    }
    if (slot == Slots) slot = images_.acquire(token);
    if (slot == Slots) return Slots;
    auto& r = records_[slot];
    if (same(r.token, token)) return slot;
    reset(r);
    r.token = token;
    r.source = source;
    r.kind = page_image_entity_kind(source.entity);
    r.started = now_();
    r.endpoint = environment_.endpoint_generation();
    configure_policy(r);
    r.options.cover = !source.fit;
    r.options.retain_completed = true;
    r.options.priority = PageImagePriority::TILE;
    r.dirty = r.forced = true;
    return slot;
  }
  struct PreloadTile {
    PageBindingToken token;
    uint64_t asset{0};
    uint32_t completed_at{0};
    std::string_view entity, url;
    const PageImageRevision* picture{nullptr};
    bool fit{false};
  };
  PreloadTile preload_candidate(ConfigurationHandle preferred) const {
    PreloadTile selected;
    for (size_t i = 0; i < Slots; ++i) {
      const auto& r = records_[i];
      if (!r.token.binding || !environment_.visible(r.token)) continue;
      const auto tile = snapshot_at(i, r.token);
      if (tile.pending || tile.status == PageImageTileStatus::LOADING) return {};
      if (tile.status != PageImageTileStatus::READY || tile.animated || r.dirty || r.selected.empty()) continue;
      if (!selected.asset || (preferred.generation == r.token.configuration && preferred.index == r.token.card))
        selected = {r.token, tile.asset, r.policy.last_tile_completed, r.source.entity, r.selected, &r.policy.picture, r.source.fit};
    }
    return selected;
  }
  // Admission hint for the demanded source: a hidden card seeds independent
  // policy, while failure to transfer an existing tile must fail/retry safely.
  bool has_tile(ConfigurationHandle card) const {
    for (size_t slot = 0; slot < Slots; ++slot) {
      const auto token = records_[slot].token;
      if (token.binding && token.configuration == card.generation && token.card == card.index &&
          images_.owns(slot, token))
        return true;
    }
    return false;
  }
  // The demanded expanded observer must already own `state` before this call:
  // it may receive a new report during synchronous cancellation. The stable
  // modal origin outlives any transfer; no configuration bytes are borrowed.
  PageImageRefreshTransfer begin_expanded(PageModalToken modal, PageModalImageOrigin& origin,
                                          PageImageRefreshState& state) {
    if (!available() || !next_transfer_ || !PageModalImageIdentity::eligible(modal) || !origin.valid(modal))
      return {};
    abandon_expired();
    if (expanded_.id.transfer) return {};
    size_t slot = Slots;
    for (size_t i = 0; i < Slots; ++i)
      if (records_[i].token.binding && records_[i].token.configuration == modal.configuration &&
          records_[i].token.card == modal.card && images_.owns(i, records_[i].token)) {
        slot = i;
        break;
      }
    if (slot == Slots) return {};  // A direct hidden-card request has no tile policy.
    auto& r = records_[slot];
    synchronize(r);
    seed(r);
    const auto image = images_.snapshot(slot, r.token);
    const auto id = PageImageRefreshTransfer{modal, next_transfer_++};
    expanded_ = {id,
                 r.token,
                 &origin,
                 r.serial,
                 now_() + 1000,
                 (image.pending && !r.request_scheduled) || !image.ready || r.stale_unavailable || r.retry};
    state = r.policy;
    state.source_dirty = state.expanded_completed = state.expanded_success = false;
    state.schedule.in_flight = false;
    state.schedule.enter_expanded(now_(), state.activity.on(state.connection));
    r.request_scheduled = false;
    // Export and delegate before cancel, so a reentrant fresh report reaches
    // the demanded owner rather than being lost in the old tile record.
    images_.cancel_request(slot, r.token, true);
    if (!transfer_matches(id) || !origin.valid(modal)) {
      abandon_expired();
      return {};
    }
    return id;
  }
  // Pause other in-flight tiles before admitting the larger modal transfer.
  // The scene also marks the covered grid invisible/expanded so no new work or
  // hidden activity window starts until the overlay closes.
  bool defer_for_expanded(PageModalToken modal, PageModalImageOrigin& origin) {
    if (!now_ || !PageModalImageIdentity::eligible(modal) || !origin.valid(modal)) return false;
    for (size_t slot = 0; slot < Slots; ++slot) {
      if (!origin.valid(modal)) return false;
      auto& r = records_[slot];
      const auto token = r.token;
      if (!token.binding || delegated(r) || !images_.owns(slot, token) ||
          !images_.snapshot(slot, token).pending)
        continue;
      r.policy.schedule.in_flight = false;
      r.deferred_scheduled |= r.request_scheduled;
      r.request_scheduled = false;
      r.retry = true;
      r.deadline = now_() + 1000;
      r.dirty = r.forced = true;
      images_.cancel_request(slot, token, true);
      // No old record/configuration is accessed after external cancellation.
    }
    return origin.valid(modal);
  }
  PageBindingToken expanded_tile(PageImageRefreshTransfer id) const {
    return transfer_matches(id) && expanded_.origin && expanded_.origin->valid(id.modal) ? expanded_.tile
                                                                                         : PageBindingToken{};
  }
  bool end_expanded(PageImageRefreshTransfer id, const PageImageRefreshState& state) {
    if (!transfer_matches(id)) return false;
    const auto slot = expanded_slot();
    if (slot == Slots) return false;
    const auto transfer = expanded_;
    expanded_ = {};  // Modal retirement has already revoked the opening token.
    auto& r = records_[slot];
    const auto old_deadline = r.deadline;
    const bool admitted_wait = r.admission_failed && r.waiting;
    r.policy = state;
    r.policy.schedule.leave_expanded();
    if (r.policy.expanded_completed) r.deferred_scheduled = false;
    const auto image = images_.snapshot(slot, r.token);
    r.forced |= transfer.retry_tile || !image.ready || r.stale_unavailable || r.policy.tile_invalidated;
    r.dirty |= r.policy.source_dirty || r.forced || r.policy.picture.tile_dirty();
    r.retry = r.policy.camera_errors > 0 || transfer.retry_tile || r.policy.tile_invalidated;
    r.failure_seen = r.cancelled_unavailable = false;
    if (r.retry) {
      r.deadline = r.policy.camera_errors ? r.policy.camera_retry_after
                   : r.policy.expanded_completed && r.policy.expanded_success
                       ? r.policy.schedule.last_completed + 1000
                       : transfer.retry_after;
      if (r.policy.source_dirty && static_cast<int32_t>(r.policy.source_changed_at + 1000 - r.deadline) > 0)
        r.deadline = r.policy.source_changed_at + 1000;
    } else if (r.policy.source_dirty) {
      r.deadline = r.policy.source_changed_at + 1000;
      r.waiting = true;
    } else if (!r.admission_failed)
      r.waiting = false;
    if (admitted_wait && static_cast<int32_t>(old_deadline - r.deadline) > 0) r.deadline = old_deadline;
    r.stale_unavailable |= r.policy.unavailable || r.policy.camera_errors > 0 || r.policy.tile_invalidated;
    ++revision_;
    return true;
  }
  void unbind(PageBindingToken token) {
    const auto slot = find(token);
    if (slot == Slots) return;
    const bool owned = images_.bound_to(slot, token);
    const auto& r = records_[slot];
    // Configuration/card identifies immutable entity metadata. Keep only the
    // decoded surface in its existing slot after the view has detached it.
    const bool keep = owned && token.page != 0 && r.kind == PageImageEntityKind::CAMERA &&
                      !r.geometry_stale && !r.stale_unavailable && !r.policy.unavailable &&
                      r.endpoint == environment_.endpoint_generation();
    Preview frame{{token.configuration, token.card}, r.options, r.endpoint};
    reset(records_[slot]);
    if (keep && images_.park(slot, token, frame.lease, true)) {
      previews_[slot] = frame;
    } else if (owned && images_.bound_to(slot, token)) {
      images_.unbind(slot);
    }
  }
  void retire() {
    for (size_t slot = 0; slot < Slots; ++slot)
      if (records_[slot].token.binding) unbind(records_[slot].token);
    for (size_t slot = 0; slot < Slots; ++slot) images_.discard(slot, previews_[slot].lease);
  }
  size_t find(PageBindingToken token) const {
    for (size_t slot = 0; slot < Slots; ++slot)
      if (same(records_[slot].token, token)) return slot;
    return Slots;
  }
  void size(PageBindingToken token, uint16_t width, uint16_t height, uint32_t background = 0) {
    const auto slot = find(token);
    if (slot == Slots) return;
    auto& r = records_[slot];
    if (r.options.width == width && r.options.height == height &&
        (!r.source.fit || r.options.background == background))
      return;
    const auto& frame = previews_[slot];
    if (frame.lease && images_.parked(slot) == frame.lease) {
      const auto& old = frame.options;
      if (width == old.width && height == old.height && old.cover == !r.source.fit &&
          (!r.source.fit || background == old.background) && frame.endpoint == environment_.endpoint_generation()) {
        if (images_.adopt(slot, token, frame.lease)) {
          // The preview is already complete. Only the fresh request should
          // advance the tile's completion time and refresh schedule.
          r.handled_asset = images_.snapshot(slot, token).asset;
          seed(r);
        }
      } else {
        images_.discard(slot, frame.lease);
      }
    }
    r.geometry_stale = r.options.width && r.options.height;
    r.options.width = width;
    r.options.height = height;
    r.options.background = background;
    r.dirty = r.forced = true;
    r.waiting = false;
    ++revision_;
  }
  PageImageTileSnapshot snapshot(PageBindingToken token) const {
    return snapshot_at(find(token), token);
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
    abandon_expired();
    for (auto& r : records_) {
      if (!r.token.binding || r.token.configuration != generation || delegated(r)) continue;
      synchronize(r);
      if (entity == r.source.entity) {
        if (attribute.empty()) {
          observe_primary(r, value);
          continue;
        }
        if (attribute == "entity_picture") {
          r.policy.picture_update(now_());
          r.dirty = true;
          if (!r.admission_failed) r.waiting = false;
        } else if (attribute == "access_token" && r.policy.token_update(value, previous, now_())) {
          r.dirty = true;
          if (!r.admission_failed) r.waiting = false;
        }
      } else if (attribute.empty() && !r.source.trigger.empty() && entity == r.source.trigger) {
        r.policy.trigger(value, r.source.trigger.substr(0, 14) == "binary_sensor.", now_(),
                         environment_.visible(r.token));
      }
    }
  }
  void refresh() {
    for (size_t slot = 0; slot < Slots; ++slot) {
      auto& r = records_[slot];
      if (!r.token.binding || delegated(r) || !images_.owns(slot, r.token) ||
          !environment_.visible(r.token) || environment_.expanded(r.token))
        continue;
      r.dirty = r.forced = true;
    }
  }
  void loop() {
    if (!now_) return;
    abandon_expired();
    for (size_t slot = 0; slot < Slots; ++slot) {
      maintain(slot);
      auto& r = records_[slot];
      if (!r.token.binding) continue;
      const auto surface = snapshot_at(slot, r.token);
      if (surface.status != r.status || surface.age_seconds != r.age_seconds) {
        r.status = surface.status;
        r.age_seconds = surface.age_seconds;
        ++revision_;
      }
    }
  }

 private:
  struct Preview {
    ConfigurationHandle card;
    PageImageOptions options;
    uint32_t endpoint{0};
    uint64_t lease{0};
  };
  struct Record {
    PageBindingToken token;
    PageImageTileSource source;
    PageImageEntityKind kind{PageImageEntityKind::UNSUPPORTED};
    PageImageOptions options;
    PageImageRefreshState policy;
    std::string selected;
    uint64_t serial{0}, handled_asset{0};
    int64_t image_epoch{0}, requested_image_epoch{0}, applied_image_epoch{0};
    uint32_t started{0}, deadline{0}, endpoint{0}, age_seconds{UINT32_MAX};
    PageImageTileStatus status{PageImageTileStatus::LOADING};
    bool dirty{false}, forced{false}, stale_unavailable{false}, cancelled_unavailable{false};
    bool request_scheduled{false}, deferred_scheduled{false}, failure_seen{false}, waiting{false},
        retry{false}, geometry_stale{false}, admission_failed{false}, exhausted{false};
  };
  struct Expanded {
    PageImageRefreshTransfer id;
    PageBindingToken tile;
    PageModalImageOrigin* origin{nullptr};
    uint64_t serial{0};
    uint32_t retry_after{0};
    bool retry_tile{false};
  };
  bool delegated(const Record& r) const {
    return expanded_.id.transfer && expanded_.serial == r.serial && same(expanded_.tile, r.token);
  }
  size_t expanded_slot() const {
    const auto slot = find(expanded_.tile);
    return slot < Slots && delegated(records_[slot]) && images_.owns(slot, expanded_.tile) ? slot : Slots;
  }
  bool transfer_matches(PageImageRefreshTransfer id) const {
    return id.transfer && id.transfer == expanded_.id.transfer &&
           PageModalImageIdentity::same(id.modal, expanded_.id.modal) && expanded_slot() != Slots;
  }
  void configure_policy(Record& r) {
    r.policy.connection = state_.connection_generation();
    r.policy.schedule.mode =
        r.kind == PageImageEntityKind::CAMERA ? r.source.refresh : camera::RefreshMode::OFF;
    if (r.policy.schedule.mode == camera::RefreshMode::ACTIVITY &&
        !page_image_trigger_valid(r.source.trigger))
      r.policy.schedule.mode = camera::RefreshMode::OFF;
    r.policy.schedule.interval_ms =
        r.source.interval_ms == 5000 || r.source.interval_ms == 30000 ? r.source.interval_ms : 10000;
  }
  void abandon_expired() {
    if (!expanded_.id.transfer) return;
    const auto slot = expanded_slot();
    if (slot != Slots && expanded_.origin && expanded_.origin->valid(expanded_.id.modal)) return;
    expanded_ = {};
    if (slot == Slots) return;
    auto& r = records_[slot];
    r.policy = {};
    configure_policy(r);
    r.policy.tile_invalidated = r.stale_unavailable = true;
    r.dirty = r.forced = true;
    r.policy.camera_errors = 0;
    r.retry = r.failure_seen = r.cancelled_unavailable = r.request_scheduled = false;
    if (!r.admission_failed) r.waiting = false;
    ++revision_;
  }
  static bool same(PageBindingToken a, PageBindingToken b) {
    return a.binding && a.configuration == b.configuration && a.binding == b.binding && a.page == b.page &&
           a.card == b.card && a.shell == b.shell && a.back == b.back;
  }
  static bool due(uint32_t now, uint32_t deadline) {
    return static_cast<int32_t>(now - deadline) >= 0;
  }
  void reset(Record& r) {
    if (delegated(r)) expanded_ = {};
    auto selected = std::move(r.selected);
    selected.clear();
    r = {};
    r.selected = std::move(selected);
    r.serial = ++serial_;
    ++revision_;
  }
  void synchronize(Record& r) {
    if (!r.policy.synchronize(state_.connection_generation())) return;
    r.policy.camera_errors = 0;
    r.retry = r.waiting = r.failure_seen = false;
    r.policy.last_tile_completed = 0;
    r.forced = r.dirty = true;
    r.policy.schedule.in_flight = false;
  }
  void observe_primary(Record& r, std::string_view value) {
    if (r.source.show_image_age && r.kind == PageImageEntityKind::IMAGE)
      r.image_epoch = timer_state::parse_finish(value);
    const auto update = r.policy.primary(r.kind, value, now_());
    if (update == PageImagePrimaryUpdate::IGNORED) return;
    const bool unavailable = update == PageImagePrimaryUpdate::UNAVAILABLE;
    const bool recovered = update == PageImagePrimaryUpdate::RECOVERED;
    if (unavailable) {
      r.stale_unavailable = true;
      r.retry = r.waiting = false;
    }
    if (recovered) {
      r.policy.camera_errors = 0;
      r.policy.last_tile_completed = 0;
      r.retry = r.failure_seen = r.cancelled_unavailable = false;
      if (!r.admission_failed) r.waiting = false;
      r.forced = true;
    }
    r.policy.picture_event = false;
    r.dirty = true;
    if (!r.admission_failed) r.waiting = false;
    ++revision_;
  }
  void seed(Record& r) {
    const ConfigurationHandle card{r.token.configuration, r.token.card};
    if (!r.policy.primary_seeded) {
      const auto value = state_.read_attribute(card, r.source.entity, {});
      if (value.status == PageEntityStatus::AVAILABLE) observe_primary(r, value.value);
    }
    if (!r.policy.activity_seeded && !r.source.trigger.empty()) {
      const auto value = state_.read_attribute(card, r.source.trigger, {});
      if (value.status == PageEntityStatus::AVAILABLE) {
        r.policy.activity.observe(value.value, r.source.trigger.substr(0, 14) == "binary_sensor.",
                                  r.policy.connection);
        r.policy.activity_seeded = true;
      }
    }
  }
  bool clear_lease(size_t slot, PageBindingToken token, uint64_t serial) {
    images_.unbind(slot);
    auto& r = records_[slot];
    if (r.serial != serial || !same(r.token, token) || !images_.vacant(slot)) return false;
    return images_.bind(slot, token);
  }
  std::string source_url(const Record& r) {
    return page_image_select_source(state_, {r.token.configuration, r.token.card}, r.source.entity, r.kind,
                                    r.policy.picture_event, environment_.base_url());
  }
  PageImageTileSnapshot snapshot_at(size_t slot, PageBindingToken token) const {
    if (slot == Slots || !images_.owns(slot, token)) return {};
    const auto& r = records_[slot];
    const auto image = images_.snapshot(slot, token);
    PageImageTileSnapshot result{true, image.pending, image.ready || !r.selected.empty()};
    if (r.exhausted || r.policy.unavailable || r.stale_unavailable ||
        (image.failed && (!r.request_scheduled || !image.ready)))
      return result;
    if (r.endpoint == environment_.endpoint_generation() && !r.geometry_stale && image.ready) {
      result.status = PageImageTileStatus::READY;
      result.asset = image.asset;
      result.animated = image.animated;
      if (r.source.show_age && r.policy.last_tile_completed) {
        const auto elapsed = (now_() - r.policy.last_tile_completed) / 1000;
        result.age_seconds = elapsed < 60 ? elapsed : elapsed - elapsed % 60;
      } else if (r.source.show_image_age && epoch_ && r.applied_image_epoch > 0) {
        const auto elapsed = epoch_() - r.applied_image_epoch;
        if (elapsed >= 0 && elapsed < UINT32_MAX)
          result.age_seconds = static_cast<uint32_t>(elapsed < 60 ? elapsed : elapsed - elapsed % 60);
      }
      return result;
    }
    if (!r.admission_failed && (image.pending || !due(now_(), r.started + 45000)))
      result.status = PageImageTileStatus::LOADING;
    return result;
  }
  void maintain(size_t slot) {
    auto& r = records_[slot];
    const auto token = r.token;
    const auto serial = r.serial;
    if (!token.binding) {
      const auto& frame = previews_[slot];
      if (frame.lease && images_.vacant(slot) && images_.parked(slot) == frame.lease &&
          frame.endpoint != environment_.endpoint_generation())
        images_.discard(slot, frame.lease);
      if (r.selected.capacity()) std::string().swap(r.selected);
      return;
    }
    if (!images_.owns(slot, token)) {
      const bool owned = images_.bound_to(slot, token);
      reset(r);
      if (owned) images_.unbind(slot);
      return;
    }
    if (delegated(r)) return;
    synchronize(r);
    seed(r);
    if (!images_.current_binding(slot, token)) return;
    const auto now = now_();
    if (r.endpoint != environment_.endpoint_generation() || r.geometry_stale) {
      if (!clear_lease(slot, token, serial)) return;
      r.endpoint = environment_.endpoint_generation();
      r.geometry_stale = false;
      r.handled_asset = 0;
      r.policy.last_tile_completed = 0;
      r.failure_seen = false;
      r.dirty = r.forced = true;
    }
    if (r.policy.unavailable) {
      if (!r.cancelled_unavailable) {
        r.cancelled_unavailable = true;
        r.policy.schedule.in_flight = false;
        r.request_scheduled = r.deferred_scheduled = false;
        images_.cancel_request(slot, token, true);
      }
      return;
    }
    const auto image = images_.snapshot(slot, token);
    if (image.ready && !image.pending && !image.failed && image.asset != r.handled_asset) {
      r.handled_asset = image.asset;
      r.policy.picture.tile_applied = r.policy.picture.tile_requested;
      r.applied_image_epoch = r.requested_image_epoch;
      r.policy.tile_succeeded(now);
      r.stale_unavailable = r.admission_failed = r.failure_seen = r.retry = false;
      // A successful initial or source-driven fetch also satisfies a periodic
      // refresh. Keep activity edges independent of the initial tile load.
      if (r.policy.schedule.open &&
          (r.request_scheduled || r.policy.schedule.mode == camera::RefreshMode::PERIODIC))
        r.policy.schedule.finished(now, true);
      r.request_scheduled = false;
      ++revision_;
    }
    if (image.failed && !r.failure_seen) {
      r.failure_seen = true;
      if (r.request_scheduled && r.policy.schedule.open)
        r.policy.schedule.finished(now, false);
      else {
        r.policy.camera_failed(now);
        r.retry = true;
        r.deadline = r.policy.camera_retry_after;
        r.dirty = r.forced = r.stale_unavailable = true;
      }
      ++revision_;
    }
    const bool visible = environment_.visible(token), expanded = environment_.expanded(token);
    if (!visible) {
      r.policy.schedule.close();
      if (image.pending && r.request_scheduled) {
        r.request_scheduled = false;
        images_.cancel_request(slot, token, true);
      }
      return;
    }
    if (r.policy.schedule.mode != camera::RefreshMode::OFF && !r.policy.schedule.open) {
      r.policy.schedule.begin(now, false);
      if (image.ready && r.policy.last_tile_completed)
        r.policy.schedule.finished(r.policy.last_tile_completed, true);
    }
    if (expanded) return;
    if (r.retry && !due(now, r.deadline)) return;
    if (r.retry) {
      r.retry = false;
      r.dirty = r.forced = true;
    }
    if (r.waiting && !due(now, r.deadline)) return;
    r.waiting = false;
    // Image revisions coalesce until completion. Only a camera source report
    // can replace a pending transfer, so avoid rebuilding its URL on every tick.
    if (image.pending && (r.kind == PageImageEntityKind::IMAGE || !r.dirty)) return;
    // A changed camera URL replaces the outstanding job, including its
    // schedule ownership. Otherwise activity refresh can stay in flight forever.
    const bool scheduled = (image.pending && r.request_scheduled) ||
                           (r.deferred_scheduled && r.policy.schedule.open) ||
                           (!r.dirty && !r.forced && r.policy.schedule.due(now, true));
    const bool revision_dirty = r.kind == PageImageEntityKind::IMAGE && r.policy.picture.tile_dirty();
    if (!r.dirty && !r.forced && !scheduled && !revision_dirty) return;
    if (!r.options.width || !r.options.height) return;
    auto url = source_url(r);
    if (url.empty()) {
      r.waiting = true;
      r.deadline = now + 2000;
      return;
    }
    const bool changed = url != r.selected;
    if (r.kind == PageImageEntityKind::IMAGE && image.ready && !revision_dirty && !r.forced) {
      r.selected = std::move(url);
      r.dirty = false;
      return;
    }
    if (image.pending && !changed) {
      r.dirty = false;  // A forced refresh still runs after the current request.
      return;
    }
    if (!scheduled && !r.forced && !revision_dirty && !changed && image.ready &&
        r.policy.camera_errors == 0 && r.policy.last_tile_completed &&
        static_cast<uint32_t>(now - r.policy.last_tile_completed) < 30000) {
      r.dirty = false;
      return;
    }
    if (!environment_.request_allowed(r.options.width, r.options.height)) {
      for (size_t i = 0; i < Slots; ++i)
        if (images_.vacant(i)) images_.discard(i, previews_[i].lease);
      r.admission_failed = true;
      r.waiting = true;
      r.deadline = now + 2000;
      return;
    }
    if (!images_.requestable()) {
      r.exhausted = true;
      return;
    }
    r.selected = url;
    r.options.max_source_dimension =
        page_image_size_source(url, r.options.width, r.options.height, environment_.maximum_source_side());
    r.policy.picture.tile_requested = r.policy.picture.latest;
    r.requested_image_epoch = r.image_epoch;
    r.failure_seen = r.dirty = r.forced = r.admission_failed = false;
    r.request_scheduled = scheduled;
    r.deferred_scheduled = false;
    if (scheduled) r.policy.schedule.started();
    images_.request(slot, token, url, r.options);
    // External start/cancel can replace the scene. Never use borrowed config,
    // packed graph bytes or this record's old role after the request call.
  }
  PageEntityStateRuntime& state_;
  PageImageRuntime<Slots>& images_;
  PageImageTileEnvironment& environment_;
  Now now_;
  Epoch epoch_;
  std::array<Record, Slots> records_{};
  std::array<Preview, Slots> previews_{};
  uint64_t revision_{0}, serial_{0}, next_transfer_{1};
  Expanded expanded_;
};
}  // namespace espcontrol::pages
