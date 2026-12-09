#pragma once

#include <array>
#include <bitset>
#include <cstring>

#include "family_calendar_range.h"
#include "family_calendar_response.h"

namespace espcontrol::family_calendar {

struct SliceStatus {
  int64_t updated{0};
  bool seen{false}, partial{false}, failed{false};
};

// The published bank can be read without working buffers. An interrupted
// result cannot replace the published data.
template<typename Snapshot>
class EventRangeCache {
 public:
  struct Bank {
    Snapshot events;
    std::array<std::array<SliceStatus, MAX_SOURCES>, MAX_SLICES> coverage{};
    Window window{};
  };
  using Incoming = EventSnapshot<MAX_RESPONSE_EVENTS, MAX_RESPONSE_BYTES>;
  struct Storage {
    Bank *published;
    Bank *spare{nullptr};
    Incoming *incoming{nullptr};
  };

  explicit EventRangeCache(Bank &published) : storage_{&published} {}
  EventRangeCache(const EventRangeCache &) = delete;
  EventRangeCache &operator=(const EventRangeCache &) = delete;

  void set_working_buffers(Bank *spare, Incoming *incoming) {
    storage_.spare = spare;
    storage_.incoming = incoming;
  }

  Incoming *prepare_incoming(Incoming *(*allocate)()) {
    if (!storage_.incoming && allocate) storage_.incoming = allocate();
    return storage_.incoming;
  }

  Storage storage() const { return storage_; }
  const Snapshot &snapshot() const { return storage_.published->events; }
  Window window() const { return storage_.published->window; }

  template<typename Visit>
  size_t day_rows(LocalDay day, ProfileFilter filter, size_t offset, size_t limit, Visit visit) const {
    const auto slice = window().slice_for(day.date);
    return slice == MAX_SLICES ? 0 : snapshot().day_rows(day, filter, offset, limit, visit, 1u << slice);
  }

  SliceStatus status(Date date, uint8_t source) const {
    const auto slice = window().slice_for(date);
    return slice == MAX_SLICES || source >= MAX_SOURCES ? SliceStatus{} : storage_.published->coverage[slice][source];
  }

  int64_t last_update(DateRange visible) const {
    int64_t updated = 0;
    for (uint8_t slice = 0; slice < window().slice_count(); ++slice) {
      const auto range = window().slice(slice);
      if (range.first.day >= visible.end().day || visible.first.day >= range.end().day) continue;
      for (const auto &source : storage_.published->coverage[slice])
        if (source.seen) updated = std::max(updated, source.updated);
    }
    return updated;
  }

  void mark_failure(Window window, uint8_t slice, uint8_t source) {
    if (window == this->window() && slice < window.slice_count() && source < MAX_SOURCES) {
      storage_.published->coverage[slice][source].failed = true;
    }
  }

  Coverage accept(Window window, uint8_t slice, uint8_t source, uint8_t profiles,
                  std::string_view payload, int64_t updated, uint8_t *changed_slices = nullptr,
                  Bank *(*allocate_spare)() = nullptr, Incoming *(*allocate_incoming)() = nullptr) {
    if (changed_slices) *changed_slices = UINT8_MAX;
    if (!window.valid() || slice >= window.slice_count() || source >= MAX_SOURCES) return Coverage::MALFORMED;
    const bool empty = payload == "FC1C\n." || payload == "FC2C\n.";
    auto result = Coverage::COMPLETE;
    Incoming *incoming = nullptr;
    if (!empty) {
      incoming = prepare_incoming(allocate_incoming);
      if (!incoming) {
        mark_failure(window, slice, source);
        return Coverage::MALFORMED;
      }
      incoming->clear();
      result = decode_response(payload, source, profiles, *incoming);
      if (result == Coverage::MALFORMED) {
        mark_failure(window, slice, source);
        return result;
      }
    }

    auto &published = *storage_.published;
    const bool same_window = window == published.window;
    const auto membership = static_cast<uint8_t>(1u << slice);
    auto &status = published.coverage[slice][source];
    uint8_t changed = same_window ? membership : UINT8_MAX;
    // Decoding has finished. A new range has no retained rows, and the
    // first reply for a source/slice can only add or extend occurrences.
    // Reserve for the worst case (no shared rows) before changing live data.
    if (!same_window || (!status.seen && incoming &&
        published.events.can_append(incoming->count(), incoming->text_bytes()))) {
      if (!same_window) {
        published.events.clear();
        published.coverage = {};
        published.window = window;
      }
      if (incoming) {
        if (!merge_incoming(published.events, membership, *incoming, changed)) result = Coverage::PARTIAL;
        published.events.sort();
      }
      status = {updated, true, result == Coverage::PARTIAL, false};
      if (changed_slices) *changed_slices = changed;
      return result;
    }
    const bool was_complete = status.seen && !status.partial && !status.failed;
    // HA may interleave all-day and timed events. Compare in the same order
    // as the published bank so an unchanged refresh needs no spare bank.
    if (was_complete && incoming && result == Coverage::COMPLETE) incoming->sort();
    if (result == Coverage::COMPLETE && (empty || was_complete) &&
        matches_published(source, membership, incoming)) {
      status = {updated, true, false, false};
      if (changed_slices) *changed_slices = was_complete ? 0 : membership;
      return result;
    }
    if (!storage_.spare && allocate_spare) storage_.spare = allocate_spare();
    if (!storage_.spare) {
      mark_failure(window, slice, source);
      return Coverage::MALFORMED;
    }
    auto &candidate = *storage_.spare;
    candidate.events.clear();
    copy_retained(candidate.events, source, membership, result == Coverage::COMPLETE);
    bool fits = !incoming || merge_incoming(candidate.events, membership, *incoming, changed);
    candidate.coverage = published.coverage;
    // Day keeps nearby dates for navigation. They must not crowd out the day
    // being opened. On pressure keep its other sources, then retry in the same bank.
    if (!fits && window.days_per_slice == 1 && window.slice_count() > 1) {
      candidate.events.clear();
      copy_retained(candidate.events, source, membership, result == Coverage::COMPLETE, membership);
      fits = merge_incoming(candidate.events, membership, *incoming, changed);
      candidate.coverage = {};
      candidate.coverage[slice] = published.coverage[slice];
      changed = UINT8_MAX;
    }
    if (!fits) result = Coverage::PARTIAL;
    if (incoming) candidate.events.sort();  // Retained records are already sorted.
    candidate.coverage[slice][source] = {updated, true, result == Coverage::PARTIAL, false};
    candidate.window = window;
    std::swap(storage_.published, storage_.spare);
    if (changed_slices) *changed_slices = changed;
    return result;
  }

