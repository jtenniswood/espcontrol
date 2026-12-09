#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "page_access_state_runtime.h"
#include "page_alarm_ack_runtime.h"
#include "page_cover_toggle_runtime.h"
#include "page_fan_status_runtime.h"
#include "page_forecast_runtime.h"
#include "page_light_temperature_runtime.h"
#include "page_local_relay_runtime.h"
#include "page_local_sensor_runtime.h"
#include "page_media_state_runtime.h"
#include "page_number_slider_runtime.h"
#include "page_percent_slider_runtime.h"
#include "page_timer_runtime.h"
#include "panel_config_document.h"

static bool online = true, busy = false;
static uint32_t tick = 100, connection = 1;
namespace esphome {
uint32_t millis() { return tick; }
}  // namespace esphome
struct Coordinator {
  using State = std::string;
  struct Entry {
    std::string entity, attribute;
    std::function<void(State)> receive;
    void* owner;
    uint32_t scope;
  };
  std::vector<Entry> entries;
  bool subscribe(std::string entity, std::string attribute, std::function<void(State)> receive,
                 uint32_t scope, void* owner, bool replay, bool, bool) {
    assert(!replay && (scope == 1u << 4 || scope == 1));
    entries.push_back({std::move(entity), std::move(attribute), std::move(receive), owner, scope});
    return true;
  }
  void release_owner(void* owner) {
    entries.erase(
        std::remove_if(entries.begin(), entries.end(), [owner](const auto& e) { return e.owner == owner; }),
        entries.end());
  }
  bool dispatching() const { return busy; }
  uint32_t connection_generation() const { return connection; }
  void report(const std::string& entity, const std::string& attr, const std::string& value) {
    for (const auto& e : entries)
      if (e.entity == entity && e.attribute == attr) e.receive(value);
  }
} coordinator;
Coordinator& ha_read_coordinator() { return coordinator; }
bool ha_api_state_connected() { return online; }
bool ha_timing_fixture_active() { return false; }
static size_t subscription_announcements = 0;
static std::function<void()> subscription_announcement_reply;
void ha_reannounce_state_subscriptions() {
  if (!online) return;
  ++subscription_announcements;
  if (subscription_announcement_reply) subscription_announcement_reply();
}
#include "page_ha_media_transport.h"

// Native producer/forecast sources are doubled; the production state owner,
// graph, all semantic models and their actual event facades are compiled here.
namespace espcontrol::pages {
inline bool (*native_dispatch_safe)() = nullptr;
inline bool page_native_command_ready() { return !busy && (!native_dispatch_safe || native_dispatch_safe()); }
inline size_t native_forecast_start_calls = 0;
inline std::string_view native_forecast_payload;
class PageHaForecastRequests : public PageForecastRequests {
 public:
  bool connected() const override { return online; }
  uint32_t connection_generation() const override { return connection; }
  uint32_t now_ms() const override { return tick; }
  bool start(void* owner, PageForecastToken token, std::string_view, Receive receive) override {
    ++native_forecast_start_calls;
    if (native_forecast_payload.empty()) return false;
    receive(owner, token, native_forecast_payload, true);
    return true;
  }
  void cancel(void*, PageForecastToken) override {}
};
// Only the transport is doubled. Exercise real request scheduling, source
// admission, graph delivery and cancellation in the native scene tests.
class PageFlightsRadarRequests {
 public:
  using Receive = void (*)(void*, std::string_view);
  inline static std::vector<std::string> queries;
  inline static std::function<void(std::string_view)> reply;
  bool pending() const { return owner_ != nullptr; }
  void start(std::string_view entity, void* owner, Receive receive) {
    assert(!pending());
    queries.emplace_back(entity);
    owner_ = owner;
    reply = [this, owner, receive](std::string_view payload) {
      if (!pending()) return;
      owner_ = nullptr;
      receive(owner, payload);
    };
  }
  void cancel() {
    if (pending()) reply = {};
    owner_ = nullptr;
  }
 private:
  void* owner_{nullptr};
};
constexpr size_t LOCAL_NUMERIC_PRODUCERS = 1, LOCAL_TEXT_PRODUCERS = 0;
template <size_t, size_t>
class PageESPHomeLocalSensorProvider : public PageLocalSensorProvider {
 public:
  size_t capacity() const override { return 1; }
  uint32_t resolve(std::string_view key, bool text) const override {
    return !text && key == "local_value" ? 0 : NO_LOCAL_SENSOR;
  }
  bool watch(uint32_t source) override { return source == 0; }
  PageLocalSensorSample read(uint32_t) const override { return {1, 23.5f, {}}; }
};
class PageInternalRelayProvider : public PageLocalRelayProvider {
 public:
  PageLocalRelaySnapshot read(std::string_view) const override { return {false, "Relay"}; }
  bool can_control(std::string_view key, bool) const { return key == "relay_1"; }
};
}  // namespace espcontrol::pages
struct CalendarBase {
  bool date_valid;
  int day, month;
  bool time_valid;
  int hour, minute;
  bool use_12h;
} calendar_base{};
CalendarBase& calendar_date_state() { return calendar_base; }
size_t calendar_count = 0;
size_t calendar_card_count() { return calendar_count; }
struct TimezoneBase {
  bool valid;
  time_t epoch;
  std::string active_timezone;
  bool use_12h;
} timezone_base{};
TimezoneBase& timezone_card_state() { return timezone_base; }
size_t timezone_card_count() { return 0; }
std::string_view timezone_id_view(std::string_view option) { return option; }
const char* timezone_posix_view(std::string_view, time_t) { return "UTC0"; }
#include "page_native_scene_state.h"
using namespace espcontrol;
using namespace espcontrol::pages;
using namespace espcontrol::configuration;
