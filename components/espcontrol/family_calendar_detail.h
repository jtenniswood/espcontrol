#pragma once

#include <cstdio>
#include <string>

#include "family_calendar_events.h"

namespace espcontrol::family_calendar {

constexpr size_t MAX_LOCATION_BYTES = 96;
constexpr size_t MAX_NOTES_BYTES = 192;
constexpr size_t MAX_DETAIL_RESPONSE_BYTES = 3000;
constexpr size_t MAX_DETAIL_CANDIDATES = 8;

struct EventPreview {
  char location[MAX_LOCATION_BYTES + 1]{};
  char notes[MAX_NOTES_BYTES + 1]{};
};

// The template parameters are date strings or seconds built from the selected
// interval. No event title, notes, or other provider text is part of the template.
inline constexpr char EVENT_PREVIEW_TEMPLATE[] = R"jinja(
{%- set sources = response.values() | list -%}
{%- if sources | count != 1 or sources[0].events is not defined -%}
FCD0
{%- else -%}
{%- set result = namespace(rows='', count=0, full=false) -%}
{%- for event in sources[0].events if not result.full and
    ((event.start|string == first and event.end|string == last) if all_day else
    ((event.start|string|length > 10) and (event.end|string|length > 10) and
    (as_timestamp(event.start, none)|int == first) and (as_timestamp(event.end, none)|int == last))) -%}
  {%- set title = (event.summary | default('', true) | string)[:96]
      | replace('\r', ' ') | replace('\n', ' ') | replace('\x00', '') -%}
  {%- set location = (event.location | default('', true) | string)[:48]
      | replace('\r', ' ') | replace('\n', ' ') | replace('\x00', '') -%}
  {%- set notes = (event.description | default('', true) | string | striptags)[:96]
      | replace('\r', ' ') | replace('\n', ' ') | replace('\x00', '') -%}
  {%- set candidate = result.rows ~ title ~ '\n' ~ location ~ '\n' ~ notes ~ '\n' -%}
  {%- if result.count >= 8 or (candidate | to_json(ensure_ascii=true) | length) > 2900 -%}
    {%- set result.full = true -%}
  {%- else -%}
    {%- set result.rows = candidate -%}
    {%- set result.count = result.count + 1 -%}
  {%- endif -%}
{%- endfor -%}
{{- 'FCD0' if result.full else 'FCD1\n' ~ result.rows ~ '.' -}}
{%- endif -%}
)jinja";

inline std::string event_preview_template(const Event &event) {
  char parameters[152];
  if (event.all_day) {
    const auto start = civil_fields({static_cast<int32_t>(event.interval.start)});
    const auto end = civil_fields({static_cast<int32_t>(event.interval.end)});
    std::snprintf(parameters, sizeof(parameters),
        "{%% set all_day=true %%}{%% set first='%04d-%02d-%02d' %%}{%% set last='%04d-%02d-%02d' %%}",
        start.year, start.month, start.day, end.year, end.month, end.day);
  } else {
    std::snprintf(parameters, sizeof(parameters), "{%% set all_day=false %%}{%% set first=%lld %%}{%% set last=%lld %%}",
                  static_cast<long long>(event.interval.start), static_cast<long long>(event.interval.end));
  }
  std::string projection(parameters);
  projection += EVENT_PREVIEW_TEMPLATE;
  return projection;
}

inline bool decode_event_preview(std::string_view payload, std::string_view title, EventPreview &preview) {
  preview = {};
  if (payload.size() < 6 || payload.size() > MAX_DETAIL_RESPONSE_BYTES ||
      payload.substr(0, 5) != "FCD1\n" || payload.back() != '.') return false;
  payload.remove_prefix(5);
  payload.remove_suffix(1);

  EventPreview match;
  bool found = false;
  for (size_t row = 0; !payload.empty(); ++row) {
    if (row >= MAX_DETAIL_CANDIDATES) return false;
    std::string_view fields[3];
    for (auto &field : fields) {
      const auto end = payload.find('\n');
      if (end == payload.npos) return false;
      field = payload.substr(0, end);
      payload.remove_prefix(end + 1);
    }
    char label[MAX_TITLE_BYTES + 1];
    pages::copy_display_text(label, sizeof(label), fields[0]);
    if (title != label) continue;
    if (found) return false;
    pages::copy_display_text(match.location, sizeof(match.location), fields[1]);
    pages::copy_display_text(match.notes, sizeof(match.notes), fields[2]);
    found = true;
  }
  if (found) preview = match;
  return found;
}

}  // namespace espcontrol::family_calendar
