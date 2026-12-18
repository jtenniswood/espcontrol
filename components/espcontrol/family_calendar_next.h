#pragma once

#include <cstdio>
#include <string>

#include "family_calendar_cache.h"

namespace espcontrol::family_calendar {

constexpr size_t MAX_NEXT_RESPONSE_BYTES = 900;
constexpr int64_t NO_NEXT_TIME = INT64_MAX;

struct NextWindow {
  LocalDay today, tomorrow;
  int64_t now;
};

inline NextWindow next_window(Date date, int64_t now) {
  const auto today = local_day(date);
  return {today, {{date.day + 1}, {today.instants.end, local_midnight({date.day + 2})}}, now};
}

struct NextEvent {
  Event event;
  char title[MAX_TITLE_BYTES + 1]{};
  bool found{false};

  // The owner resets all previews when the local date changes. Within
  // the same day only a timed event can stop qualifying.
  bool expired(int64_t now) const { return found && !event.all_day && event.interval.start < now; }
};

inline int64_t next_time(const Event &event, const NextWindow &window) {
  if (event.all_day) {
    if (event.occurs_on(window.today)) return window.today.instants.start;
    return event.occurs_on(window.tomorrow) ? window.tomorrow.instants.start : NO_NEXT_TIME;
  }
  return event.interval.start >= window.now && event.interval.start < window.tomorrow.instants.end
      ? event.interval.start : NO_NEXT_TIME;
}

inline bool next_result(std::string_view payload, const NextWindow &window, NextEvent &out) {
  if (payload.size() < 6 || payload.size() > MAX_NEXT_RESPONSE_BYTES || payload.substr(0, 5) != "FCN1\n" ||
      payload.back() != '.') return false;
  payload.remove_prefix(5);
  payload.remove_suffix(1);
  if (payload.empty()) {
    out = {};
    return true;
  }
  if (payload.back() != '\n') return false;
  payload.remove_suffix(1);
  if (payload.find('\n') != payload.npos) return false;
  const auto start = payload.find('|');
  const auto end = start == payload.npos ? payload.npos : payload.find('|', start + 1);
  Event event;
  if (end == payload.npos || !parse_event_interval(payload.substr(0, start), payload.substr(start + 1, end - start - 1), event))
    return false;
  out = {};
  if (next_time(event, window) == NO_NEXT_TIME) return true;
  out.event = event;
  out.found = true;
  pages::copy_display_text(out.title, sizeof(out.title), payload.substr(end + 1));
  return true;
}

template<typename Snapshot>
bool next_from_cache(const typename EventRangeCache<Snapshot>::Bank &bank, const NextWindow &window,
                     uint8_t sources, int64_t oldest_allowed, NextEvent &out, int64_t &oldest) {
  const auto first = bank.window.slice_for(window.today.date);
  const auto last = bank.window.slice_for(window.tomorrow.date);
  if (!sources || sources > MAX_SOURCES || first == MAX_SLICES || last == MAX_SLICES) return false;
  oldest = window.now;
  for (const uint8_t slice : {first, last}) {
    for (uint8_t source = 0; source < sources; ++source) {
      const auto &coverage = bank.coverage[slice][source];
      if (!coverage.seen || coverage.partial || coverage.failed || coverage.updated <= oldest_allowed) return false;
      oldest = std::min(oldest, coverage.updated);
    }
  }
  out = {};
  int64_t earliest = NO_NEXT_TIME;
  for (size_t index = 0; index < bank.events.count(); ++index) {
    const auto &event = bank.events.event(index);
    const bool today = (event.slices & (1u << first)) && event.occurs_on(window.today);
    const bool tomorrow = (event.slices & (1u << last)) && event.occurs_on(window.tomorrow);
    if (!today && !tomorrow) continue;
    const auto time = next_time(event, window);
    if (time >= earliest) continue;
    earliest = time;
    out.event = event;
    out.found = true;
    pages::copy_display_text(out.title, sizeof(out.title), bank.events.title(event));
  }
  return true;
}

// Only the selected event crosses the Native API. Current all-day entries
// still qualify, while a timed entry stops qualifying after its start.
inline constexpr char NEXT_EVENT_TEMPLATE[] = R"jinja(
{%- if response is not mapping or response | count != source_count -%}
{{- 'FCN0' -}}
{%- else -%}
{%- set next = namespace(event=none, when=none) -%}
{%- for source in response.values() -%}
  {%- for event in source.events | default([]) -%}
    {%- set start = event.start | string -%}
    {%- set end = event.end | string -%}
    {%- if start | length == 10 and end | length == 10 -%}
      {%- set candidate = today_start if start <= today and today < end else
          tomorrow_start if start <= tomorrow and tomorrow < end else none -%}
    {%- else -%}
      {%- set instant = as_timestamp(start, none) -%}
      {%- set candidate = instant | int if instant is not none and instant | int >= now and instant | int < end_of_range else none -%}
    {%- endif -%}
    {%- if candidate is not none and (next.when is none or candidate < next.when) -%}
      {%- set next.when = candidate -%}
      {%- set next.event = event -%}
    {%- endif -%}
  {%- endfor -%}
{%- endfor -%}
{%- if next.event is none -%}
{{- 'FCN1\n.' -}}
{%- else -%}
{%- set title = (next.event.summary | default('', true) | string)[:48]
    | replace('\r', ' ') | replace('\n', ' ') | replace('\x00', '') -%}
{{- 'FCN1\n' ~ next.event.start ~ '|' ~ next.event.end ~ '|' ~ title ~ '\n.' -}}
{%- endif -%}
{%- endif -%}
)jinja";

inline std::string next_event_template(const NextWindow &window, uint8_t sources) {
  const auto first = civil_fields(window.today.date);
  const auto second = civil_fields(window.tomorrow.date);
  char params[278];
  std::snprintf(params, sizeof(params),
      "{%% set today='%04d-%02d-%02d' %%}{%% set tomorrow='%04d-%02d-%02d' %%}"
      "{%% set now=%lld %%}{%% set today_start=%lld %%}{%% set tomorrow_start=%lld %%}{%% set end_of_range=%lld %%}"
      "{%% set source_count=%u %%}",
      first.year, first.month, first.day, second.year, second.month, second.day, static_cast<long long>(window.now),
      static_cast<long long>(window.today.instants.start), static_cast<long long>(window.tomorrow.instants.start),
      static_cast<long long>(window.tomorrow.instants.end), static_cast<unsigned>(sources));
  std::string projection(params);
  projection += NEXT_EVENT_TEMPLATE;
  return projection;
}

}  // namespace espcontrol::family_calendar
