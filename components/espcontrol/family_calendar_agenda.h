#pragma once

#include "family_calendar_events.h"

namespace espcontrol::family_calendar {

class DayAgenda {
 public:
  void clear() { count_ = 0; }
  void append(size_t event) {
    if (count_ < events_.size() && event < events_.size()) events_[count_++] = event;
  }
  int rows() const { return count_; }
  int event_index(int row) const { return row >= 0 && row < count_ ? events_[row] : -1; }

  int clamp_scroll(int position, int viewport, int row_height, int gap) const {
    const int content = rows() * (row_height + gap) - gap;
    return std::clamp(position, 0, std::max(0, content - viewport));
  }

  int hit(int offset, int row_height, int gap) const {
    const int step = row_height + gap;
    return offset >= 0 && offset % step < row_height ? event_index(offset / step) : -1;
  }

 private:
  std::array<uint8_t, CompactSnapshot::CAPACITY> events_{};
  uint16_t count_{0};
};

}  // namespace espcontrol::family_calendar
