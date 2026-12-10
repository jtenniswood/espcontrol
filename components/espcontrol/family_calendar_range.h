#pragma once

#include <cstdint>

#include "family_calendar_events.h"

namespace espcontrol::family_calendar {

constexpr uint8_t MAX_SLICES = 7, MAX_SLICE_DAYS = 7;

struct DateRange {
  Date first;
  uint8_t days{0};

  constexpr Date end() const { return {first.day + days}; }
  constexpr bool contains(Date date) const { return date.day >= first.day && date.day < end().day; }
};

struct Window {
  DateRange range;
  uint8_t days_per_slice{1};

  constexpr uint8_t slice_count() const {
    return days_per_slice ? (range.days + days_per_slice - 1) / days_per_slice : 0;
  }
  constexpr bool valid() const {
    return range.days <= MAX_VIEW_DAYS && days_per_slice <= MAX_SLICE_DAYS &&
        slice_count() > 0 && slice_count() <= MAX_SLICES;
  }
  constexpr bool operator==(Window other) const {
    return range.first.day == other.range.first.day && range.days == other.range.days &&
        days_per_slice == other.days_per_slice;
  }
  constexpr uint8_t slice_for(Date date) const {
    return valid() && range.contains(date) ? (date.day - range.first.day) / days_per_slice : MAX_SLICES;
  }
  constexpr DateRange slice(uint8_t index) const {
    if (!valid() || index >= slice_count()) return {};
    const uint8_t skipped = index * days_per_slice;
    const uint8_t remaining = range.days - skipped;
    return {{range.first.day + skipped}, remaining < days_per_slice ? remaining : days_per_slice};
  }
};

enum class CalendarView { DAY, MONTH, SCHEDULE };

// Match cells whose edges are each computed as floor(index * extent / count).
constexpr int grid_index_at(int position, int extent, int count) {
  return position < 0 || position >= extent ? -1 : ((position + 1) * count - 1) / extent;
}

constexpr int week_column_at(int x, int width) {
  return grid_index_at(x, width, 7);
}

constexpr Window view_window(Date selected, CalendarView view, bool monday, uint8_t schedule_days = 1) {
  switch (view) {
    case CalendarView::DAY:
      // A week of single-day slices keeps adjacent loaded dates handy while
      // letting a busy day have the full response budget.
      return {{week_start(selected, monday), 7}, 1};
    case CalendarView::MONTH: {
      const auto month = civil_fields(selected);
      const auto first = civil_date(month.year, month.month, 1);
      const auto grid_start = week_start(first, monday);
      const int occupied = first.day - grid_start.day + month_days(month.year, month.month);
      return {{grid_start, static_cast<uint8_t>(((occupied + 6) / 7) * 7)}, 7};
    }
    case CalendarView::SCHEDULE: {
      const uint8_t days = schedule_days < 1 ? 1 : schedule_days > MAX_SLICE_DAYS ? MAX_SLICE_DAYS : schedule_days;
      return {{selected, days}, days};
    }
  }
  return {};
}

}  // namespace espcontrol::family_calendar
