#pragma once

#include "config_field_decode.h"
#include "family_calendar_events.h"

namespace espcontrol::family_calendar {

constexpr uint8_t MAX_PROFILES = 8;
constexpr size_t MAX_PROFILE_NAME_BYTES = 31;
constexpr size_t MAX_PACKED_PROFILES_BYTES = MAX_PROFILES * (8 + 3 * MAX_PROFILE_NAME_BYTES);

struct Profile {
  char name[MAX_PROFILE_NAME_BYTES + 1]{};
  uint32_t colour{0};
};

inline bool profile_hex(std::string_view text, uint32_t &result) {
  result = 0;
  for (const char character : text) {
    const int digit = ::hex_digit(character);
    if (digit < 0) return false;
    result = (result << 4) | static_cast<uint32_t>(digit);
  }
  return true;
}

inline bool valid_profile_assignments(std::string_view assignments) {
  return !assignments.empty() && assignments.size() <= 2 * MAX_SOURCES && assignments.size() % 2 == 0 &&
      std::all_of(assignments.begin(), assignments.end(), [](char c) { return ::hex_digit(c) >= 0; });
}

struct CalendarProfiles {
  std::array<Profile, MAX_PROFILES> entries{};
  std::array<uint8_t, MAX_SOURCES> sources{};
  uint8_t count{0};

  uint8_t mask() const { return static_cast<uint8_t>((1u << count) - 1); }

  const Profile *first(uint8_t selected) const {
    for (uint8_t index = 0; index < count; ++index)
      if (selected & (1u << index)) return &entries[index];
    return nullptr;
  }

  bool load(std::string_view encoded, std::string_view assignments) {
    count = 0;
    sources.fill(0);
    if (encoded.size() > MAX_PACKED_PROFILES_BYTES) return false;
    // Do not shift profile indices while validating a saved assignment.
    uint8_t parsed = 0;
    while (!encoded.empty()) {
      const auto end = encoded.find('|');
      const auto row = encoded.substr(0, end);
      if (parsed == MAX_PROFILES || row.size() <= 7 || row[6] != ':') return false;
      auto &profile = entries[parsed];
      if (!profile_hex(row.substr(0, 6), profile.colour)) return false;
      const auto name = decode_compact_field(std::string(row.substr(7)));
      if (name.empty() || std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c == 127; }))
        return false;
      const auto text = pages::copy_display_text(profile.name, sizeof(profile.name), name);
      if (text.truncated || text.invalid || name.size() > MAX_PROFILE_NAME_BYTES) return false;
      ++parsed;
      if (end == encoded.npos) break;
      encoded.remove_prefix(end + 1);
      if (encoded.empty()) return false;
    }
    count = parsed;
    if (!valid_profile_assignments(assignments)) return true;
    for (size_t index = 0; index < assignments.size() / 2; ++index) {
      uint32_t bits;
      profile_hex(assignments.substr(2 * index, 2), bits);
      sources[index] = bits & mask();
    }
    return true;
  }
};

}  // namespace espcontrol::family_calendar
