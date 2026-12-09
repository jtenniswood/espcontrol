#pragma once

// Include after the Home Assistant action helpers.
#include <cstring>
#include <string>
#include <string_view>
#include <utility>

#include "flights_radar_data.h"

namespace espcontrol::pages {
// The existing catalogue action looks up the selected entity, and ESPHome's
// response template projects its flights on the Home Assistant side. The full
// attribute can exceed ESPHome's frame limit even for a small monitored area.
inline std::string flights_radar_response_template(std::string_view entity) {
  return "{%- set entity = '" + std::string(entity) + R"jinja(' -%}
{%- set matches = response.get('entities', []) | selectattr('entity_id', 'eq', entity) | list -%}
{%- set flights = state_attr(entity, 'flights') if matches and has_value(entity) else none -%}
{%- set latitude = state_attr('zone.home', 'latitude') -%}
{%- set longitude = state_attr('zone.home', 'longitude') -%}
{%- if flights is not none and latitude is number and longitude is number -%}
  {%- set km_per_lon = 111.32 * cos(latitude * pi / 180) -%}
  {%- set ns = namespace(flights=[]) -%}
  {%- for f in flights | selectattr('latitude', 'number') | selectattr('longitude', 'number') -%}
    {%- set east = (((f.longitude - longitude + 180) % 360) - 180) * km_per_lon -%}
    {%- set north = (f.latitude - latitude) * 110.57 -%}
    {%- set ns.flights = ns.flights + [(east * east + north * north, east, north, f)] -%}
  {%- endfor -%}
  {%- set rotorcraft = ['EC20','EC25','EC30','EC35','EC45','EC55','EC75','AS32','AS50','AS55','AS65','A109','A119','A139','A169','B06','B105','B407','B412','B429','R22','R44','R66','S76','S92','H60','BK17','MD52','MD60','EH10','NH90','H160'] -%}
  {%- macro field(value, max_chars) -%}
    {{- (value or '') | string | replace('|', '') | replace(';', '') | truncate(max_chars, true, '', 0) -}}
  {%- endmacro -%}
  FR1
  {%- for _, east, north, f in (ns.flights | sort(attribute='0'))[:15] -%}
    {{- ';' ~ [
      field(f.get('callsign') or f.get('flight_number') or f.get('aircraft_registration') or f.get('id'), 12),
      east | round(2), north | round(2),
      f.get('heading') | int(0), f.get('ground_speed') | int(0), f.get('altitude') | int(0),
      field(f.get('airport_origin_city') or f.get('airport_origin_code_iata'), 32),
      field(f.get('airport_destination_city') or f.get('airport_destination_code_iata'), 32),
      f.get('vertical_speed') | int(0),
      'h' if (f.get('aircraft_code') or '') | upper in rotorcraft
        or ((f.get('aircraft_model') or '') | lower) is search('helicopter|copter|robinson|sikorsky|agusta') else ''
    ] | join('|') -}}
  {%- endfor -%}
{%- endif -%})jinja";
}

// Single outstanding ESPHome action. A cancelled request can complete
// synchronously, so revoke its id before contacting the transport.
class PageFlightsRadarRequests {
 public:
  using Receive = void (*)(void*, std::string_view);
  bool pending() const { return pending_ != 0; }
  void cancel() {
    if (const auto id = std::exchange(pending_, 0u))
      ha_cancel_action_response_callback(id, "flight lookup retired");
  }
  void start(std::string_view sensor, void* owner, Receive receive) {
    if (!ha_internal_heap_available("flight lookup", HA_ACTION_INTERNAL_FREE_MIN_BYTES,
                                    HA_ACTION_INTERNAL_LARGEST_MIN_BYTES))
      return;
    const std::string entity(sensor);
    const auto id = next_weather_forecast_call_id();
    if (!id) return;
    esphome::api::HomeassistantActionRequest request;
    if (!ha_action_begin(request, "espcontrol.search_entities", false, 3, id)) return;
    const auto response_template = flights_radar_response_template(entity);
    request.wants_response = true;
    request.response_template = decltype(request.response_template)(response_template);
    ha_action_add_data(request, "query", entity.c_str());
    ha_action_add_data(request, "include_hidden", "true");
    ha_action_add_data(request, "limit", "8");
    pending_ = id;
    if (!ha_register_action_response_callback(id,
            [this, id, owner, receive](const esphome::api::ActionResponse& response) {
              if (pending_ != id) return;
              pending_ = 0;
              if (!response.is_success()) return;
              const auto json = response.get_json();
              const auto* value = json["response"].as<const char*>();
              if (value) receive(owner, {value, strnlen(value, flights_radar::MAX_INPUT_LEN + 1)});
            })) {
      pending_ = 0;
      return;
    }
    if (!ha_action_send(request)) cancel();
  }

 private:
  uint32_t pending_{0};
};
}  // namespace espcontrol::pages
