#include <cassert>
#include <cstdlib>
#include <functional>
#include <string>
#include <utility>

#include "page_counted_arena.h"
#include "button_grid_limits.h"

using namespace espcontrol::pages;
static uint32_t tick = UINT32_MAX - 500;
namespace esphome {
uint32_t millis() { return tick; }
namespace api {
struct ActionResponse {
  const char* payload;
  bool is_success() const { return payload != nullptr; }
  ActionResponse get_json() const { return *this; }
  ActionResponse operator[](const char*) const { return *this; }
  template<class T> T as() const { return payload; }
};
struct HomeassistantActionRequest {
  struct { void init(size_t count) { assert(count == 1); } } data_template;
  bool wants_response = false;
  std::string_view response_template, entity;
};
}  // namespace api
}  // namespace esphome

using Request = esphome::api::HomeassistantActionRequest;
using Reply = std::function<void(const esphome::api::ActionResponse&)>;
static Reply reply;
static uint32_t sent = 0, cancelled = 0;
static std::string entity_sent;
struct Coordinator {
  uint32_t generation = 1;
  uint32_t connection_generation() const { return generation; }
} coordinator;
auto& ha_read_coordinator() { return coordinator; }
bool ha_api_state_connected() { return true; }
bool ha_internal_heap_available(const char*) { return true; }
uint32_t next_ha_read_action_call_id() { static uint32_t id = 0; return ++id; }
bool ha_action_begin(Request&, std::string_view action, bool event, size_t count, uint32_t id) {
  assert(action == "calendar.get_events" && !event && count == 1 && id);
  return true;
}
void ha_action_add_data(Request& request, std::string_view key, const char* entity) {
  assert(key == "entity_id");
  request.entity = entity;
}
void ha_action_add_data_template(Request&, std::string_view key, std::string_view) {
  assert(key == "end_date_time");
}
void ha_set_action_string(std::string_view& field, const char* value) { field = value; }
bool ha_register_action_response_callback(uint32_t, Reply callback) {
  assert(!reply);
  reply = std::move(callback);
  return true;
}
void ha_cancel_action_response_callback(uint32_t, const char*) {
  ++cancelled;
  std::exchange(reply, {})({nullptr});
}
bool ha_action_send(Request& request) {
  assert(request.wants_response && !request.entity.empty());
  assert(request.response_template.find("AG7") != std::string_view::npos);
  assert(request.response_template.find(request.entity) == std::string_view::npos);
  ++sent;
  entity_sent = request.entity;
  return true;
}
#include "page_ha_agenda.h"

struct Arena : PageArenaAllocator {
  bool fail = false;
  void* allocate(size_t bytes) override { return fail ? nullptr : std::malloc(bytes); }
  void release(void* address, size_t) override { std::free(address); }
};

int main() {
  static_assert(sizeof(PageHaAgenda) < sizeof(AgendaSnapshot), "No inline event banks");
  Arena arena;
  PageCountedArena counted(arena);
  PageHaAgenda agenda(counted);
  constexpr auto home = "calendar.home";
  constexpr auto school = "calendar.school";
  constexpr auto payload = "AG7\n61\n61||09:00|10:00|Meeting\n-\n0\n0";
  bool loading = false;
  agenda.loop();
  assert(!agenda.view(home, false, loading) && !loading);
  assert(!agenda.view("sensor.invalid", true, loading) && !loading);
  assert(!counted.memory().allocation_calls);

  // Agenda, Now and Next all request the same calendar before the first reply.
  for (int n = 0; n < 3; ++n) assert(!agenda.view(home, true, loading) && loading);
  agenda.loop();
  assert(sent == 1 && entity_sent == home && counted.memory().live_allocations == 1);
  std::exchange(reply, {})({payload});
  agenda.loop();
  const auto* data = agenda.view(home, true, loading);
  assert(data && !loading && std::string_view(data->now.title) == "Meeting");
  const auto revision = agenda.revision();
  tick += 999;
  agenda.loop();
  assert(agenda.revision() == revision);
  ++tick;
  agenda.loop();
  assert(agenda.revision() != revision && sent == 1);  // Minute boundary across millis wrap.
  assert(!agenda.view(school, true, loading) && loading);
  agenda.loop();
  assert(sent == 2 && entity_sent == school && counted.memory().live_allocations == 2);
  const auto late = reply;
  tick += 15000;
  agenda.loop();
  assert(!reply && cancelled == 1 && !agenda.view(school, true, loading) && !loading);
  tick += 45000;
  agenda.loop();
  assert(!agenda.view(home, true, loading) && loading);  // Expired at the event boundary.
  agenda.loop();
  assert(sent == 3 && entity_sent == home);
  late({payload});
  assert(!agenda.view(home, false, loading) && loading);

  // Navigating through more calendars than slots cannot evict a pending request.
  for (int i = 0; i < MAX_GRID_SLOTS + 5; ++i)
    assert(!agenda.view("calendar.source_" + std::to_string(i), true, loading) && loading);
  assert(counted.memory().live_allocations == MAX_GRID_SLOTS + 1);
  std::exchange(reply, {})({payload});
  assert(agenda.view(home, false, loading));
  agenda.loop();
  assert(reply && sent == 4);
  const auto old = reply;
  ++coordinator.generation;
  agenda.loop();
  assert(!reply && cancelled == 2 && !counted.memory().reserved_bytes);
  old({payload});
  assert(!agenda.view(home, false, loading) && !loading);

  arena.fail = true;
  for (int i = 0; i < 10; ++i) assert(!agenda.view(home, true, loading) && !loading);
  assert(counted.memory().allocation_failures == 1);
  agenda.loop();
  arena.fail = false;
  tick += 60000;
  agenda.loop();
  assert(!agenda.view(home, true, loading) && loading);
  agenda.loop();
  assert(reply && sent == 5);
  agenda.clear();
  assert(!reply && !counted.memory().reserved_bytes && !counted.memory().accounting_errors);

  const std::string longest = "calendar." + std::string(118, 'x');
  assert(!agenda.view(longest + "x", true, loading) && !loading);
  assert(!agenda.view(longest, true, loading) && loading);
  agenda.loop();
  assert(sent == 6 && entity_sent == longest);
  espcontrol::family_calendar::CalendarSources modal;
  assert(modal.load(entity_sent) && modal.size() == 1 && modal[0] == longest);
  agenda.clear();
  assert(!reply && !counted.memory().reserved_bytes && !counted.memory().accounting_errors);
}
