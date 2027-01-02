// Version-pinned SDK seam: authentication and decoding remain in the SDK.
// The generated dispatcher calls this nonvirtual handler across object files.
// Unprepared/nonmember connections retain the unchanged SDK method. The
// generated authentication/decoding gate and all native subscriptions stay intact.
#include "native_ha_state_dispatch.h"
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
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2027, 1, 0)
using SubscriptionRecord = Subscription;
using SubscriptionServer = NativeServer;
using SubscriptionEnumerator = Subscription *(NativeServer::*)(size_t);
#define ESPCONTROL_STATE_SUB_SYMBOL _ZN7esphome3api9APIServer13get_state_subEj
#else
using SubscriptionRecord = const Subscription;
using SubscriptionServer = const NativeServer;
using SubscriptionEnumerator = const Subscription *(NativeServer::*)(size_t) const;
#define ESPCONTROL_STATE_SUB_SYMBOL _ZNK7esphome3api9APIServer13get_state_subEj
#endif
#define ESPCONTROL_LINKER_SYMBOL_(prefix, symbol) prefix##symbol
#define ESPCONTROL_LINKER_SYMBOL(prefix, symbol) ESPCONTROL_LINKER_SYMBOL_(prefix, symbol)
#define ESPCONTROL_REAL_STATE_SUB ESPCONTROL_LINKER_SYMBOL(__real_, ESPCONTROL_STATE_SUB_SYMBOL)
#define ESPCONTROL_WRAP_STATE_SUB ESPCONTROL_LINKER_SYMBOL(__wrap_, ESPCONTROL_STATE_SUB_SYMBOL)

static_assert(std::is_same_v<decltype(&NativeServer::get_state_sub), SubscriptionEnumerator>,
              "Native HA subscription enumerator signature changed");
extern "C" SubscriptionRecord *ESPCONTROL_REAL_STATE_SUB(SubscriptionServer *, size_t);

namespace espcontrol::ha::native_lookup {
RuntimeSubscriptions &runtime_subscriptions() {
  static RuntimeSubscriptions entries;
  return entries;
}

size_t stock_subscription_count(NativeServer &server) {
  // ESPHome only appends subscriptions. Check the former end before
  // counting new entries to keep repeated enumeration constant-time.
  static const NativeServer *previous_server = nullptr;
  static size_t count = 0;
  if (previous_server != &server) {
    previous_server = &server;
    count = 0;
  }
  while (ESPCONTROL_REAL_STATE_SUB(&server, count) != nullptr)
    ++count;
  return count;
}
}  // namespace espcontrol::ha::native_lookup

extern "C" SubscriptionRecord *ESPCONTROL_WRAP_STATE_SUB(SubscriptionServer *server, size_t index) {
  if (server != esphome::api::global_api_server)
    return ESPCONTROL_REAL_STATE_SUB(server, index);
  const size_t stock_count = espcontrol::ha::native_lookup::stock_subscription_count(*esphome::api::global_api_server);
  if (index < stock_count)
    return ESPCONTROL_REAL_STATE_SUB(server, index);
  auto &runtime = espcontrol::ha::native_lookup::runtime_subscriptions();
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
