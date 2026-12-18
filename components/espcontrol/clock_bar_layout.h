#pragma once
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace espcontrol::clockbar {
constexpr size_t MAX_ITEMS = 12;
constexpr size_t MAX_BYTES = 4096;
struct Element {
  std::string id, type, group, source, entity, label, unit;
  int precision = 0;
  std::string icon;
  bool subtle = false;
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
inline std::string format_date(int day, int month) {
  static constexpr const char *months[] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
  };
  if (day < 1 || day > 31 || month < 1 || month > 12) return "--";
  char text[7];
  std::snprintf(text, sizeof(text), "%d %s", day, months[month - 1]);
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
