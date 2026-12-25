#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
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
  bool started{}, shared_request{};

  unsigned intervals() const { return settings.hours == 1 ? 60 : MAX_INTERVALS; }
  uint32_t period() const { return settings.hours * 3600000u / intervals(); }
  bool due(uint32_t now) const { return settings.hours && (!started || now - start >= period()); }
  // Initially show five intervals. Grow into the selected window without
  // inventing samples or collapsing holes caused by unavailable readings.
  unsigned visible_intervals() const { return std::max(5u, used); }
  unsigned visible_minutes() const { return visible_intervals() * (period() / 60000u); }
  float point(unsigned age) const {
    if (!age) return live;
    return age > used ? NAN : samples[(head + MAX_INTERVALS - age) % MAX_INTERVALS];
  }
  static bool same(float a, float b) { return a == b || (std::isnan(a) && std::isnan(b)); }
  bool advance(unsigned elapsed) {
    if (!used && !std::isfinite(live)) return false;
    // A full, steady window doesn't move visually. Avoid redrawing the card.
    if (elapsed == 1 && used == intervals()) {
      unsigned age = 1;
      while (age <= used && same(point(age), live)) ++age;
      if (age > used) return false;
    }
    // A stalled loop is not evidence of a steady reading. Leave missed intervals empty.
    if (elapsed > intervals()) {
      used = 0;
      return true;
    }
    for (unsigned n = 0; n < elapsed; ++n) {
      samples[head] = n == 0 ? live : NAN;
      head = (head + 1) % MAX_INTERVALS;
      used = std::min(used + 1, intervals());
    }
    return true;
  }
  bool update(uint32_t now, float value) {
    if (!settings.hours) return false;
    // History has its own clock, even if the live reading is unavailable at boot.
    if (!started) {
      start = now;
      started = true;
    }
    bool changed = !same(live, value);
    const uint32_t step = period();
    if (now - start >= step) {
      const unsigned elapsed = (now - start) / step;
      start += elapsed * step;
      if (advance(elapsed)) changed = true;
    }
    live = value;
    return changed;
  }

  // The response is newest first, ending one interval before the live point.
  // Parse completely before touching the ring. Empty fields preserve local samples.
  // An interval crossed in transit shifts every field back one slot. A valid
  // replay is acknowledged but should not invalidate the card a second time.
  bool merge_history(std::string_view csv, bool& changed, unsigned offset = 0) {
    changed = false;
    if (!settings.hours || offset >= intervals() || csv.empty() || csv.size() > 1400) return false;
    std::array<float, MAX_INTERVALS> values;
    unsigned oldest = 0;
    std::string_view previous;
    float parsed = NAN;
    for (unsigned i = 0; i < intervals(); ++i) {
      const auto sep = csv.find(',');
      if ((sep == std::string_view::npos) != (i + 1 == intervals())) return false;
      const auto part = csv.substr(0, sep);
      if (sep != std::string_view::npos) csv.remove_prefix(sep + 1);
      if (part.empty()) {
        values[i] = NAN;
        continue;
      }
      // Home Assistant repeats steady readings. Convert each run only once.
      if (part != previous) {
        char buf[20];
        if (part.size() >= sizeof(buf)) return false;
        for (std::size_t n = 0; n < part.size(); ++n) {
          const char c = part[n];
          if ((c < '0' || c > '9') && c != '.' && c != '-' && c != '+' && c != 'e' && c != 'E') return false;
          buf[n] = c;
        }
        buf[part.size()] = '\0';
        char* end = nullptr;
        parsed = std::strtof(buf, &end);
        if (end != buf + part.size() || !std::isfinite(parsed)) return false;
        previous = part;
      }
      values[i] = parsed;
      if (i + offset < intervals()) oldest = i + offset + 1;
    }
    for (unsigned age = 1; age <= oldest; ++age) {
      const float value = age <= offset ? NAN : values[age - offset - 1];
      auto& sample = samples[(head + MAX_INTERVALS - age) % MAX_INTERVALS];
      if (age <= used && (!std::isfinite(value) || sample == value)) continue;
      sample = value;
      changed = true;
    }
    used = std::max(used, oldest);
    return oldest != 0;
  }

  bool range(double& low, double& high, unsigned precision) const {
    float minimum = INFINITY, maximum = -INFINITY;
    const bool fixed = settings.upper > settings.lower;
    for (unsigned i = 0; i <= used; ++i) {
      const float v = point(i);
      if (!std::isfinite(v)) continue;
      if (fixed) {
        low = settings.lower;
        high = settings.upper;
        return true;
      }
      minimum = std::min(minimum, v);
      maximum = std::max(maximum, v);
    }
    if (minimum > maximum) return false;
    low = settings.bars ? std::min(minimum, 0.f) : minimum;
    high = settings.bars ? std::max(maximum, 0.f) : maximum;
    const double mid = (low + high) * .5;
    // At large magnitudes the decimal precision alone can round both bounds
    // back to the same number. Keep a representable span for a flat trace.
    const double step = precision == 0 ? 1. : precision == 1 ? .1 : .01;
    const double half = std::max({(high - low) * .55, step,
                                  std::abs(mid) * std::numeric_limits<double>::epsilon()});
    low = mid - half;
    high = mid + half;
    return true;
  }
};
}  // namespace espcontrol::pages
