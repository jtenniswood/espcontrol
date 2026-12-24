#pragma once

#include <charconv>
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

namespace espcontrol {

inline constexpr int PHOTO_SLIDESHOW_RING_STEPS = 360;

// The companion sends one value so the deadline and slide cannot get out of sync.
struct PhotoSlideshowProgress {
  int64_t advance_at = 0;
  int interval = 0;
  std::string slide;

  static PhotoSlideshowProgress parse(std::string_view value) {
    PhotoSlideshowProgress timing;
    auto parse_number = [&value](auto &number) {
      const auto separator = value.find(':');
      if (separator == std::string_view::npos) return false;
      const auto *end = value.data() + separator;
      const auto result = std::from_chars(value.data(), end, number);
      if (result.ptr != end || result.ec != std::errc{}) return false;
      value.remove_prefix(separator + 1);
      return true;
    };
    if (!parse_number(timing.advance_at) || !parse_number(timing.interval) ||
        timing.interval < 10 || timing.interval > 86400 ||
        timing.advance_at < timing.interval || value.empty() || value.size() > 64) {
      return {};
    }
    timing.slide = value;
    return timing;
  }

  int progress(int64_t now_ms, std::string_view visible_slide) const {
    if (interval == 0 || now_ms <= 0 || slide != visible_slide)
      return -1;
    const auto elapsed_seconds = now_ms / 1000 - (advance_at - interval);
    if (elapsed_seconds < -1)
      return -1;
    if (elapsed_seconds < 0)
      return 0;
    if (elapsed_seconds >= interval)
      return PHOTO_SLIDESHOW_RING_STEPS;
    const auto elapsed_ms = elapsed_seconds * 1000 + now_ms % 1000;
    return static_cast<int>(elapsed_ms * PHOTO_SLIDESHOW_RING_STEPS / (int64_t{interval} * 1000));
  }

  int progress_now(std::string_view visible_slide) const {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return progress(std::chrono::duration_cast<std::chrono::milliseconds>(now).count(), visible_slide);
  }
};

}  // namespace espcontrol
