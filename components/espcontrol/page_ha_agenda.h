#pragma once

// Include after the shared Home Assistant action helpers.
#include <algorithm>
#include <new>

#include "button_grid_limits.h"
#include "calendar_sources.h"
#include "page_agenda.h"
#include "page_store_runtime.h"

namespace espcontrol::pages {
// Each request targets one calendar. Keep the projection in flash and send
// the entity only as action data, so no template is built on the device.
inline constexpr char AGENDA_RESPONSE_TEMPLATE[] =
    "{% set items = (response.values() | first)['events'] %}"
    "{% set local_now = now() %}"
    "{% set now_ts = as_timestamp(local_now) %}"
    "{% set tomorrow = local_now.date() + timedelta(days=1) %}"
    "{% set midnight = as_timestamp(today_at() + timedelta(days=1)) %}"
    "{% set tomorrow_end = as_timestamp(today_at() + timedelta(days=2)) %}"
    "{% set ns = namespace(today=[], tomorrow=[], current=none, upcoming=none, boundary=midnight) %}"
    "{% for event in items %}"
      "{% set all_day = event.start | length == 10 %}"
      "{% set start = as_datetime(event.start, none) %}"
      "{% set end = as_datetime(event.end, none) %}"
      "{% if start is not none and end is not none %}"
        "{% set start = as_local(start.replace(tzinfo=local_now.tzinfo) if start.tzinfo is none else start) %}"
        "{% set end = as_local(end.replace(tzinfo=local_now.tzinfo) if end.tzinfo is none else end) %}"
        "{% set from_ts = as_timestamp(start) %}{% set to_ts = as_timestamp(end) %}"
        "{% if to_ts > now_ts %}"
          "{% set row = {'rank': 0 if all_day else 1, 'start': from_ts, 'end': to_ts, "
            "'time': 'A' if all_day else start.strftime('%H:%M'), "
            "'end_time': '' if all_day else end.strftime('%H:%M'), "
            "'day': 'T' if start.date() == tomorrow else start.strftime('%d/%m') if start.date() > tomorrow else '', "
            "'title': (event.summary or '')[:96] | replace('\\n', ' ') | replace('\\r', ' ') } %}"
          "{% if from_ts < midnight %}{% set ns.today = ns.today + [row] %}{% endif %}"
          "{% if from_ts < tomorrow_end and to_ts > midnight %}{% set ns.tomorrow = ns.tomorrow + [row] %}{% endif %}"
          "{% if from_ts <= now_ts %}"
            "{% set ns.boundary = [ns.boundary, to_ts] | min %}"
            "{% if not ns.current or row.rank > ns.current.rank or "
                "(row.rank == ns.current.rank and from_ts < ns.current.start) %}"
              "{% set ns.current = row %}"
            "{% endif %}"
          "{% elif not ns.upcoming or from_ts < ns.upcoming.start %}"
            "{% set ns.upcoming = row %}"
          "{% endif %}"
        "{% endif %}"
      "{% endif %}"
    "{% endfor %}"
    "{% set boundary = [ns.boundary, ns.upcoming.start if ns.upcoming else midnight] | min %}"
    "{{ 'AG7\\n' ~ ((boundary - now_ts) | round(0,'ceil') | int) ~ '\\n' }}"
    "{% for event in [ns.current, ns.upcoming] %}"
      "{% if event %}"
        "{% set deadline = event.end if loop.first else event.start %}"
        "{% set seconds = [(deadline - now_ts) | round(0,'ceil') | int, 2800000] | min %}"
        "{{ seconds ~ '|' ~ event.day ~ '|' ~ event.time ~ '|' ~ event.end_time ~ '|' ~ event.title ~ '\\n' }}"
      "{% else %}{{ '-\\n' }}{% endif %}"
    "{% endfor %}"
    "{% for group in [ns.today, ns.tomorrow] %}"
      "{% set tomorrow_group = loop.last %}"
      "{% set ordered = (group | sort(attribute='start') | sort(attribute='rank'))[:3] %}"
      "{{ ordered | length ~ '\\n' }}"
      "{% for row in ordered %}"
        "{% set time = '00:00' if tomorrow_group and row.rank and row.start < midnight else row.time %}"
        "{{ time ~ '|' ~ row.title ~ '\\n' }}"
      "{% endfor %}"
    "{% endfor %}";

class PageHaAgenda {
 public:
  explicit PageHaAgenda(PageArenaAllocator& allocator) : allocator_(allocator) {}
  PageHaAgenda(const PageHaAgenda&) = delete;
  PageHaAgenda& operator=(const PageHaAgenda&) = delete;
  ~PageHaAgenda() { clear(); }
  uint32_t revision() const { return revision_; }

