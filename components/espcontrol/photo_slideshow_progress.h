#pragma once

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

namespace espcontrol {

inline constexpr int PHOTO_SLIDESHOW_RING_STEPS = 120;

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

  int progress(int64_t now, std::string_view visible_slide) const {
    if (interval == 0 || now <= 0 || slide != visible_slide || now < advance_at - interval - 1)
      return -1;
    const auto elapsed = std::clamp(now - (advance_at - interval), int64_t{0}, int64_t{interval});
    return static_cast<int>(elapsed * PHOTO_SLIDESHOW_RING_STEPS / interval);
  }
};

}  // namespace espcontrol
