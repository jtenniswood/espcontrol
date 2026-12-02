#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

#include "page_renderer_runtime.h"

namespace espcontrol::pages {
enum class PageImagePriority : uint8_t { BACKGROUND, TILE, COVER_ART, MODAL };
struct PageImageOptions {
  uint16_t width{0}, height{0};
  uint32_t background{0};
  bool cover{true}, retain_completed{false};
  PageImagePriority priority{PageImagePriority::COVER_ART};
  uint16_t max_source_dimension{0};
  uint64_t cover_player{0}, cover_track{0};
};
struct PageImageSnapshot {
  bool ready{false}, pending{false}, failed{false}, cached{false}, resource_failure{false};
  bool animated{false};
  uint64_t asset{0};
};

class PageImageFrames {
 public:
  virtual ~PageImageFrames() = default;
  virtual bool image_visible(size_t slot) const = 0;
  virtual bool image_screen_active(size_t slot) const = 0;
  virtual void image_redraw(size_t slot) = 0;
};

class PageImageRequests {
 public:
  using Receive = void (*)(void*, size_t, uint64_t, bool, bool);
  virtual ~PageImageRequests() = default;
  // A component pool has one live runtime owner. Still-only test transports
  // need no frame callbacks; concrete animated transports enforce exclusivity.
  virtual bool claim_frames(PageImageFrames&) {
    return true;
  }
  virtual void release_frames(PageImageFrames&) {}
  // Main-loop maintenance only. start copies URL bytes before returning; it
  // may allocate transfer storage and may deliver/reenter synchronously.
  virtual bool start(size_t slot, uint64_t request, std::string_view url, PageImageOptions, void* owner,
                     Receive) = 0;
  // Read only while delivering the current stamped completion. A local
  // allocation refusal does not imply that the image source became invalid.
  virtual bool resource_failure(size_t) const { return false; }
  // Classification of the surface delivered by a successful completion.
  virtual bool image_is_animated(size_t) const { return false; }
  virtual bool wants_next_cover() const { return false; }
  virtual void prepare_next_cover(size_t, uint64_t, uint64_t) {}
  // Retire the token before calling cancel: cancellation may deliver a result.
  virtual void cancel(size_t slot) = 0;
  // The caller has detached the old LVGL source. Defer surface cleanup until
  // maintenance, outside allocation-free navigation/configuration retirement.
  virtual void release_surface(size_t slot) = 0;
};
class PageImageOrigin {
 public:
  virtual ~PageImageOrigin() = default;
  // Read-only full binding identity (renderer.bound), not the input/navigation
  // reentrancy gate (renderer.valid), because bind/paint runs inside that gate.
  virtual bool valid(PageBindingToken) const = 0;
  // A published GIF frame changes pixels in an existing surface.
  virtual void redraw_frame(PageBindingToken) {}
  virtual bool visible(PageBindingToken token) const {
    return valid(token);
  }
  virtual bool screen_active(PageBindingToken token) const {
    return valid(token);
  }
  virtual bool connected() const = 0;
  virtual uint32_t connection_generation() const = 0;
};

struct PageBindingImageIdentity {
  static bool active(PageBindingToken token) {
    return token.binding != 0;
  }
  static bool eligible(PageBindingToken token) {
    return active(token) && !token.back;
  }
  static bool same(PageBindingToken a, PageBindingToken b) {
    return active(a) && a.configuration == b.configuration && a.binding == b.binding && a.page == b.page &&
           a.card == b.card && a.shell == b.shell && a.back == b.back;
  }
};

// A parked pixel identity survives the binding that originally requested it.
template <bool Enabled>
struct PageImageParkingSlot {};
template <>
struct PageImageParkingSlot<true> {
  uint64_t parked{0};
};

// One fixed lease per prepared image slot, not per configured card. Grid binding
// is the default identity; the modal specialization uses an admitted opening.
// Only value tokens are kept; no URL, configuration, entity or widget is borrowed.
// The view detaches its image source BEFORE unbind/suspend/config retirement.
template <size_t Slots, typename Token = PageBindingToken, typename Origin = PageImageOrigin,
          typename Identity = PageBindingImageIdentity, bool Parking = true>
class PageImageRuntime final : public PageImageFrames {
 public:
  static_assert(Slots > 0 && Slots <= UINT16_MAX);
  PageImageRuntime(PageImageRequests& requests, Origin& origin, uint64_t first_request = 1)
      : requests_(requests), origin_(origin), next_request_(first_request) {
    observing_ = requests_.claim_frames(*this);
  }
  ~PageImageRuntime() {
    stopping_ = true;
    requests_.release_frames(*this);
    retire();
    cleanup();
  }
  PageImageRuntime(const PageImageRuntime&) = delete;
  PageImageRuntime& operator=(const PageImageRuntime&) = delete;