  // A visible card shares an entry with any other view of the same calendar.
  const AgendaSnapshot* view(std::string_view entity, bool request, bool& loading) {
    loading = false;
    if (!family_calendar::valid_calendar_entity(entity) || !ha_api_state_connected()) return nullptr;
    auto* entry = find(entity);
    if (request && !entry) entry = acquire(entity);
    if (!entry) return nullptr;
    if (request) {
      entry->used = ++use_;
      if (entry->due && !entry->queued) {
        entry->queued = true;
        rescan_ = true;
      }
    }
    loading = !entry->valid && (entry->queued || entry == pending_);
    if (!entry->valid) return nullptr;
    entry->data.sampled_ms = esphome::millis();
    return &entry->data;
  }

  void clear() {
    if (call_id_) cancel("agenda reset");
    while (count_) {
      auto* entry = entries_[--count_];
      entry->~Entry();
      allocator_.release(entry, sizeof(Entry));
    }
    allocation_failed_ = false;
    ++revision_;
  }

  void loop() {
    const auto generation = ha_read_coordinator().connection_generation();
    if (generation != generation_) {
      generation_ = generation;
      clear();
    }
    if (!count_ && !allocation_failed_) return;
    const uint32_t now = esphome::millis();
    if (!rescan_ && !reached(now, next_check_)) return;
    rescan_ = false;
    if (allocation_failed_ && reached(now, retry_at_)) {
      allocation_failed_ = false;
      ++revision_;  // Let visible cards request their entry again.
    }
    if (pending_ && now - started_ >= TIMEOUT_MS) {
      finish(*pending_, nullptr);
      cancel("agenda timeout");
    }
    // Sleep until the nearest deadline. A newly queued card or action
    // response wakes the loop immediately, including across tick rollover.
    uint32_t delay = allocation_failed_ ? retry_at_ - now : 900000;
    Entry* queued = nullptr;
    for (size_t i = 0; i < count_; ++i) {
      auto& entry = *entries_[i];
      if (entry.valid && reached(now, entry.expires)) {
        entry.valid = false;
        ++revision_;
      }
      if (entry.valid && entry.repaint_pending && reached(now, entry.repaint)) {
        schedule_repaint(entry, now);
        ++revision_;
      }
      if (&entry != pending_ && !entry.due && reached(now, entry.refresh)) {
        entry.due = true;
        ++revision_;
      }
      if (entry.valid) {
        delay = std::min(delay, entry.expires - now);
        if (entry.repaint_pending) delay = std::min(delay, entry.repaint - now);
      }
      if (&entry != pending_ && !entry.due) delay = std::min(delay, entry.refresh - now);
      if (entry.queued && !queued) queued = &entry;
    }
    if (pending_) delay = std::min(delay, started_ + TIMEOUT_MS - now);
    next_check_ = now + delay;
    if (!pending_ && queued && ha_api_state_connected()) {
      queued->queued = false;
      start(*queued);
    }
  }

