#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace espcontrol {

inline float parse_fan_speed_step(std::string_view text) {
  char input[65];
  if (text.empty() || text.size() >= sizeof(input)) return 0;
  std::memcpy(input, text.data(), text.size());
  input[text.size()] = '\0';
  char* end = nullptr;
  const float step = std::strtof(input, &end);
  if (end == input || !std::isfinite(step) || step <= 0 || step > 100) return 0;
  while (end < input + text.size() && std::isspace(static_cast<unsigned char>(*end))) ++end;
  return end == input + text.size() ? step : 0;
}

inline int snap_fan_speed(int percent, float step) {
  percent = std::clamp(percent, 0, 100);
  if (step <= 1 || percent == 0 || percent == 100) return percent;
  const float lower = std::floor(percent / step) * step;
  const float upper = std::min(100.0f, lower + step);
  const float nearest = percent - lower < upper - percent ? lower : upper;
  // Home Assistant fan actions take whole percentages. Match the lower
  // integer used by its discrete fan speed conversion for fractional steps.
  return static_cast<int>(nearest + 0.00001f);
}

}  // namespace espcontrol
