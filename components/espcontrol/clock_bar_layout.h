#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace espcontrol::clockbar {
constexpr size_t MAX_ITEMS = 12;
constexpr size_t MAX_BYTES = 4096;

enum class DatePart : uint8_t { None, Day, Month, Year, Weekday };
using DateParts = std::array<DatePart, 4>;
constexpr DateParts DEFAULT_DATE_PARTS{DatePart::Day, DatePart::Month};
struct LocalDate {
  int day = 0;
  int month = 0;
  int year = 0;
  int day_of_week = 0;  // ESPTime uses 1 for Sunday through 7 for Saturday.
};

struct Element {
  std::string id, type, group, source, entity, label, unit;
  int precision = 0;
  std::string icon;
  bool subtle = false;
  DateParts date_parts = DEFAULT_DATE_PARTS;
};
inline bool sensor_type(const std::string &type) {
  for (const char *name : {"temperature", "humidity", "battery", "power", "energy", "illuminance", "pressure", "co2"})
    if (type == name) return true;
  return false;
}
inline bool valid_type(const std::string &type) {
  return sensor_type(type) || type == "weather" || type == "time" || type == "date" ||
         type == "network" || type == "night" || type == "device_battery";
}
inline DatePart date_part_from_name(std::string_view name) {
  if (name == "day") return DatePart::Day;
  if (name == "month") return DatePart::Month;
  if (name == "year") return DatePart::Year;
  if (name == "weekday") return DatePart::Weekday;
  return DatePart::None;
}
inline std::string format_date(const LocalDate &date, const DateParts &parts) {
  static constexpr const char *months[] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
  };
  static constexpr const char *weekdays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  if (date.day < 1 || date.day > 31 || date.month < 1 || date.month > 12 || date.year < 1) return "--";
  std::string text;
  for (const auto part : parts) {
    if (part == DatePart::None) break;
    if (!text.empty()) text += ' ';
    switch (part) {
      case DatePart::Day: text += std::to_string(date.day); break;
      case DatePart::Month: text += months[date.month - 1]; break;
      case DatePart::Year: text += std::to_string(date.year); break;
      case DatePart::Weekday:
        if (date.day_of_week < 1 || date.day_of_week > 7) return "--";
        text += weekdays[date.day_of_week - 1];
        break;
      case DatePart::None: break;
    }
  }
  return text;
}
struct MeasuredItem { size_t index; std::string group; int width; };
struct Placement { size_t index; int x, width; };
struct Layout { std::vector<Placement> items; int title_width = 0; };
inline Layout place(const std::vector<MeasuredItem> &input, int width, int gap, int title_width = 0) {
  std::vector<MeasuredItem> left, middle, right;
  for (const auto &item : input) {
    if (item.group == "left" && !title_width) left.push_back(item);
    else if (item.group == "middle") middle.push_back(item);
    else if (item.group == "right") right.push_back(item);
  }
  auto size = [gap](const std::vector<MeasuredItem> &items) {
    int result = items.empty() ? 0 : (static_cast<int>(items.size()) - 1) * gap;
    for (const auto &item : items) result += item.width;
    return result;
  };
  const int right_width = size(right);
  const int inset = std::max(title_width ? title_width : size(left), right_width);
  const int centre_space = width - 2 * (inset ? inset + gap : 0);
  while (!middle.empty() && size(middle) > centre_space) middle.pop_back();
  while (!left.empty() && size(left) + (right_width ? gap : 0) + right_width > width) left.pop_back();
  while ((size(right) > width || (title_width > 0 && size(right) + gap + std::min(title_width, 48) > width)) && !right.empty()) right.erase(right.begin());
  Layout result;
  const int rw = size(right);
  result.title_width = title_width ? std::max(0, std::min(title_width, width - rw - (rw ? gap : 0))) : 0;
  auto append = [&](const std::vector<MeasuredItem> &items, int x) {
    for (const auto &item : items) { result.items.push_back({item.index, x, item.width}); x += item.width + gap; }
  };
  append(left, 0);
  append(middle, (width - size(middle)) / 2);
  append(right, width - rw);
  return result;
}
}  // namespace espcontrol::clockbar