 private:
  struct Entry {
    char entity[family_calendar::MAX_CALENDAR_ENTITY_BYTES + 1]{};
    AgendaSnapshot data;
    uint64_t used{0};
    uint32_t refresh{0}, expires{0}, repaint{0};
    bool due{false}, queued{false}, valid{false}, repaint_pending{false};
  };
  static bool reached(uint32_t now, uint32_t due) {
    return static_cast<int32_t>(now - due) >= 0;
  }
  Entry* find(std::string_view entity) {
    for (size_t i = 0; i < count_; ++i)
      if (entries_[i]->entity == entity) return entries_[i];
    return nullptr;
  }
  Entry* acquire(std::string_view entity) {
    Entry* entry = nullptr;
    if (count_ < entries_.size()) {
      if (allocation_failed_) return nullptr;
      auto* memory = allocator_.allocate(sizeof(Entry));
      if (!memory) {
        allocation_failed_ = rescan_ = true;
        retry_at_ = esphome::millis() + 60000;
        return nullptr;
      }
      entry = new (memory) Entry{};
      entries_[count_++] = entry;
    } else {
      // One extra slot allows a full page to replace a page with a request
      // still in flight. Never reuse the entry owned by that callback.
      for (auto* candidate : entries_)
        if (candidate != pending_ && (!entry || candidate->used < entry->used)) entry = candidate;
      if (!entry) return nullptr;
      *entry = {};
    }
    std::memcpy(entry->entity, entity.data(), entity.size());
    entry->due = true;
    return entry;
  }
  static void schedule_repaint(Entry& entry, uint32_t now) {
    const auto& data = entry.data;
    const auto current = agenda_next_minute(data.now, data.received_ms, now);
    const auto upcoming = agenda_next_minute(data.next, data.received_ms, now);
    const auto delay = !current || !upcoming ? current + upcoming : std::min(current, upcoming);
    entry.repaint_pending = entry.valid && delay != 0;
    entry.repaint = now + delay;
  }
  void finish(Entry& entry, const char* payload) {
    const auto length = payload ? strnlen(payload, AGENDA_MAX_PAYLOAD_BYTES + 1) : 0;
    entry.valid = length && agenda_parse({payload, length}, entry.data);
    const uint32_t now = esphome::millis();
    entry.data.received_ms = now;
    schedule_repaint(entry, now);
    entry.expires = now + (entry.valid ? entry.data.seconds_to_boundary * 1000 : 0);
    entry.refresh = now + (entry.valid ? std::min<uint32_t>(900000, entry.expires - now) : 60000);
    entry.due = false;
    rescan_ = true;
    ++revision_;
  }
  void cancel(const char* reason) {
    const auto id = call_id_;
    call_id_ = 0;
    pending_ = nullptr;
    ha_cancel_action_response_callback(id, reason);
  }
  void start(Entry& entry) {
    entry.due = false;
    // IDs share the allocator used by both forecast request paths.
    const auto id = next_ha_read_action_call_id();
    esphome::api::HomeassistantActionRequest req;
    if (!id || !ha_internal_heap_available("agenda request") ||
        !ha_action_begin(req, "calendar.get_events", false, 1, id)) {
      finish(entry, nullptr);
      return;
    }
    req.wants_response = true;
    ha_action_add_data(req, "entity_id", entry.entity);
    req.data_template.init(1);
    // The action defaults to now and includes events whose exclusive end is later.
    // Include the next 30 full local days for the Next card.
    ha_action_add_data_template(req, "end_date_time",
      "{{ (today_at() + timedelta(days=31)).isoformat() }}");
    ha_set_action_string(req.response_template, AGENDA_RESPONSE_TEMPLATE);
    if (!ha_register_action_response_callback(id, [this, id](const esphome::api::ActionResponse& response) {
          if (call_id_ != id || !pending_) return;
          auto* entry = pending_;
          pending_ = nullptr;
          call_id_ = 0;
          if (generation_ != ha_read_coordinator().connection_generation()) return;
          if (!response.is_success()) {
            finish(*entry, nullptr);
            return;
          }
          const auto json = response.get_json();
          finish(*entry, json["response"].as<const char*>());
        })) {
      finish(entry, nullptr);
      return;
    }
    call_id_ = id;
    pending_ = &entry;
    started_ = esphome::millis();
    rescan_ = true;
    if (!ha_action_send(req) && call_id_ == id) {
      finish(entry, nullptr);
      cancel("agenda send failed");
    }
  }
  static constexpr uint32_t TIMEOUT_MS = 15000;
  PageArenaAllocator& allocator_;
  std::array<Entry*, MAX_GRID_SLOTS + 1> entries_{};
  size_t count_{0};
  Entry* pending_{nullptr};
  uint64_t use_{0};
  uint32_t call_id_{0}, started_{0}, generation_{0}, revision_{0};
  uint32_t next_check_{0}, retry_at_{0};
  bool rescan_{false}, allocation_failed_{false};
};
}  // namespace espcontrol::pages
