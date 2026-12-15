#pragma once

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>

#include "ha_state_limits.h"

namespace espcontrol::weather_reading {
inline double value(std::string_view text) {
  if (text.empty()) return NAN;
  const auto parse = [size = text.size()](const char* bytes) -> double {
    char* end = nullptr;
    const double result = std::strtod(bytes, &end);
    if (end == bytes) return NAN;
    while (*end && std::isspace(static_cast<unsigned char>(*end))) ++end;
    return end == bytes + size ? result : NAN;
  };
  // Packed values have no terminator. Keep ordinary readings on the stack
  // and preserve the full precision of longer provider strings.
  if (text.size() > HA_SHORT_STATE_MAX_LEN) return parse(std::string(text).c_str());
  char bytes[HA_SHORT_STATE_MAX_LEN + 1];
  std::memcpy(bytes, text.data(), text.size());
  bytes[text.size()] = '\0';
  return parse(bytes);
}
inline std::string_view format_amount(char (&buffer)[40], double value, bool allow_negative) {
  if (!std::isfinite(value) || (!allow_negative && value < 0) || std::fabs(value) > 1e12) return "--";
  std::snprintf(buffer, sizeof(buffer), "%.3f", value);
  std::string_view number(buffer);
  while (!number.empty() && number.back() == '0') number.remove_suffix(1);
  if (!number.empty() && number.back() == '.') number.remove_suffix(1);
  return number == "-0" ? std::string_view("0") : number;
}
inline std::string amount(double value, const std::string &unit, bool allow_negative = false) {
  char buffer[40];
  const auto number = format_amount(buffer, value, allow_negative);
  if (number == "--") return "--";
  const bool has_unit = !unit.empty() && unit != "unknown" && unit != "unavailable";
  return std::string(number) + (has_unit ? " " + unit : "");
}
}  // namespace espcontrol::weather_reading
