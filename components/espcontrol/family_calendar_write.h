#pragma once

#include <cstdio>

#include "family_calendar_events.h"

namespace espcontrol::family_calendar {

constexpr size_t EDIT_TITLE_BYTES = 120;
constexpr size_t EDIT_LOCATION_BYTES = 120;
constexpr size_t EDIT_NOTES_BYTES = 512;
constexpr size_t EDIT_TICKET_BYTES = 32;

struct EventDraftTimes {
  char first_date[11]{}, last_date[11]{}, first_time[6]{}, last_time[6]{};
  Event original;
  bool all_day{false};
};

inline bool write_date(Date date, char (&text)[11]) {
  const auto fields = civil_fields(date);
  if (fields.year < 1 || fields.year > 9999) return false;
  return std::snprintf(text, sizeof(text), "%04d-%02d-%02d", fields.year, fields.month, fields.day) == 10;
}

inline bool write_instant(int64_t seconds, char (&text)[24]) {
  const auto input = static_cast<time_t>(seconds);
  std::tm utc{};
  return seconds == input && gmtime_r(&input, &utc) &&
      std::strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &utc) == 20;
}

inline bool write_local_fields(int64_t seconds, char (&day)[11], char (&clock)[6]) {
  const auto input = static_cast<time_t>(seconds);
  std::tm local{};
  if (seconds != input || !localtime_r(&input, &local)) return false;
  return write_date(civil_date(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday), day) &&
      std::snprintf(clock, sizeof(clock), "%02d:%02d", local.tm_hour, local.tm_min) == 5;
}

inline bool load_draft_times(const Event &event, EventDraftTimes &draft) {
  if (!event.interval.valid()) return false;
  draft.original = event;
  draft.all_day = event.all_day;
  if (!event.all_day)
    return write_local_fields(event.interval.start, draft.first_date, draft.first_time) &&
           write_local_fields(event.interval.end, draft.last_date, draft.last_time);
  std::snprintf(draft.first_time, sizeof(draft.first_time), "09:00");
  std::snprintf(draft.last_time, sizeof(draft.last_time), "10:00");
  return write_date({static_cast<int32_t>(event.interval.start)}, draft.first_date) &&
         write_date({static_cast<int32_t>(event.interval.end - 1)}, draft.last_date);
}

inline bool write_clock(std::string_view text, int &hour, int &minute) {
  if (text.size() != 5 || text[2] != ':') return false;
  hour = read_digits(text, 0, 2);
  minute = read_digits(text, 3, 2);
  return hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59;
}

inline bool edit_local_instant(Date date, std::string_view clock, int64_t original, int64_t &instant) {
  int hour, minute;
  if (!write_clock(clock, hour, minute)) return false;
  const auto civil = civil_fields(date);
  const auto matches = [&](const std::tm &local) {
    return local.tm_year == civil.year - 1900 && local.tm_mon == civil.month - 1 &&
           local.tm_mday == civil.day && local.tm_hour == hour && local.tm_min == minute;
  };
  if (original != INT64_MIN) {
    const auto previous = static_cast<time_t>(original);
    std::tm local{};
    if (previous == original && localtime_r(&previous, &local) && matches(local)) {
      instant = original;
      return true;
    }
  }
  bool found = false;
  for (int dst : {0, 1}) {
    std::tm input{};
    input.tm_year = civil.year - 1900;
    input.tm_mon = civil.month - 1;
    input.tm_mday = civil.day;
    input.tm_hour = hour;
    input.tm_min = minute;
    input.tm_isdst = dst;
    const auto seconds = std::mktime(&input);
    std::tm local{};
    if (!localtime_r(&seconds, &local) || !matches(local)) continue;
    if (found && seconds != instant) return false;
    found = true;
    instant = seconds;
  }
  return found;
}

inline bool draft_wire_range(const EventDraftTimes &draft, char (&first)[24], char (&last)[24]) {
  Date start, end;
  if (!parse_date(draft.first_date, start) || !parse_date(draft.last_date, end) || end.day < start.day) return false;
  if (draft.all_day) {
    char beginning[11], exclusive[11];
    if (!write_date(start, beginning) || !write_date({end.day + 1}, exclusive)) return false;
    std::memcpy(first, beginning, sizeof(beginning));
    std::memcpy(last, exclusive, sizeof(exclusive));
    return true;
  }
  const bool existing = !draft.original.all_day && draft.original.interval.valid();
  int64_t first_instant = 0, last_instant = 0;
  return edit_local_instant(start, draft.first_time, existing ? draft.original.interval.start : INT64_MIN, first_instant) &&
         edit_local_instant(end, draft.last_time, existing ? draft.original.interval.end : INT64_MIN, last_instant) &&
         first_instant < last_instant && write_instant(first_instant, first) && write_instant(last_instant, last);
}

inline bool copy_edit_field(char *destination, size_t capacity, const char *value) {
  if (!value) return false;
  const auto length = strnlen(value, capacity);
  if (length == capacity) return false;
  std::memcpy(destination, value, length + 1);
  return true;
}

}  // namespace espcontrol::family_calendar
