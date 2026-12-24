#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace espcontrol::power {

// Saved slots follow Summary (Solar, Home, Grid, Battery, Cost, Self, Carbon,
// Water, Gas). Empty slots follow the theme, including on old cards.
constexpr uint32_t NEUTRAL = 0x1000000;
struct Palette {
  std::array<uint32_t,9> colors;
  Palette() { colors.fill(NEUTRAL); }

  static Palette decode(std::string_view text) {
    Palette result;
    for (auto &color : result.colors) {
      const auto end = text.find('.');
      const auto token = text.substr(0,end);
      if (token.size() == 6) {
        uint32_t rgb = 0;
        for (char c : token) {
          rgb <<= 4;
          if (c >= '0' && c <= '9') rgb |= c - '0';
          else if (c >= 'a' && c <= 'f') rgb |= c - 'a' + 10;
          else if (c >= 'A' && c <= 'F') rgb |= c - 'A' + 10;
          else { rgb = NEUTRAL; break; }
        }
        color = rgb;
      }
      if (end == text.npos) break;
      text.remove_prefix(end+1);
    }
    return result;
  }

  std::string encode() const {
    std::string result;
    size_t next = 0;
    for (size_t i = 0; i < colors.size(); ++i) {
      if (colors[i] == NEUTRAL) continue;
      result.append(i-next, '.');
      char hex[7];
      std::snprintf(hex,sizeof(hex),"%06X",unsigned(colors[i]));
      result += hex;
      next = i;
    }
    return result;
  }
};
}  // namespace espcontrol::power