  bool available() const {
    return observing_ && !stopping_;
  }
  bool requestable() const {
    return available() && !retiring_ && next_request_ != 0;
  }

  // Shared card-image pool: media artwork and future camera/static drivers use
  // the same leases. A physical display shell need not equal its image slot.
  // Slots is the exhaustion sentinel; callers keep their normal fallback UI.
  size_t acquire(Token binding) {
    if (!observing_ || stopping_ || retiring_ || !origin_.valid(binding) || !Identity::eligible(binding))
      return Slots;
    for (size_t i = 0; i < Slots; ++i)
      if (same(slots_[i].binding, binding)) return i;
    if constexpr (std::is_same_v<Token, PageBindingToken>) {
      // Prefer empty grid slots; a visible card can evict a parked preview.
      for (size_t i = 0; i < Slots; ++i)
        if (vacant(i) && !parked(i) && bind(i, binding)) return i;
    }
    for (size_t i = 0; i < Slots; ++i) {
      if (!vacant(i)) continue;
      if constexpr (std::is_same_v<Token, PageBindingToken>) discard(i, parked(i));
      if (bind(i, binding)) return i;
    }
    return Slots;
  }

  // A tap can claim the same background transfer before it has finished.
  // Keep its request ID so late completions still go through the normal fence.
  bool claim_preload(size_t slot, Token previous, Token opening) {
    if (!bound_to(slot, previous) || !origin_.valid(opening) || !origin_.connected() ||
        slots_[slot].connection != origin_.connection_generation()) return false;
    auto& s = slots_[slot];
    if (!s.state.pending && !s.state.ready) return false;
    ++s.change;
    s.binding = opening;
    return true;
  }
  bool bind(size_t slot, Token binding) {
    if (!observing_ || stopping_ || retiring_ || slot >= Slots || !origin_.valid(binding) ||
        !Identity::eligible(binding))
      return false;
    if constexpr (Parking) {
      auto& s = slots_[slot];
      if (s.parked && !Identity::active(s.binding) && s.connection == origin_.connection_generation()) {
        ++s.change;
        s.binding = binding;  // Pixels stay hidden until explicit key-checked adoption.
        return true;
      }
    }
    unbind(slot);
    // Cancellation may have bound a newer card. Preserve that replacement.
    if (Identity::active(slots_[slot].binding)) return false;
    slots_[slot].binding = binding;
    slots_[slot].connection = origin_.connection_generation();
    return true;
  }
  void unbind(size_t slot) {
    if (slot >= Slots) return;
    auto& s = slots_[slot];
    const bool owned = Identity::active(s.binding) || s.request != 0 || parked(slot) != 0;
    ++s.change;
    s.binding = {};
    clear_parking(s);
    s.request = 0;
    s.state = {};
    if (!owned) return;
    s.release = true;
    ++revision_;
    requests_.cancel(slot);
  }
  // Stop current transfer ownership without releasing an attached completed
  // surface. Policy may hide it; unbind still authorizes deferred pixel release.
  bool cancel_request(size_t slot, Token binding, bool retain_completed = true) {
    if (slot >= Slots || !bound_to(slot, binding)) return false;
    auto& s = slots_[slot];
    ++s.change;
    s.request = 0;
    const auto previous = parked(slot) ? PageImageSnapshot{} : s.state;
    if (parked(slot)) {
      clear_parking(s);
      s.release = true;
    }
    s.state = retain_completed && previous.ready
                  ? PageImageSnapshot{true, false, false, previous.cached, false, previous.animated, previous.asset}
                  : PageImageSnapshot{};
    ++revision_;
    requests_.cancel(slot);
    return true;
  }
  // Detach the view before parking. Admission may already be revoked during
  // real modal retirement, so exact binding + live connection is sufficient.
  // Publish the id before cancel can reenter; caller must preserve a replacement.
  bool park(size_t slot, Token binding, uint64_t& id, bool camera_preview = false) {
    id = 0;
    if constexpr (!Parking)
      return false;
    else {
      if (!available() || retiring_ || slot >= Slots || !bound_to(slot, binding) || !origin_.connected() ||
          slots_[slot].connection != origin_.connection_generation() || next_request_ == 0)
        return false;
      auto& s = slots_[slot];
      if (s.parked || !s.state.ready || (camera_preview ? s.state.animated : s.state.pending) || s.state.failed || !s.state.asset) return false;
      const auto change = ++s.change;
      id = s.parked = next_request_++;
      s.state.pending = false;
      s.binding = {};
      s.request = 0;
      s.release = false;
      ++revision_;
      requests_.cancel(slot);
      return s.change == change && s.parked == id;
    }
  }
  uint64_t parked(size_t slot) const {
    if constexpr (Parking)
      return slot < Slots ? slots_[slot].parked : 0;
    else {
      (void)slot;
      return 0;
    }
  }
  bool adopt(size_t slot, Token binding, uint64_t id) {
    if constexpr (!Parking) {
      (void)slot;
      (void)binding;
      (void)id;
      return false;
    } else {
      if (!id || parked(slot) != id || !current(slot, binding)) return false;
      auto& s = slots_[slot];
      ++s.change;
      s.parked = 0;
      s.state.cached = true;
      ++revision_;
      return true;
    }
  }
  bool discard(size_t slot, uint64_t id) {
    if constexpr (!Parking) {
      (void)slot;
      (void)id;
      return false;
    } else {
      if (!id || parked(slot) != id) return false;
      auto& s = slots_[slot];
      ++s.change;
      s.parked = 0;
      s.state = {};
      s.release = true;
      ++revision_;
      return true;
    }
  }
  void retire() {
    if (retiring_) return;
    retiring_ = true;
    for (size_t i = 0; i < Slots; ++i) unbind(i);
    retiring_ = false;
  }
  // Called only from loop maintenance after all page owners have activated.
  // A fresh URL comes from the current graph; the transport owns any copy.
  bool request(size_t slot, Token binding, std::string_view url, PageImageOptions options) {
    if (stopping_ || retiring_ || !current(slot, binding) || url.empty() || options.width == 0 ||
        options.height == 0 || next_request_ == 0)
      return false;
    auto& s = slots_[slot];
    const uint64_t change = ++s.change;
    const auto completed = parked(slot) ? PageImageSnapshot{} : s.state;
    if (parked(slot)) {
      clear_parking(s);
      s.state = {};
      s.release = true;
    }
    const uint64_t previous = s.request;
    s.request = 0;
    if (previous != 0) requests_.cancel(slot);
    // A cancel callback may have rebound the slot or retired configuration.
    if (s.change != change || !current(slot, binding)) return false;
    release(slot);
    if (s.change != change || !current(slot, binding)) return false;
    const uint64_t request = next_request_++;
    s.request = request;
    const bool retain = options.retain_completed && completed.ready;
    s.state = {retain, true, false, retain && completed.cached, false, retain && completed.animated,
               retain ? completed.asset : 0};
    ++revision_;
    const bool accepted = requests_.start(slot, request, url, options, this, receive);
    if (s.request != request || !current(slot, binding)) return false;
    // Synchronous success/error is authoritative even if a transport returned
    // false after delivering. Never overwrite a completed or replacement lease.
    if (!accepted && s.state.pending) {
      s.state.pending = false;
      s.state.failed = true;
      ++revision_;
    }
    return accepted || !s.state.failed;
  }
  bool vacant(size_t slot) const {
    return slot < Slots && !Identity::active(slots_[slot].binding);
  }
  bool bound_to(size_t slot, Token binding) const {
    return slot < Slots && same(slots_[slot].binding, binding);
  }
  bool owns(size_t slot, Token binding) const {
    return bound_to(slot, binding) && origin_.valid(binding);
  }
  bool current_binding(size_t slot, Token binding) const {
    return current(slot, binding);
  }
  PageImageSnapshot snapshot(size_t slot, Token binding) const {
    return current(slot, binding) && !parked(slot) ? slots_[slot].state : PageImageSnapshot{};
  }
  void loop() {
    for (size_t i = 0; i < Slots; ++i) {
      auto& s = slots_[i];
      if (parked(i) && (!origin_.connected() || s.connection != origin_.connection_generation()))
        discard(i, parked(i));
      if (Identity::active(s.binding) && !current(i, s.binding)) {
        const bool had_request = s.request != 0;
        s.request = 0;
        s.state = {};
        s.connection = origin_.connection_generation();
        if (had_request) {
          ++s.change;
          ++revision_;
          requests_.cancel(i);
        }
        // Keep the value binding for reconnect. The visible source may still
        // be attached; only an explicit unbind authorizes surface release.
      }
      release(i);
    }
  }
  bool wants_next_cover(size_t slot) const {
    return requests_.wants_next_cover() && image_visible(slot);
  }
  void prepare_next_cover(size_t slot, uint64_t player, uint64_t track) {
    requests_.prepare_next_cover(slot, player, track);
  }
  bool image_visible(size_t slot) const override {
    return slot < Slots && !parked(slot) && current(slot, slots_[slot].binding) && slots_[slot].state.ready &&
           origin_.visible(slots_[slot].binding);
  }
  bool image_screen_active(size_t slot) const override {
    return slot < Slots && !parked(slot) && current(slot, slots_[slot].binding) &&
           origin_.screen_active(slots_[slot].binding);
  }
  void image_redraw(size_t slot) override {
    if (!image_visible(slot)) return;
    if constexpr (std::is_same_v<Token, PageBindingToken>)
      origin_.redraw_frame(slots_[slot].binding);
    else
      ++revision_;  // The expanded image has its own single-surface view revision.
  }
  uint64_t revision() const {
    return revision_;
  }

