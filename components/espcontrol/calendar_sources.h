#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace espcontrol::family_calendar {

constexpr uint8_t MAX_SOURCES = 8;
// Now and Next can open the modal with a longer primary ID than the
// multi-calendar editor accepts for its additional sources.
constexpr size_t MAX_CALENDAR_ENTITY_BYTES = 127;
constexpr size_t MAX_ADDITIONAL_SOURCE_BYTES = 96;
constexpr size_t SOURCE_LIST_BYTES = MAX_CALENDAR_ENTITY_BYTES + 1 +
    (MAX_SOURCES - 1) * (MAX_ADDITIONAL_SOURCE_BYTES + 1);

inline bool valid_calendar_entity(std::string_view name) {
  constexpr std::string_view prefix = "calendar.";
  if (name.size() <= prefix.size() || name.size() > MAX_CALENDAR_ENTITY_BYTES ||
      name.substr(0, prefix.size()) != prefix) return false;
  for (const char c : name.substr(prefix.size()))
    if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_') return false;
  return true;
}

using SourceViews = std::array<std::string_view, MAX_SOURCES>;

inline bool append_sources(SourceViews &sources, uint8_t &count, std::string_view list, char delimiter) {
  while (!list.empty()) {
    const auto separator = list.find(delimiter);
    auto name = list.substr(0, separator);
    const auto first = name.find_first_not_of(" \t");
    if (first == name.npos) return false;
    name = name.substr(first, name.find_last_not_of(" \t") - first + 1);
    if (count >= MAX_SOURCES || !valid_calendar_entity(name) ||
        (count && name.size() > MAX_ADDITIONAL_SOURCE_BYTES)) return false;
    const auto end = sources.begin() + count;
    if (std::find(sources.begin(), end, name) != end) return false;
    sources[count++] = name;
    if (separator == list.npos) return true;
    list.remove_prefix(separator + 1);
    if (list.empty()) return false;
  }
  return true;
}

inline bool card_sources(SourceViews &names, uint8_t &count, std::string_view primary, std::string_view additional) {
  count = 0;
  return append_sources(names, count, primary, '|') && count == 1 &&
      append_sources(names, count, additional, '|');
}

// The modal outlives the decoded options. Own each ID once, with a terminator
// for LVGL labels and offsets for length-aware Home Assistant requests.
class CalendarSources {
 public:
  bool load(std::string_view primary, std::string_view additional = {}) {
    SourceViews names;
    uint8_t count;
    const bool valid = card_sources(names, count, primary, additional);
    assign(names, valid ? count : 0);
    return valid;
  }

  bool load_preview(std::string_view list) {
    SourceViews names;
    uint8_t count = 0;
    const bool valid = append_sources(names, count, list, ',');
    assign(names, valid ? count : 0);
    return valid;
  }

  uint8_t size() const { return count_; }
  std::string_view operator[](size_t index) const {
    const size_t start = offsets_[index];
    return {names_ + start, offsets_[index + 1] - start - 1};
  }

 private:
  void assign(const SourceViews &names, uint8_t count) {
    for (uint8_t i = 0; i < count; ++i) {
      auto *target = names_ + offsets_[i];
      std::memcpy(target, names[i].data(), names[i].size());
      target[names[i].size()] = '\0';
      offsets_[i + 1] = offsets_[i] + names[i].size() + 1;
    }
    count_ = count;
  }

  char names_[SOURCE_LIST_BYTES];
  uint16_t offsets_[MAX_SOURCES + 1]{};
  uint8_t count_{0};
};

}  // namespace espcontrol::family_calendar
