#pragma once

// Include after the shared Home Assistant action helpers.
#include <algorithm>
#include <string>

#include "page_agenda.h"

namespace espcontrol::pages {
inline std::string agenda_response_template(const std::string& entity) {
  // Keep calendar descriptions, locations and long event lists on Home Assistant.
  return "{% set items = response['" + entity + "']['events'] %}"
    "{% set ns = namespace(rows=[]) %}"
    "{% set now_ts = as_timestamp(now()) %}"
    "{% set midnight = as_timestamp(today_at() + timedelta(days=1)) %}"
    "{% for event in items %}"
      "{% set all_day = event.start | length == 10 %}"
      "{% set start = as_datetime(event.start, none) %}"
      "{% set end = as_datetime(event.end, none) %}"
      "{% if start is not none and end is not none %}"
        "{% set start = start.replace(tzinfo=now().tzinfo) if start.tzinfo is none else start %}"
        "{% set end = end.replace(tzinfo=now().tzinfo) if end.tzinfo is none else end %}"
        "{% if as_timestamp(start) < midnight and as_timestamp(end) > now_ts %}"
          "{% set ns.rows = ns.rows + [{'rank': 0 if all_day else 1, "
            "'start': as_timestamp(start), 'time': 'A' if all_day else as_local(start).strftime('%H:%M'), "
            "'title': (event.summary or '')[:96] | replace('\\n', ' ') | replace('\\r', ' ') }] %}"
        "{% endif %}"
      "{% endif %}"
    "{% endfor %}"
    "{% set ordered = ns.rows | sort(attribute='start') | sort(attribute='rank') %}"
    "{{ 'AG1\\n' ~ ((midnight - now_ts) | int) ~ '\\n' ~ ([ordered | length - 3, 0] | max) ~ '\\n' }}"
    "{% for row in ordered[:3] %}{{ row.time ~ '|' ~ row.title ~ '\\n' }}{% endfor %}";
}

class PageHaAgenda {
 public:
  PageHaAgenda() = default;
  PageHaAgenda(const PageHaAgenda&) = delete;
  PageHaAgenda& operator=(const PageHaAgenda&) = delete;
  ~PageHaAgenda() { clear(); }
  uint32_t revision() const { return revision_; }

  // Only visible, Large cards request entries. Five fit in a 20-slot grid.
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
    return entry->valid ? &entry->data : nullptr;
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
    uint32_t refresh{0}, expires{0};
    bool due{false}, queued{false}, valid{false};
  };
  static bool reached(uint32_t now, uint32_t due) {
    return static_cast<int32_t>(now - due) >= 0;
  }
  Entry* find(std::string_view entity) {
    for (auto& entry : entries_) if (entry.entity == entity) return &entry;
    return nullptr;
  }
  void finish(Entry& entry, const char* payload) {
    const auto length = payload ? strnlen(payload, 1401) : 0;
    entry.valid = length && agenda_parse({payload, length}, entry.data);
    const uint32_t now = esphome::millis();
    entry.expires = now + (entry.valid ? entry.data.seconds_to_midnight * 1000 : 0);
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
    ha_action_add_data_template(req, "end_date_time",
      "{{ (today_at() + timedelta(days=1)).isoformat() }}");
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
  std::array<Entry, 6> entries_{};
  Entry* pending_{nullptr};
  uint64_t use_{0};
  uint32_t call_id_{0}, started_{0}, generation_{0}, revision_{0};
};
}  // namespace espcontrol::pages
