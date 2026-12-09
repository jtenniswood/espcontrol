#pragma once

#include <algorithm>
#include <array>
#include <cstdio>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <string_view>

#include "display_utf8_case.h"

namespace espcontrol::pages {
enum class AgendaView : uint8_t { TODAY, NOW, NEXT };
enum class AgendaDetail : uint8_t { COUNTDOWN, TIME_RANGE, OFF };

struct AgendaCardOptions {
  AgendaView view;
  AgendaDetail detail;
};

inline AgendaDetail agenda_detail_mode(std::string_view value) {
  return value == "off" ? AgendaDetail::OFF
       : value == "time_range" ? AgendaDetail::TIME_RANGE
       : AgendaDetail::COUNTDOWN;
}

struct AgendaRow {
  char time[6]{};
  char title[97]{};
};
struct AgendaAppointment {
  char title[97]{};
  char day[6]{}, start[6]{}, end[6]{};
  uint32_t seconds_remaining{0};
  bool present{false}, timed{false};
};
struct AgendaDay {
  std::array<AgendaRow, 3> rows{};
  uint8_t count{0};
};
struct AgendaSnapshot {
  AgendaAppointment now, next;
  std::array<AgendaDay, 2> days{};
  uint32_t received_ms{0}, sampled_ms{0};
  uint32_t seconds_to_boundary{0};
};

inline constexpr size_t AGENDA_ENTITY_BYTES = 127;

inline bool agenda_entity_valid(std::string_view value) {
  if (value.size() <= 9 || value.size() > AGENDA_ENTITY_BYTES || value.substr(0, 9) != "calendar.") return false;
  for (const auto c : value.substr(9))
    if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_') return false;
  return true;
}

inline constexpr size_t AGENDA_MAX_PAYLOAD_BYTES = 3400;
inline constexpr size_t AGENDA_DETAIL_CAPACITY = 64;
inline constexpr uint32_t AGENDA_MAX_COUNTDOWN_SECONDS = 2800000;

inline uint32_t agenda_remaining_ms(const AgendaAppointment& event, uint32_t received, uint32_t now) {
  const uint32_t elapsed = now - received;
  const uint32_t duration = event.seconds_remaining * 1000;
  return elapsed < duration ? duration - elapsed : 0;
}

inline uint32_t agenda_next_minute(const AgendaAppointment& event, uint32_t received, uint32_t now) {
  if (!event.present || !event.timed || event.day[0]) return 0;
  const uint32_t remaining = agenda_remaining_ms(event, received, now);
  return remaining ? (remaining - 1) % 60000 + 1 : 0;
}

using AgendaTranslate = const char* (*)(const char*);
inline void agenda_format_detail(char* out, size_t capacity, const AgendaAppointment& event,
                                 AgendaDetail detail, bool current, uint32_t received, uint32_t now,
                                 AgendaTranslate translate) {
  const auto localized = [translate](const char* text) {
    const auto* result = translate ? translate(text) : nullptr;
    return result ? result : text;
  };
  if (detail == AgendaDetail::OFF) {
    if (capacity) out[0] = '\0';
  } else if (detail == AgendaDetail::TIME_RANGE) {
    if (event.timed) std::snprintf(out, capacity, "%s - %s", event.start, event.end);
    else std::snprintf(out, capacity, "%s", localized("All day"));
  } else if (event.day[0]) {
    const auto* day = std::string_view(event.day) == "T" ? localized("Tomorrow") : event.day;
    std::snprintf(out, capacity, "%s", day);
  } else if (event.timed) {
    const uint32_t remaining = agenda_remaining_ms(event, received, now);
    const auto minutes = static_cast<unsigned long>((remaining + 59999) / 60000);
    std::snprintf(out, capacity, localized(current ? "%lu min left" : "In %lu min"), minutes);
  } else {
    std::snprintf(out, capacity, "%s", localized("All day"));
  }
}

inline bool agenda_parse(std::string_view payload, AgendaSnapshot& out) {
  if (payload.size() > AGENDA_MAX_PAYLOAD_BYTES || payload.substr(0, 4) != "AG7\n") return false;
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
    auto entry = line();
    if (entry == "-") return true;
    bool complete = true;
    const auto field = [&]() {
      const auto separator = entry.find('|');
      if (separator == entry.npos) {
        complete = false;
        return std::string_view{};
      }
      const auto value = entry.substr(0, separator);
      entry.remove_prefix(separator + 1);
      return value;
    };
    if (!number(field(), dest.seconds_remaining) || dest.seconds_remaining > AGENDA_MAX_COUNTDOWN_SECONDS)
      return false;
    const auto day = field();
    const auto start = field();
    const auto end = field();
    const auto digit = [](char value) { return value >= '0' && value <= '9'; };
    if (!complete) return false;
    if (!day.empty() && day != "T" &&
        (day.size() != 5 || !digit(day[0]) || !digit(day[1]) || day[2] != '/' ||
         !digit(day[3]) || !digit(day[4]))) return false;
    std::memcpy(dest.day, day.data(), day.size());
    if (start != "A" || !end.empty()) {
      if (!valid_time(start) || !valid_time(end)) return false;
      std::memcpy(dest.start, start.data(), start.size());
      std::memcpy(dest.end, end.data(), end.size());
      dest.timed = true;
    }
    copy_title(entry, dest.title, sizeof(dest.title));
    dest.present = true;
    return true;
  };
  AgendaSnapshot parsed;
  if (!number(line(), parsed.seconds_to_boundary) || parsed.seconds_to_boundary > 90000 ||
      !appointment(parsed.now) || !appointment(parsed.next)) return false;
  for (auto& day : parsed.days) {
    uint32_t count;
    if (!number(line(), count) || count > day.rows.size()) return false;
    day.count = static_cast<uint8_t>(count);
    for (size_t n = 0; n < count; ++n) {
      const auto entry = line();
      const auto separator = entry.find('|');
      if (separator != 1 && separator != 5) return false;
      auto& row = day.rows[n];
      const auto time = entry.substr(0, separator);
      if (time != "A") {
        if (!valid_time(time)) return false;
        std::memcpy(row.time, time.data(), time.size());
      }
      copy_title(entry.substr(separator + 1), row.title, sizeof(row.title));
    }
  }
  if (!payload.empty()) return false;
  out = parsed;
  return true;
}

inline std::array<int32_t, 2> agenda_visible_rows(int32_t lines, const std::array<int32_t, 2>& rows,
                                                 bool side_by_side) {
  const int32_t available = std::max<int32_t>(0, lines - (side_by_side ? 1 : 2));
  if (side_by_side) return {std::min(rows[0], available), std::min(rows[1], available)};
  const int32_t today = std::min(rows[0], (available + 1) / 2);
  const int32_t tomorrow = std::min(rows[1], available - today);
  return {std::min(rows[0], available - tomorrow), tomorrow};
}
}  // namespace espcontrol::pages
