#pragma once

// Include after the Home Assistant action helpers.
#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "flights_radar_data.h"
#include "page_entity_state_runtime.h"
#include "page_store.h"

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

class PageFlightsRadarRequests {
 public:
  explicit PageFlightsRadarRequests(PageEntityStateRuntime& graph) : graph_(graph) {}
  ~PageFlightsRadarRequests() { retire(); }

  void activate(const PageStore& store) {
    retire();
    for (PageId page = 0; page < store.page_count(); ++page) {
      for (CardId id : store.page(page)->runtime_cards()) {
        const auto& card = *store.card(id);
        if (store.field(card, CardField::TYPE) != "flights" ||
            cfg_option_value(std::string(store.field(card, CardField::OPTIONS)), "area") != "radar_view")
          continue;
        const auto entity = store.field(card, CardField::ENTITY);
        if (!valid_sensor(entity) ||
            std::any_of(sources_.begin(), sources_.end(), [&](const Source& source) { return source.entity == entity; }))
          continue;
        sources_.push_back({entity, {store.generation(), id}, esphome::millis()});
      }
    }
  }

  void retire() {
    cancel();
    std::vector<Source>().swap(sources_);
    next_ = 0;
  }

  void loop() {
    if (sources_.empty()) return;
    const uint32_t now = esphome::millis();
    const auto connection = ha_read_coordinator().connection_generation();
    if (connection_ != connection) {
      cancel();
      connection_ = connection;
      for (auto& source : sources_) source.due = now;
    }
    if (!ha_api_state_connected()) return;
    if (pending_) {
      if (now - started_ < 10000) return;
      cancel();
    }
    if (now - last_scan_ < 1000) return;
    last_scan_ = now;
    for (size_t i = 0; i < sources_.size(); ++i) {
      const auto index = next_;
      next_ = (next_ + 1) % sources_.size();
      auto& source = sources_[index];
      if (static_cast<int32_t>(now - source.due) < 0) continue;
      const auto data = graph_.read_attribute(source.card, source.entity, "radar");
      // Preserve the original subscribed template sensor when it provides data.
      if (data.status == PageEntityStatus::AVAILABLE && data.value != "None" &&
          data.value != "unknown" && data.value != "unavailable" && !is_projection(data.value)) {
        source.due = now + 30000;
        continue;
      }
      source.due = now + 30000;
      start(index, now);
      return;
    }
  }

 private:
  struct Source {
    std::string_view entity;
    ConfigurationHandle card;
    uint32_t due;
  };
  static bool valid_sensor(std::string_view entity) {
    constexpr std::string_view prefix = "sensor.";
    return entity.size() > prefix.size() && entity.size() <= 128 && entity.substr(0, prefix.size()) == prefix &&
           std::all_of(entity.begin() + prefix.size(), entity.end(), [](char c) {
             return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
           });
  }
  static bool is_projection(std::string_view value) {
    return value == "FR1" || value.substr(0, 4) == "FR1;";
  }
  void cancel() {
    if (const auto id = std::exchange(pending_, 0u))
      ha_cancel_action_response_callback(id, "flight lookup retired");
  }
  void start(size_t index, uint32_t now) {
    if (!ha_internal_heap_available("flight lookup", HA_ACTION_INTERNAL_FREE_MIN_BYTES,
                                    HA_ACTION_INTERNAL_LARGEST_MIN_BYTES))
      return;
    const std::string entity(sources_[index].entity);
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
    started_ = now;
    if (!ha_register_action_response_callback(id,
            [this, id, index](const esphome::api::ActionResponse& response) { complete(id, index, response); })) {
      pending_ = 0;
      return;
    }
    if (!ha_action_send(request)) cancel();
  }
  void complete(uint32_t id, size_t index, const esphome::api::ActionResponse& response) {
    if (pending_ != id) return;
    pending_ = 0;
    if (!response.is_success() || connection_ != ha_read_coordinator().connection_generation()) return;
    const auto json = response.get_json();
    const auto* value = json["response"].as<const char*>();
    if (!value) return;
    std::string_view payload(value, strnlen(value, flights_radar::MAX_INPUT_LEN + 1));
    if (!is_projection(payload)) return;
    if (payload.size() > flights_radar::MAX_INPUT_LEN)
      payload = payload.substr(0, payload.rfind(';', flights_radar::MAX_INPUT_LEN));
    const auto& source = sources_[index];
    graph_.publish_attribute(source.card, source.entity, "radar", payload);
  }

  PageEntityStateRuntime& graph_;
  std::vector<Source> sources_;
  size_t next_{0};
  uint32_t connection_{0}, pending_{0}, started_{0}, last_scan_{0};
};
}  // namespace espcontrol::pages
