// Version-pinned SDK seam: authentication and decoding remain in the SDK.
// The generated dispatcher calls this nonvirtual handler across object files.
// Unprepared/nonmember connections retain the unchanged SDK method. The
// generated authentication/decoding gate and all native subscriptions stay intact.
#include "native_ha_state_dispatch.h"
#include "home_assistant_transport_runtime.h"
#include "interaction_trace.h"
#ifdef ESP_PLATFORM
#include "esphome/core/hal.h"
#endif
#ifdef USE_API_HOMEASSISTANT_STATES
#include "esphome/components/api/api_connection.h"
#include "esphome/core/version.h"
#include <type_traits>
using NativeConnection = esphome::api::APIConnection;
using NativeStateMessage = esphome::api::HomeAssistantStateResponse;
static_assert(ESPHOME_VERSION_CODE == VERSION_CODE(2026, 10, 1) ||
                  ESPHOME_VERSION_CODE == VERSION_CODE(2026, 10, 2) ||
                  ESPHOME_VERSION_CODE == VERSION_CODE(2026, 11, 1) ||
                  ESPHOME_VERSION_CODE == VERSION_CODE(2026, 11, 2) ||
                  ESPHOME_VERSION_CODE == VERSION_CODE(2026, 11, 3) ||
                  ESPHOME_VERSION_CODE == VERSION_CODE(2026, 12, 0) ||
                  ESPHOME_VERSION_CODE == VERSION_CODE(2026, 12, 1),
              "Audit native HA state dispatch for the new ESPHome version");
static_assert(std::is_same<decltype(&NativeConnection::on_home_assistant_state_response),
                          void (NativeConnection::*)(const NativeStateMessage &)>::value,
              "Native HA handler signature changed");
extern "C" void __real__ZN7esphome3api13APIConnection32on_home_assistant_state_responseERKNS0_26HomeAssistantStateResponseE(NativeConnection *, const NativeStateMessage &);
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 12, 0)
// APIConnection enumerates generated SDK subscriptions first, followed by
// EspControl's runtime subscriptions. The stock SDK owns and dispatches its
// own records. EspControl never has to mutate their private storage.
using NativeServer = esphome::api::APIServer;
using espcontrol::ha::native_lookup::Subscription;
extern "C" const Subscription *__real__ZNK7esphome3api9APIServer13get_state_subEj(const NativeServer *, size_t);

namespace espcontrol::ha::native_lookup {
RuntimeSubscriptions &runtime_subscriptions() {
  static RuntimeSubscriptions entries;
  return entries;
}

size_t stock_subscription_count(const NativeServer &server) {
  // ESPHome only appends subscriptions. Check the former end before
  // counting new entries to keep repeated enumeration constant-time.
  static const NativeServer *previous_server = nullptr;
  static size_t count = 0;
  if (previous_server != &server) {
    previous_server = &server;
    count = 0;
  }
  while (__real__ZNK7esphome3api9APIServer13get_state_subEj(&server, count) != nullptr)
    ++count;
  return count;
}
}  // namespace espcontrol::ha::native_lookup

extern "C" const Subscription *__wrap__ZNK7esphome3api9APIServer13get_state_subEj(const NativeServer *server, size_t index) {
  if (server != esphome::api::global_api_server)
    return __real__ZNK7esphome3api9APIServer13get_state_subEj(server, index);
  const size_t stock_count = espcontrol::ha::native_lookup::stock_subscription_count(*server);
  if (index < stock_count)
    return __real__ZNK7esphome3api9APIServer13get_state_subEj(server, index);
  const auto &runtime = espcontrol::ha::native_lookup::runtime_subscriptions();
  const size_t position = index - stock_count;
  return position < runtime.size() ? &runtime[position] : nullptr;
}
#endif

extern "C" void __wrap__ZN7esphome3api13APIConnection32on_home_assistant_state_responseERKNS0_26HomeAssistantStateResponseE(NativeConnection *self, const NativeStateMessage &message) {
#ifdef ESP_PLATFORM
  auto *api = esphome::api::global_api_server;
  if (message.attribute.empty() &&
      message.entity_id == espcontrol::InteractionTrace::SWITCH.data() &&
      api && espcontrol::ha::native_lookup::owns_connection(*api, self)) {
    espcontrol::interaction_trace().state(esphome::millis(), espcontrol::InteractionTrace::SWITCH,
                                         {message.state.c_str(), message.state.size()});
  }
#endif
  auto guard = espcontrol::ha::native_lookup::owner().delivery();
  espcontrol::ha::deliver_state_read(self, message.entity_id, message.attribute, message.state);
#if ESPHOME_VERSION_CODE < VERSION_CODE(2026, 12, 0)
  if (espcontrol::ha::native_lookup::dispatch(self, message)) return;
#endif
  ++espcontrol::ha::native_lookup::stock_frames;
  __real__ZN7esphome3api13APIConnection32on_home_assistant_state_responseERKNS0_26HomeAssistantStateResponseE(self, message);
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 12, 0)
  using namespace espcontrol::ha::native_lookup;
  auto *server = esphome::api::global_api_server;
  if (dispatch(self, message) || message.entity_id.empty() || !server || !owns_connection(*server, self)) return;
  for (const auto &entry : runtime_subscriptions()) {
    if (message.entity_id == entry.entity_id &&
        (entry.attribute ? message.attribute == entry.attribute : message.attribute.empty())) {
      entry.callback.call(message.state);
    }
  }
#endif
}
#endif
