#pragma once

// Include after the shared Home Assistant action helpers.
#include <algorithm>
#include <string>

#include "page_agenda.h"

namespace espcontrol::pages {
inline std::string agenda_response_template(const std::string& entity) {
  // Keep calendar descriptions, locations and long event lists on Home Assistant.
  return "{% set items = response['" + entity + "']['events'] %}"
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
}

class PageHaAgenda {
 public:
  PageHaAgenda() = default;
  PageHaAgenda(const PageHaAgenda&) = delete;
  PageHaAgenda& operator=(const PageHaAgenda&) = delete;
  ~PageHaAgenda() { clear(); }
  uint32_t revision() const { return revision_; }

  // A visible card shares an entry with any other view of the same calendar.
  const AgendaSnapshot* view(std::string_view entity, bool request, bool& loading) {
    loading = false;
    if (!agenda_entity_valid(entity) || !ha_api_state_connected()) return nullptr;
    auto* entry = find(entity);
    if (request && !entry) {
      for (auto& candidate : entries_) {
        if (&candidate == pending_) continue;
        if (!entry || candidate.entity.empty() || candidate.used < entry->used) entry = &candidate;
        if (candidate.entity.empty()) break;
      }
      if (!entry) return nullptr;
      *entry = {};
      entry->entity = entity;
      entry->due = true;
    }
    if (!entry) return nullptr;
    if (request) {
      entry->used = ++use_;
      if (entry->due) entry->queued = true;
    }
    loading = !entry->valid && (entry->queued || entry == pending_);
    if (!entry->valid) return nullptr;
    entry->data.sampled_ms = esphome::millis();
    return &entry->data;
  }

  void clear() {
    if (call_id_) cancel("agenda reset");
    for (auto& entry : entries_) entry = {};
    ++revision_;
  }

  void loop() {
    const auto generation = ha_read_coordinator().connection_generation();
    if (generation != generation_) {
      generation_ = generation;
      clear();
    }
    const uint32_t now = esphome::millis();
    if (pending_ && now - started_ >= 15000) {
      finish(*pending_, nullptr);
      cancel("agenda timeout");
    }
    for (auto& entry : entries_) {
      if (entry.entity.empty()) continue;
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
    }
    if (pending_ || !ha_api_state_connected()) return;
    for (auto& entry : entries_) {
      if (entry.queued) {
        entry.queued = false;
        start(entry);
        return;
      }
    }
  }

 private:
  struct Entry {
    std::string entity;
    AgendaSnapshot data;
    uint64_t used{0};
    uint32_t refresh{0}, expires{0}, repaint{0};
    bool due{false}, queued{false}, valid{false}, repaint_pending{false};
  };
  static bool reached(uint32_t now, uint32_t due) {
    return static_cast<int32_t>(now - due) >= 0;
  }
  Entry* find(std::string_view entity) {
    for (auto& entry : entries_) if (entry.entity == entity) return &entry;
    return nullptr;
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
    if (!ha_internal_heap_available("agenda request") ||
        !ha_action_begin(req, "calendar.get_events", false, 1, id)) {
      finish(entry, nullptr);
      return;
    }
    req.wants_response = true;
    ha_action_add_entity(req, entry.entity);
    req.data_template.init(1);
    // The action defaults to now and includes events whose exclusive end is later.
    // Include the next 30 full local days for the Next card.
    ha_action_add_data_template(req, "end_date_time",
      "{{ (today_at() + timedelta(days=31)).isoformat() }}");
    const std::string response_template = agenda_response_template(entry.entity);
    req.response_template = decltype(req.response_template)(response_template);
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
    if (!ha_action_send(req) && call_id_ == id) {
      finish(entry, nullptr);
      cancel("agenda send failed");
    }
  }
  std::array<Entry, MAX_GRID_SLOTS + 1> entries_{};
  Entry* pending_{nullptr};
  uint64_t use_{0};
  uint32_t call_id_{0}, started_{0}, generation_{0}, revision_{0};
};
}  // namespace espcontrol::pages
