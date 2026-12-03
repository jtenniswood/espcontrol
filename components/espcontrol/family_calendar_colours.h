#pragma once

#include "config_field_decode.h"
#include "family_calendar_events.h"

namespace espcontrol::family_calendar {

constexpr uint32_t NO_SOURCE_COLOUR = 0x1000000;

struct SourceColours {
  std::array<uint32_t, MAX_SOURCES> values{};

  SourceColours() { values.fill(NO_SOURCE_COLOUR); }

  uint32_t get(uint8_t source) const {
    return source < values.size() ? values[source] : NO_SOURCE_COLOUR;
  }

  bool load(std::string_view encoded) {
    values.fill(NO_SOURCE_COLOUR);
    if (encoded.empty()) return true;
    auto parsed = values;
    for (uint8_t index = 0; index < parsed.size(); ++index) {
      const auto separator = encoded.find('|');
      const auto entry = encoded.substr(0, separator);
      if (entry != "-") {
        if (entry.size() != 6) return false;
        uint32_t colour = 0;
        for (char character : entry) {
          const int digit = ::hex_digit(character);
          if (digit < 0) return false;
          colour = (colour << 4) | static_cast<uint32_t>(digit);
        }
        parsed[index] = colour;
      }
      if (separator == encoded.npos) {
        values = parsed;
        return true;
      }
      encoded.remove_prefix(separator + 1);
    }
    return false;
  }
};

}  // namespace espcontrol::family_calendar
