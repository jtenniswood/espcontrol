#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace espcontrol::display_runtime {

struct PointerSample {
  int32_t x{0};
  int32_t y{0};
  bool pressed{false};
};

// Keep the first position of each press and the latest movement before its
// release. This lets LVGL deliver a short tap even if both edges arrive
// between reads, and keeps the start of a swipe at the original widget.
class PointerSamples {
 public:
  bool push(PointerSample sample) {
    const PointerSample previous = count_ ? pending_[count_ - 1] : current_;
    if (sample.pressed == previous.pressed) {
      if (!sample.pressed || (sample.x == previous.x && sample.y == previous.y)) return false;
      if (count_ >= 2 && pending_[count_ - 2].pressed) {
        pending_[count_ - 1] = sample;
        return true;
      }
    }
    if (count_ == pending_.size()) {
      // Prefer dropping an intermediate movement. If the queue holds only
      // edges, discard a pair at the tail so the oldest edge is still visible.
      std::size_t motion = 1;
      while (motion < count_ && !(pending_[motion - 1].pressed && pending_[motion].pressed)) ++motion;
      if (motion < count_) {
        for (std::size_t i = motion; i + 1 < count_; ++i) pending_[i] = pending_[i + 1];
        --count_;
      } else {
        count_ -= 2;
      }
    }
    pending_[count_++] = sample;
    return true;
  }

  PointerSample read() {
    if (count_) {
      current_ = pending_[0];
      for (std::size_t i = 1; i < count_; ++i) pending_[i - 1] = pending_[i];
      --count_;
    }
    return current_;
  }

  bool pending() const { return count_ != 0; }

  void reset() {
    count_ = 0;
    current_ = {};
  }

 private:
  std::array<PointerSample, 8> pending_{};
  PointerSample current_{};
  std::size_t count_{0};
};

}  // namespace espcontrol::display_runtime
