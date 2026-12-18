#pragma once

#include <cstdint>
#include <ctime>
#include <string_view>

namespace espcontrol::family_calendar {

// Civil dates use days since 1970-01-01. Timed events use UTC seconds.
struct Date {
  int32_t day{0};
};

struct CivilDate {
  int year, month, day;
};

constexpr bool leap_year(int year) {
  return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

constexpr int month_days(int year, int month) {
  constexpr int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return month < 1 || month > 12 ? 0 : days[month - 1] + (month == 2 && leap_year(year));
}

constexpr Date civil_date(int year, int month, int day) {
  year -= month <= 2;
  const int era = (year >= 0 ? year : year - 399) / 400;
  const int year_of_era = year - era * 400;
  const int day_of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const int day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
  return {era * 146097 + day_of_era - 719468};
}

constexpr CivilDate civil_fields(Date date) {
  const int day = date.day + 719468;
  const int era = (day >= 0 ? day : day - 146096) / 146097;
  const int day_of_era = day - era * 146097;
  const int year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
  const int day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
  const int march_month = (5 * day_of_year + 2) / 153;
  const int month = march_month + (march_month < 10 ? 3 : -9);
  return {year_of_era + era * 400 + (month <= 2), month,
          day_of_year - (153 * march_month + 2) / 5 + 1};
}

constexpr int weekday(Date date) {
  return ((date.day + 4) % 7 + 7) % 7;  // Sunday is zero.
}

constexpr Date week_start(Date date, bool monday) {
  return {date.day - (weekday(date) + 7 - (monday ? 1 : 0)) % 7};
}

constexpr Date move_month(Date date, int direction) {
  const auto fields = civil_fields(date);
  const int index = fields.year * 12 + fields.month - 1 + direction;
  if (index < 12 || index >= 10000 * 12) return date;
  const int year = index / 12;
  const int month = index % 12 + 1;
  const int last = month_days(year, month);
  return civil_date(year, month, fields.day > last ? last : fields.day);
}

inline int read_digits(std::string_view text, size_t start, size_t length) {
  if (start > text.size() || length > text.size() - start) return -1;
  int value = 0;
  for (const char ch : text.substr(start, length)) {
    if (ch < '0' || ch > '9') return -1;
    value = value * 10 + ch - '0';
  }
  return value;
}

inline bool parse_date(std::string_view text, Date &date) {
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') return false;
  const int year = read_digits(text, 0, 4);
  const int month = read_digits(text, 5, 2);
  const int day = read_digits(text, 8, 2);
  if (year < 1 || day < 1 || day > month_days(year, month)) return false;
  date = civil_date(year, month, day);
  return true;
}

inline bool parse_instant(std::string_view text, int64_t &seconds) {
  if (text.size() < 20 || text.size() > 35 || (text[10] != 'T' && text[10] != ' ') ||
      text[13] != ':' || text[16] != ':') return false;
  Date date;
  if (!parse_date(text.substr(0, 10), date)) return false;
  const int hour = read_digits(text, 11, 2);
  const int minute = read_digits(text, 14, 2);
  const int second = read_digits(text, 17, 2);
  if (hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59) return false;

  auto zone = text.substr(19);
  if (zone.front() == '.') {
    const size_t end = zone.find_first_not_of("0123456789", 1);
    if (end == std::string_view::npos || end <= 1 || end > 10) return false;
    zone.remove_prefix(end);
  }
  int offset = 0;
  if (zone != "Z") {
    if (zone.size() != 6 || (zone[0] != '+' && zone[0] != '-') || zone[3] != ':') return false;
    const int hours = read_digits(zone, 1, 2);
    const int minutes = read_digits(zone, 4, 2);
    if (hours < 0 || hours > 23 || minutes < 0 || minutes > 59) return false;
    offset = (hours * 3600 + minutes * 60) * (zone[0] == '-' ? -1 : 1);
  }
  seconds = static_cast<int64_t>(date.day) * 86400 + hour * 3600 + minute * 60 + second - offset;
  return true;
}

struct Interval {
  int64_t start{0}, end{0};

  constexpr bool valid() const { return start < end; }
  constexpr bool overlaps(Interval other) const {
    return valid() && other.valid() && start < other.end && other.start < end;
  }
};

struct LocalDay {
  Date date;
  Interval instants;
};

inline int64_t local_midnight(Date date) {
  const auto fields = civil_fields(date);
  std::tm local{};
  local.tm_year = fields.year - 1900;
  local.tm_mon = fields.month - 1;
  local.tm_mday = fields.day;
  local.tm_isdst = -1;
  return std::mktime(&local);
}

inline LocalDay local_day(Date date) {
  return {date, {local_midnight(date), local_midnight({date.day + 1})}};
}

inline bool local_date(int64_t seconds, Date &out) {
  const auto timestamp = static_cast<time_t>(seconds);
  std::tm local{};
  if (timestamp != seconds || !localtime_r(&timestamp, &local)) return false;
  out = civil_date(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
  return true;
}

}  // namespace espcontrol::family_calendar
