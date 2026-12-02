#pragma once

#include <array>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <string_view>

#include "display_utf8_case.h"

namespace espcontrol::pages {
enum class AgendaView : uint8_t { TODAY, NOW, NEXT };

struct AgendaRow {
  char time[6]{};
  char title[97]{};
};
struct AgendaAppointment {
  char time[19]{};
  char title[97]{};
  bool present{false};
};
struct AgendaSnapshot {
  AgendaAppointment now, next;
  std::array<AgendaRow, 3> rows{};
  uint32_t seconds_to_boundary{0};
  uint32_t more{0};
  uint8_t count{0};
};

inline bool agenda_entity_valid(std::string_view value) {
  if (value.size() <= 9 || value.size() > 127 || value.substr(0, 9) != "calendar.") return false;
  for (const auto c : value.substr(9))
    if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_') return false;
  return true;
}

inline constexpr size_t AGENDA_MAX_PAYLOAD_BYTES = 2100;

inline bool agenda_parse(std::string_view payload, AgendaSnapshot& out) {
  if (payload.size() > AGENDA_MAX_PAYLOAD_BYTES || payload.substr(0, 4) != "AG2\n") return false;
  payload.remove_prefix(4);
  const auto line = [&]() {
    const auto end = payload.find('\n');
    const auto value = payload.substr(0, end);
    payload.remove_prefix(end == payload.npos ? payload.size() : end + 1);
    return value;
  };
  const auto number = [](std::string_view value, uint32_t& dest) {
    if (value.empty()) return false;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), dest);
    return result.ec == std::errc{} && result.ptr == value.data() + value.size();
  };
  const auto copy_title = [](std::string_view title, char* dest, size_t capacity) {
    for (size_t used = 0, offset = 0; offset < title.size();) {
      uint32_t point;
      size_t length;
      const auto status = decode_utf8_codepoint(title, offset, point, length);
      if (status == Utf8DecodeStatus::INCOMPLETE || used + length >= capacity) break;
      if (status == Utf8DecodeStatus::VALID && point >= 32) {
        std::memcpy(dest + used, title.data() + offset, length);
        used += length;
      }
      offset += length ? length : 1;
    }
  };
  const auto valid_time = [](std::string_view time) {
    return time.size() == 5 && time[2] == ':' && time[0] >= '0' && time[0] <= '2' &&
           time[1] >= '0' && time[1] <= (time[0] == '2' ? '3' : '9') &&
           time[3] >= '0' && time[3] <= '5' && time[4] >= '0' && time[4] <= '9';
  };
  const auto appointment = [&](AgendaAppointment& dest) {
    const auto entry = line();
    if (entry == "-") return true;
    const auto separator = entry.find('|');
    if (separator == entry.npos) return false;
    const auto time = entry.substr(0, separator);
    if (time != "A") {
      // The optional DD/MM prefix identifies a day beyond today.
      auto range = time;
      if (time.size() == 17 || time.size() == 7) {
        const auto digit = [](char ch) { return ch >= '0' && ch <= '9'; };
        if (!digit(time[0]) || !digit(time[1]) || time[2] != '/' ||
            !digit(time[3]) || !digit(time[4]) || time[5] != ' ') return false;
        range.remove_prefix(6);
      }
      if (range != "A" && (range.size() != 11 || range[5] != '-' ||
          !valid_time(range.substr(0, 5)) || !valid_time(range.substr(6)))) return false;
      std::memcpy(dest.time, time.data(), time.size());
    }
    copy_title(entry.substr(separator + 1), dest.title, sizeof(dest.title));
    dest.present = true;
    return true;
  };
  AgendaSnapshot parsed;
  if (!number(line(), parsed.seconds_to_boundary) || parsed.seconds_to_boundary > 90000 ||
      !number(line(), parsed.more) || !appointment(parsed.now) || !appointment(parsed.next)) return false;
  while (!payload.empty()) {
    if (parsed.count == parsed.rows.size()) return false;
    const auto entry = line();
    const auto separator = entry.find('|');
    if (separator != 1 && separator != 5) return false;
    auto& row = parsed.rows[parsed.count++];
    const auto time = entry.substr(0, separator);
    if (time != "A") {
      if (!valid_time(time)) return false;
      std::memcpy(row.time, time.data(), time.size());
    }
    copy_title(entry.substr(separator + 1), row.title, sizeof(row.title));
  }
  if (parsed.more && parsed.count != parsed.rows.size()) return false;
  out = parsed;
  return true;
}
}  // namespace espcontrol::pages
