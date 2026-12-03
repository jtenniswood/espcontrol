#pragma once

#include "family_calendar_range.h"

namespace espcontrol::family_calendar {

constexpr int MINUTES_PER_DAY = 24 * 60;
constexpr uint8_t SCHEDULE_LANES = 3;
constexpr uint8_t SCHEDULE_BLOCK_LIMIT = 24;
constexpr uint8_t SCHEDULE_NO_EVENT = UINT8_MAX;
constexpr uint8_t SCHEDULE_ALL_DAY_ROWS = 2;

constexpr uint8_t schedule_columns(int viewport_width, int grid_width, int gutter) {
  return viewport_width <= 480 ? 1 : std::clamp((grid_width - gutter) / 160, 1, static_cast<int>(MAX_SLICE_DAYS));
}

constexpr uint8_t schedule_day_count(int viewport_width, int grid_width, int gutter, uint8_t requested) {
  return std::min<uint8_t>(schedule_columns(viewport_width, grid_width, gutter), requested ? requested : 5);
}

struct ScheduleSpan {
  uint8_t event, first, end, lane;
  uint8_t title_lines{1};
};

class ScheduleAllDayBand {
 public:
  void clear() {
    count_ = 0;
    occupied_.fill(0);
  }
  ScheduleSpan *begin() { return spans_.data(); }
  ScheduleSpan *end() { return begin() + count_; }
  const ScheduleSpan *begin() const { return spans_.data(); }
  const ScheduleSpan *end() const { return begin() + count_; }

  void place(uint8_t event, uint8_t days, uint8_t rows) {
    for (uint8_t first = 0; first < MAX_SLICE_DAYS;) {
      if (!(days & (1u << first))) {
        ++first;
        continue;
      }
      uint8_t end = first + 1;
      while (end < MAX_SLICE_DAYS && (days & (1u << end))) ++end;
      const auto run = static_cast<uint8_t>(((1u << end) - 1) ^ ((1u << first) - 1));
      for (uint8_t lane = 0; lane < std::min<uint8_t>(rows, occupied_.size()); ++lane) {
        if (occupied_[lane] & run) continue;
        spans_[count_++] = {event, first, end, lane};
        occupied_[lane] |= run;
        break;
      }
      first = end;
    }
  }

  const ScheduleSpan *at(int day, int lane) const {
    for (const auto &span : *this)
      if (span.lane == lane && day >= span.first && day < span.end) return &span;
    return nullptr;
  }

  unsigned visible(int day) const {
    return static_cast<bool>(occupied_[0] & (1u << day)) + static_cast<bool>(occupied_[1] & (1u << day));
  }

 private:
  std::array<ScheduleSpan, SCHEDULE_ALL_DAY_ROWS * MAX_SLICE_DAYS> spans_{};
  std::array<uint8_t, SCHEDULE_ALL_DAY_ROWS> occupied_{};
  uint8_t count_{0};
};

inline int local_minute(int64_t seconds, bool round_up = false) {
  const auto timestamp = static_cast<time_t>(seconds);
  std::tm local{};
  if (timestamp != seconds || !localtime_r(&timestamp, &local)) return -1;
  return local.tm_hour * 60 + local.tm_min + (round_up && local.tm_sec != 0);
}

struct ScheduleBlock {
  uint16_t start{0}, end{0};
  uint8_t index{SCHEDULE_NO_EVENT};
  uint8_t lane : 2, lanes : 2, continues_before : 1, continues_after : 1;
  uint8_t title_lines{1};

  constexpr ScheduleBlock() : lane(0), lanes(1), continues_before(0), continues_after(0) {}
};

static_assert(SCHEDULE_LANES < 4 && sizeof(ScheduleBlock) <= 8);

inline bool schedule_block(LocalDay day, const Event &event, ScheduleBlock &block) {
  if (event.all_day || !event.interval.overlaps(day.instants)) return false;
  block.continues_before = event.interval.start < day.instants.start;
  block.continues_after = event.interval.end > day.instants.end;
  const auto start = block.continues_before ? 0 : local_minute(event.interval.start);
  const auto end = event.interval.end >= day.instants.end ? MINUTES_PER_DAY : local_minute(event.interval.end, true);
  if (start < 0 || end < 0) return false;
  // On a fall-back day a real event can end at an earlier wall-clock reading.
  // Give it a visible block and keep its original instants for event details.
  const auto clipped_start = std::max(event.interval.start, day.instants.start);
  const auto clipped_end = std::min(event.interval.end, day.instants.end);
  const auto elapsed = (clipped_end - clipped_start + 59) / 60;
  block.start = start;
  block.end = end > start ? end : std::min<int64_t>(MINUTES_PER_DAY, start + elapsed);
  return true;
}

struct ScheduleDay {
  std::array<ScheduleBlock, SCHEDULE_BLOCK_LIMIT> blocks{};
  uint8_t count{0};
  uint16_t all_day{0}, hidden{0};
  bool complete{false};

  void add(LocalDay day, size_t index, const Event &event) {
    if (index >= SCHEDULE_NO_EVENT) return;
    if (event.all_day) {
      ++all_day;
      return;
    }
    if (count == blocks.size()) {
      ++hidden;
      return;
    }
    auto &block = blocks[count];
    if (!schedule_block(day, event, block)) return;
    block.index = index;
    ++count;
  }

  void assign_lanes() {
    auto last = blocks.begin() + count;
    std::sort(blocks.begin(), last, [](const ScheduleBlock &a, const ScheduleBlock &b) {
      if (a.start != b.start) return a.start < b.start;
      if (a.end != b.end) return a.end > b.end;
      return a.index < b.index;
    });
    std::array<uint16_t, SCHEDULE_LANES> occupied_until{};
    uint8_t first = 0, lanes = 1;
    uint16_t cluster_end = 0;
    for (uint8_t index = 0; index < count; ++index) {
      auto &block = blocks[index];
      if (block.start >= cluster_end) {
        for (; first < index; ++first) blocks[first].lanes = lanes;
        lanes = 1;
      }
      cluster_end = std::max(cluster_end, block.end);
      block.lane = 0;
      while (block.lane < SCHEDULE_LANES && occupied_until[block.lane] > block.start) ++block.lane;
      if (block.lane == SCHEDULE_LANES) {
        ++hidden;
      } else {
        occupied_until[block.lane] = block.end;
        lanes = std::max<uint8_t>(lanes, block.lane + 1);
      }
    }
    for (; first < count; ++first) blocks[first].lanes = lanes;
  }
};

}  // namespace espcontrol::family_calendar
