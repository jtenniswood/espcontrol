#pragma once

#include <bitset>
#include <cstdlib>
#include <cstring>

#include "family_calendar_range.h"

namespace espcontrol::family_calendar {

// The same local midnight is used by adjacent tiles and by successive source
// replies. Keep exact libc results, including DST changes and skipped dates.
class MonthMidnights {
 public:
  void select(Date first) {
    const char *zone = std::getenv("TZ");
    if (known_zone_ && first.day == first_.day && zone && std::strcmp(zone, zone_) == 0) return;
    ready_.reset();
    first_ = first;
    known_zone_ = zone && std::strlen(zone) < sizeof(zone_);
    if (known_zone_) std::strcpy(zone_, zone);
  }

  const int64_t *boundaries(size_t first, size_t count) {
    for (size_t day = first; day <= first + count; ++day) {
      if (ready_[day]) continue;
      instants_[day] = local_midnight({first_.day + static_cast<int32_t>(day)});
      ready_[day] = true;
    }
    return instants_.data() + first;
  }

 private:
  Date first_{};
  std::bitset<MAX_VIEW_DAYS + 1> ready_;
  std::array<int64_t, MAX_VIEW_DAYS + 1> instants_{};
  char zone_[64]{};
  bool known_zone_{false};
};

struct MonthCell {
  uint8_t total{0};
  uint8_t events[2]{};
  bool complete{false};
};

template<typename Snapshot>
void collect_month_events(MonthCell *cells, MonthMidnights &midnights, DateRange range,
                          const Snapshot &events, const Window *published) {
  static_assert(Snapshot::CAPACITY <= UINT8_MAX);
  for (int day = 0; day < range.days; ++day) cells[day].total = 0;
  if (!events.count()) return;
  midnights.select(range.first);
  const Window source = published ? *published : Window{range, MAX_SLICE_DAYS};
  for (uint8_t slice = 0; slice < source.slice_count(); ++slice) {
    const auto dates = source.slice(slice);
    const int first = std::max(dates.first.day, range.first.day);
    const int end = std::min(dates.end().day, range.end().day);
    if (first >= end) continue;
    const int offset = first - range.first.day;
    const int days = end - first;
    const int64_t *bounds = nullptr;
    for (size_t index = 0; index < events.count(); ++index) {
      const auto &event = events.event(index);
      if (published && !(event.slices & (1u << slice))) continue;
      if (!event.all_day && !bounds) bounds = midnights.boundaries(offset, days);
      for (int day = 0; day < days; ++day) {
        const Interval tile = event.all_day ? Interval{first + day, first + day + 1} :
                                             Interval{bounds[day], bounds[day + 1]};
        if (!event.interval.overlaps(tile)) continue;
        auto &cell = cells[offset + day];
        if (cell.total < std::size(cell.events)) cell.events[cell.total] = index;
        ++cell.total;
      }
    }
  }
}

}  // namespace espcontrol::family_calendar
