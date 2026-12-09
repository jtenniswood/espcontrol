#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace espcontrol::flights_radar {
// Four levels of ink in a square image from 25 km west to 25 km east.
// Each base64 quartet contains three packed bytes with four pixels each.
constexpr int MAP_RANGE_KM = 25;
constexpr size_t MAP_SIDE = 72;
constexpr size_t MAP_PIXELS = MAP_SIDE * MAP_SIDE;
constexpr size_t MAP_OPTION_SIZE = MAP_PIXELS / 3;

inline int map_digit(char ch) {
  constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  const auto offset = alphabet.find(ch);
  return offset < alphabet.size() ? static_cast<int>(offset) : -1;
}

inline bool valid_map(std::string_view value) {
  return value.size() == MAP_OPTION_SIZE &&
         std::all_of(value.begin(), value.end(), [](char ch) { return map_digit(ch) >= 0; });
}

inline bool decode_map(std::string_view value, std::array<uint8_t, MAP_PIXELS>& mask) {
  if (!valid_map(value)) return false;
  size_t pixel = 0;
  for (size_t i = 0; i < value.size(); i += 4) {
    const uint32_t block = (map_digit(value[i]) << 18) | (map_digit(value[i + 1]) << 12) |
                           (map_digit(value[i + 2]) << 6) | map_digit(value[i + 3]);
    for (int shift = 22; shift >= 0; shift -= 2)
      mask[pixel++] = static_cast<uint8_t>(((block >> shift) & 3) * 85);
  }
  return true;
}
}  // namespace espcontrol::flights_radar
