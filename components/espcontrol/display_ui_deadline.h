#pragma once

#include <cstdint>
#include <limits>

namespace espcontrol {

class DisplayUiDeadline {
 public:
  void record_pass(uint32_t started_at) {
    started_at_ = started_at;
    recorded_ = true;
  }

  uint32_t remaining(uint32_t now, uint32_t cached_wait) const {
    if (!recorded_) return 0;
    if (cached_wait == std::numeric_limits<uint32_t>::max()) return cached_wait;
    // The wait was calculated during the last pass, at or after started_at_.
    // Subtracting from its start can run early, but cannot delay a due timer.
    const uint32_t elapsed = now - started_at_;
    return elapsed >= cached_wait ? 0 : cached_wait - elapsed;
  }

 private:
  uint32_t started_at_{0};
  bool recorded_{false};
};

}  // namespace espcontrol