 private:
  // A complete repeat in published order needs only a new freshness timestamp.
  // Compare occurrences individually so identical titles retain their multiplicity.
  bool matches_published(uint8_t source, uint8_t membership, const Incoming *incoming) const {
    const size_t count = incoming ? incoming->count() : 0;
    const auto &published = snapshot();
    size_t next = 0;
    for (size_t i = 0; i < published.count(); ++i) {
      const auto &old = published.event(i);
      if (old.source != source || !(old.slices & membership)) continue;
      if (next == count) return false;
      const auto &event = incoming->event(next++);
      if (old.interval.start != event.interval.start || old.interval.end != event.interval.end ||
          old.all_day != event.all_day || old.tentative != event.tentative || old.profiles != event.profiles ||
          std::strcmp(published.title(old), incoming->title(event)) != 0) return false;
    }
    return next == count;
  }

  void copy_retained(Snapshot &candidate, uint8_t source, uint8_t membership, bool complete,
                     uint8_t keep = UINT8_MAX) const {
    const auto &previous = snapshot();
    for (size_t index = 0; index < previous.count(); ++index) {
      auto event = previous.event(index);
      event.slices &= keep;
      if (event.source == source && complete) event.slices &= ~membership;
      if (event.slices != 0) candidate.append(event, previous.title(event));
    }
  }

  static bool merge_incoming(Snapshot &candidate, uint8_t membership, const Incoming &incoming, uint8_t &changed) {
    // Mark each matched row once per response. If two source events have the
    // same time and visible title they still occupy two rows. A multi-day row
    // returned by adjacent slices is shown once with multiple membership bits.
    std::bitset<Snapshot::CAPACITY> matched;
    const size_t retained = candidate.count();
    bool complete = true;
    for (size_t index = 0; index < incoming.count(); ++index) {
      auto event = incoming.event(index);
      const char *title = incoming.title(event);
      size_t match = 0;
      for (; match < retained; ++match) {
        auto &cached = candidate.event(match);
        if (matched[match] || cached.source != event.source || cached.all_day != event.all_day ||
            cached.interval.start != event.interval.start || cached.interval.end != event.interval.end ||
            std::strcmp(candidate.title(cached), title) != 0) continue;
        if (cached.tentative != event.tentative || cached.profiles != event.profiles) changed |= cached.slices;
        cached.slices |= membership;
        cached.tentative = event.tentative;
        cached.profiles = event.profiles;
        break;
      }
      if (match == retained) {
        event.slices = membership;
        if (candidate.append(event, title) != AppendResult::ADDED) complete = false;
      } else matched[match] = true;
    }
    return complete;
  }

  Storage storage_;
};

using CompactEventCache = EventRangeCache<CompactSnapshot>;
using StandardEventCache = EventRangeCache<StandardSnapshot>;
static_assert(sizeof(CompactEventCache::Bank) < 16 * 1024);
static_assert(2 * sizeof(CompactEventCache::Bank) + sizeof(CompactEventCache::Incoming) < 37 * 1024);
static_assert(2 * sizeof(StandardEventCache::Bank) + sizeof(StandardEventCache::Incoming) < 48 * 1024);

}  // namespace espcontrol::family_calendar
