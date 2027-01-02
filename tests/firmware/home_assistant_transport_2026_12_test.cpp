#include "home_assistant_transport_runtime.h"
#include "native_ha_state_dispatch.h"
#include "esphome/components/api/api_connection.h"

#include <cassert>

using esphome::StringRef;
using esphome::api::APIConnection;
using esphome::api::APIServer;
using esphome::api::HomeAssistantStateResponse;
using Subscription = APIServer::HomeAssistantStateSubscription;

#if ESPHOME_VERSION_CODE >= VERSION_CODE(2027, 1, 0)
extern "C" Subscription *__wrap__ZN7esphome3api9APIServer13get_state_subEj(APIServer *, size_t);

extern "C" Subscription *__real__ZN7esphome3api9APIServer13get_state_subEj(APIServer *server, size_t index) {
  return index < server->subscriptions.size() ? &server->subscriptions[index] : nullptr;
}

Subscription *APIServer::get_state_sub(size_t index) {
  return __wrap__ZN7esphome3api9APIServer13get_state_subEj(this, index);
}
#else
extern "C" const Subscription *__wrap__ZNK7esphome3api9APIServer13get_state_subEj(const APIServer *, size_t);

extern "C" const Subscription *__real__ZNK7esphome3api9APIServer13get_state_subEj(const APIServer *server, size_t index) {
  return index < server->subscriptions.size() ? &server->subscriptions[index] : nullptr;
}

const Subscription *APIServer::get_state_sub(size_t index) const {
  return __wrap__ZNK7esphome3api9APIServer13get_state_subEj(this, index);
}
#endif

extern "C" void __wrap__ZN7esphome3api13APIConnection32on_home_assistant_state_responseERKNS0_26HomeAssistantStateResponseE(
    APIConnection *, const HomeAssistantStateResponse &);

extern "C" void __real__ZN7esphome3api13APIConnection32on_home_assistant_state_responseERKNS0_26HomeAssistantStateResponseE(
    APIConnection *client, const HomeAssistantStateResponse &message) {
  if (message.entity_id.empty()) return;
  if (!message.state.empty()) const_cast<char *>(message.state.c_str())[message.state.size()] = '\0';
  for (const auto &entry : client->parent->subscriptions) {
    if (message.entity_id == entry.entity_id && message.attribute.empty())
      entry.callback.call(message.state);
  }
}

static APIConnection &add_client(APIServer &server) {
  auto &client = *server.clients.emplace_back(std::make_unique<APIConnection>());
  client.parent = &server;
  return client;
}

static void deliver(APIConnection &client, const char *entity) {
  char state[] = "on!";
  HomeAssistantStateResponse response{StringRef(entity), StringRef(""), StringRef(state, 2)};
  __wrap__ZN7esphome3api13APIConnection32on_home_assistant_state_responseERKNS0_26HomeAssistantStateResponseE(
      &client, response);
}

int main() {
  using namespace espcontrol::ha;
  APIServer server, other_server;
  esphome::api::global_api_server = &server;
  auto &client = add_client(server);
  auto &other_client = add_client(other_server);
  size_t stock = 0, other = 0, owned = 0;

  const auto stock_callback = esphome::Callback<void(StringRef)>::create([&](StringRef) { ++stock; });
  const auto other_callback = esphome::Callback<void(StringRef)>::create([&](StringRef) { ++other; });
  server.subscriptions.push_back({"sensor.shared", nullptr, stock_callback, false, 13});
  other_server.subscriptions.push_back({"sensor.shared", nullptr, other_callback, false, 13});
  const auto token = subscribe_owned("sensor.shared", "", [&](StringRef state) {
    assert(state == "on");
    assert(state.c_str()[state.size()] == '\0');
    assert(native_lookup::owner().delivering());
    ++owned;
  });
  const auto attribute = subscribe_owned("sensor.shared", "unit", [&](StringRef) { std::abort(); });

  maintain_subscriptions();
  assert(upstream_subscription_count() == 3);
  assert(client.removed && !other_client.removed);
  client.removed = false;
  assert(server.get_state_sub(0) == &server.subscriptions.front());
  assert(server.get_state_sub(1)->attribute == nullptr);
  assert(std::strcmp(server.get_state_sub(2)->attribute, "unit") == 0);
  assert(server.get_state_sub(3) == nullptr);
  assert(other_server.get_state_sub(1) == nullptr);

  deliver(client, "sensor.shared");
  deliver(other_client, "sensor.shared");
  assert(stock == 1 && other == 1 && owned == 1);

  request_state_refresh();
  for (int i = 0; i < 3; ++i) maintain_subscriptions();
  assert(client.requests.size() == 3);
  assert(client.requests.back().second == "unit");

  unsubscribe_owned(token);
  unsubscribe_owned(attribute);
  maintain_subscriptions();
  client.removed = false;
  deliver(client, "sensor.shared");
  assert(stock == 2 && owned == 1);
  assert(upstream_subscription_count() == 1 && server.get_state_sub(1) == nullptr);
  assert(EspControlExternalAllocatorStats::internal_bytes == 0);
  esphome::api::global_api_server = nullptr;
  maintain_subscriptions();
}
