#pragma once

#include <cstdio>
#include <string_view>

namespace espcontrol {
// The date parsers have already checked the digits and separators of YYYY-MM-DD or DD/MM/YYYY.
inline int calendar_weekday(std::string_view date, int day, int month) {
  const auto year = date.substr(date[4] == '-' ? 0 : 6, 4);
  int y = 0;
  for (char digit : year) y = y * 10 + (digit - '0');
  constexpr int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool leap = y % 4 == 0 && (y % 100 != 0 || y % 400 == 0);
  if (!y || day > days[month - 1] + (month == 2 && leap)) return 0;
  // Gregorian weekday, using ESPTime's Sunday=1 convention.
  constexpr int offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  y -= month < 3;
  return 1 + (y + y / 4 - y / 100 + y / 400 + offsets[month - 1] + day) % 7;
}

inline void calendar_caption(char* output, size_t size, int weekday, int day, const char* month) {
  constexpr const char* prefixes[] = {"", "Sun ", "Mon ", "Tue ", "Wed ", "Thu ", "Fri ", "Sat "};
  const auto* prefix = prefixes[weekday >= 1 && weekday <= 7 ? weekday : 0];
  if (day)
    std::snprintf(output, size, "%s%d %s", prefix, day, month);
  else
    std::snprintf(output, size, "%s%s", prefix, month);
}
}  // namespace espcontrol