 private:
  struct Slot : PageImageParkingSlot<Parking> {
    Token binding;
    uint64_t request{0}, change{0};
    uint32_t connection{0};
    PageImageSnapshot state;
    bool release{false};
  };
  static void clear_parking(Slot& s) {
    if constexpr (Parking)
      s.parked = 0;
    else
      (void)s;
  }
  static bool same(Token a, Token b) {
    return Identity::same(a, b);
  }
  bool current(size_t slot, Token binding) const {
    return slot < Slots && same(slots_[slot].binding, binding) && origin_.connected() &&
           slots_[slot].connection == origin_.connection_generation() && origin_.valid(binding);
  }
  void release(size_t slot) {
    if (!slots_[slot].release) return;
    slots_[slot].release = false;
    requests_.release_surface(slot);
  }
  void cleanup() {
    for (size_t i = 0; i < Slots; ++i) release(i);
  }
  static void receive(void* owner, size_t slot, uint64_t request, bool success, bool cached) {
    auto& self = *static_cast<PageImageRuntime*>(owner);
    if (slot >= Slots) return;
    auto& s = self.slots_[slot];
    if (request == 0 || request != s.request || !s.state.pending || !self.current(slot, s.binding)) return;
    s.state = {success || s.state.ready, false, !success, success ? cached : s.state.cached,
               !success && self.requests_.resource_failure(slot),
               success ? self.requests_.image_is_animated(slot) : s.state.animated, success ? request : s.state.asset};
    ++self.revision_;
  }
  PageImageRequests& requests_;
  Origin& origin_;
  std::array<Slot, Slots> slots_{};
  uint64_t next_request_{1}, revision_{0};
  bool stopping_{false}, retiring_{false}, observing_{false};
};
}  // namespace espcontrol::pages
