#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "bounded_display_text.h"
#include "family_calendar_time.h"

namespace espcontrol::family_calendar {

constexpr uint8_t MAX_SOURCES = 8;
constexpr size_t MAX_SOURCE_BYTES = 96;
constexpr size_t MAX_TITLE_BYTES = 96;
constexpr size_t MAX_VIEW_DAYS = 42;

inline bool append_sources(std::array<std::string_view, MAX_SOURCES> &sources, uint8_t &count,
                           std::string_view list, char delimiter) {
  while (!list.empty()) {
    const auto separator = list.find(delimiter);
    auto name = list.substr(0, separator);
    const auto first = name.find_first_not_of(" \t");
    if (first == name.npos) return false;
    name = name.substr(first, name.find_last_not_of(" \t") - first + 1);
    if (name.substr(0, 9) != "calendar." || name.size() <= 9 || name.size() > MAX_SOURCE_BYTES ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_", 9) != name.npos || count == MAX_SOURCES) return false;
    const auto end = sources.begin() + count;
    if (std::find(sources.begin(), end, name) != end) return false;
    sources[count++] = name;
    if (separator == list.npos) return true;
    list.remove_prefix(separator + 1);
    if (list.empty()) return false;
  }
  return true;
}

struct Event {
  Interval interval;
  uint16_t title_offset{0};
  uint8_t source{0}, profiles{0}, slices{0};
  bool all_day{false}, tentative{false};

  bool active_at(int64_t now, Date today) const {
    const int64_t point = all_day ? today.day : now;
    return interval.start <= point && point < interval.end;
  }

  bool occurs_on(LocalDay day) const {
    const int64_t civil = day.date.day;
    return interval.overlaps(all_day ? Interval{civil, civil + 1} : day.instants);
  }

  int compare_slot(const Event &other) const {
    if (all_day != other.all_day) return all_day ? -1 : 1;
    if (interval.start != other.interval.start) return interval.start < other.interval.start ? -1 : 1;
    if (interval.end != other.interval.end) return interval.end < other.interval.end ? -1 : 1;
    return 0;
  }
};
static_assert(sizeof(Event) <= 24, "Family Calendar summary record exceeds its memory budget");

struct EventDates { Date first, last; };

inline EventDates event_dates(const Event &event, Date fallback) {
  if (event.all_day) return {{static_cast<int32_t>(event.interval.start)}, {static_cast<int32_t>(event.interval.end - 1)}};
  EventDates result{fallback, fallback};
  local_date(event.interval.start, result.first);
  local_date(event.interval.end, result.last);
  return result;
}

struct EventSelection {
  Event event;
  char title[MAX_TITLE_BYTES + 1]{};
  bool open{false};

  template<typename Snapshot>
  bool select(const Snapshot &snapshot, size_t index) {
    if (index >= snapshot.count()) return false;
    event = snapshot.event(index);
    pages::copy_display_text(title, sizeof(title), snapshot.title(event));
    open = true;
    return true;
  }
};

inline bool parse_event_interval(std::string_view start, std::string_view end, Event &event) {
  const bool all_day = start.size() == 10;
  if (all_day != (end.size() == 10)) return false;
  Interval interval;
  if (all_day) {
    Date first, last;
    if (!parse_date(start, first) || !parse_date(end, last)) return false;
    interval = {first.day, last.day};
  } else if (!parse_instant(start, interval.start) || !parse_instant(end, interval.end)) {
    return false;
  }
  if (!interval.valid()) return false;
  event.interval = interval;
  event.all_day = all_day;
  return true;
}

struct ProfileFilter {
  uint8_t selected{UINT8_MAX};
  bool unassigned{true};

  constexpr bool matches(uint8_t profiles) const {
    return profiles == 0 ? unassigned : (profiles & selected) != 0;
  }
};

enum class AppendResult { ADDED, NO_SPACE, INVALID };

// Caller allocates the snapshot only when the feature is in use. Titles are
// NUL-terminated and referenced by offset so sorting moves only event records.
template<size_t EventCapacity, size_t TextCapacity>
class EventSnapshot {
 public:
  static_assert(EventCapacity > 0 && TextCapacity > 0 && TextCapacity <= UINT16_MAX);
  static constexpr size_t CAPACITY = EventCapacity;

  void clear() { count_ = text_used_ = 0; }
  size_t count() const { return count_; }
  size_t text_bytes() const { return text_used_; }
  bool can_append(size_t events, size_t bytes) const {
    return events <= EventCapacity - count_ && bytes <= TextCapacity - text_used_;
  }

  AppendResult append(Event event, std::string_view title) {
    if (event.source >= MAX_SOURCES || !event.interval.valid()) return AppendResult::INVALID;
    if (count_ == EventCapacity) return AppendResult::NO_SPACE;
    char name[MAX_TITLE_BYTES + 1];
    const auto result = pages::copy_display_text(name, sizeof(name), title);
    return store(event, name, result.bytes + 1);
  }

  // Snapshot titles are already validated, bounded UTF-8. Moving a row
  // between banks only changes its title offset and slice membership.
  template<size_t Rows, size_t Bytes>
  AppendResult copy_row(const EventSnapshot<Rows, Bytes> &source, size_t index, uint8_t slices) {
    auto event = source.event(index);
    event.slices = slices;
    const char *name = source.title(event);
    return store(event, name, std::char_traits<char>::length(name) + 1);
  }

  void sort() {
    const auto before = [](const Event &a, const Event &b) {
      const int order = a.compare_slot(b);
      return order ? order < 0 : a.title_offset < b.title_offset;
    };
    const auto end = events_.begin() + count_;
    if (!std::is_sorted(events_.begin(), end, before)) std::sort(events_.begin(), end, before);
  }

  // Only the retained prefix is sorted while a reply is being merged.
  size_t first_slot(const Event &target, size_t retained) const {
    const auto before = [](const Event &a, const Event &b) { return a.compare_slot(b) < 0; };
    return std::lower_bound(events_.begin(), events_.begin() + retained, target, before) - events_.begin();
  }

  const Event &event(size_t index) const { return events_[index]; }
  Event &event(size_t index) { return events_[index]; }
  const char *title(const Event &event) const { return text_.data() + event.title_offset; }

  // The offset counts matching events. Return the exact remaining count even
  // when the caller has space for only the first visible rows.
  template<typename Visit>
  size_t day_rows(LocalDay day, ProfileFilter filter, size_t offset, size_t limit, Visit visit,
                  uint8_t membership = 0) const {
    size_t matches = 0;
    for (size_t index = 0; index < count_; ++index) {
      const auto &event = events_[index];
      if ((membership && (event.slices & membership) == 0) ||
          !filter.matches(event.profiles) || !event.occurs_on(day)) continue;
      if (matches >= offset && matches - offset < limit) visit(index, event, title(event));
      ++matches;
    }
    return matches > offset ? matches - offset : 0;
  }

 private:
  AppendResult store(Event event, const char *name, size_t bytes) {
    if (!can_append(1, bytes)) return AppendResult::NO_SPACE;
    event.title_offset = static_cast<uint16_t>(text_used_);
    std::copy_n(name, bytes, text_.data() + text_used_);
    text_used_ += bytes;
    events_[count_++] = event;
    return AppendResult::ADDED;
  }

  std::array<Event, EventCapacity> events_;
  std::array<char, TextCapacity> text_;
  size_t count_{0}, text_used_{0};
};

using CompactSnapshot = EventSnapshot<128, 12 * 1024>;
using StandardSnapshot = EventSnapshot<192, 16 * 1024>;

}  // namespace espcontrol::family_calendar
