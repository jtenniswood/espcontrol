#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string_view>

namespace espcontrol::pages {

struct GraphSettings {
  uint32_t color{UINT32_MAX};
  float lower{}, upper{};
  uint8_t hours{};
  bool bars{};
};

// One fixed-size ring per configured graph. No heap traffic on updates or page changes.
struct SensorGraph {
  static constexpr unsigned MAX_INTERVALS = 72;
  std::array<float, MAX_INTERVALS> samples{};
  GraphSettings settings{};
  uint32_t card{}, start{};
  float live{NAN};
  unsigned head{}, used{};
  bool started{};

  unsigned intervals() const { return settings.hours == 1 ? 60 : MAX_INTERVALS; }
  uint32_t period() const { return settings.hours * 3600000u / intervals(); }
  // Initially show five intervals. Grow into the selected window without
  // inventing samples or collapsing holes caused by unavailable readings.
  unsigned visible_intervals() const { return std::max(5u, used); }
  unsigned visible_minutes() const { return visible_intervals() * (period() / 60000u); }
  float point(unsigned age) const {
    if (!age) return live;
    return age > used ? NAN : samples[(head + MAX_INTERVALS - age) % MAX_INTERVALS];
  }
  bool update(uint32_t now, float value) {
    if (!started) {
      if (!std::isfinite(value)) return false;
      start = now;
      started = true;
    }
    const unsigned elapsed = (now - start) / period();
    start += elapsed * period();
    // A stalled loop is not evidence of a steady reading. Never join across missed intervals.
    if (elapsed > intervals()) used = 0;
    else for (unsigned n = 0; n < elapsed; ++n) {
      samples[head] = n == 0 ? live : NAN;
      head = (head + 1) % MAX_INTERVALS;
      used = std::min(used + 1, intervals());
    }
    const bool changed = elapsed || (live != value && !(std::isnan(live) && std::isnan(value)));
    live = value;
    return changed;
  }

  // The response is newest first, ending one interval before the live point.
  // Parse completely before touching the ring. Empty fields preserve local samples.
  bool merge_history(std::string_view csv) {
    if (!started || csv.empty() || csv.size() > 1400) return false;
    std::array<float, MAX_INTERVALS> values;
    unsigned oldest = 0;
    for (unsigned i = 0; i < intervals(); ++i) {
      const auto sep = csv.find(',');
      if ((sep == std::string_view::npos) != (i + 1 == intervals())) return false;
      const auto part = csv.substr(0, sep);
      if (sep != std::string_view::npos) csv.remove_prefix(sep + 1);
      values[i] = NAN;
      if (part.empty()) continue;
      char buf[20]{};
      if (part.size() >= sizeof(buf) || part.find_first_not_of("0123456789.+-eE") != std::string_view::npos)
        return false;
      std::copy(part.begin(), part.end(), buf);
      char* end = nullptr;
      const float value = std::strtof(buf, &end);
      if (end != buf + part.size() || !std::isfinite(value)) return false;
      values[i] = value;
      oldest = i + 1;
    }
    for (unsigned age = 1; age <= oldest; ++age) {
      if (age > used || std::isfinite(values[age - 1]))
        samples[(head + MAX_INTERVALS - age) % MAX_INTERVALS] = values[age - 1];
    }
    used = std::max(used, oldest);
    return oldest != 0;
  }

  bool range(double& low, double& high, unsigned precision) const {
    low = INFINITY;
    high = -INFINITY;
    for (unsigned i = 0; i <= used; ++i) {
      const double v = point(i);
      if (!std::isfinite(v)) continue;
      low = std::min(low, v);
      high = std::max(high, v);
    }
    if (low > high) return false;
    if (settings.upper > settings.lower) {
      low = settings.lower;
      high = settings.upper;
    } else {
      if (settings.bars) {
        low = std::min(low, 0.);
        high = std::max(high, 0.);
      }
      const double mid = (low + high) * .5;
      const double half = std::max((high - low) * .55, precision == 0 ? 1. : precision == 1 ? .1 : .01);
      low = mid - half;
      high = mid + half;
    }
    return true;
  }
};
}  // namespace espcontrol::pages
