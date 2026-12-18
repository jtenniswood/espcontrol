#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include "esphome/core/string_ref.h"

namespace espcontrol::ha {
using StateCallback = std::function<void(esphome::StringRef)>;
uint32_t subscribe_owned(const std::string &entity, const std::string &attribute,
                         StateCallback callback);
void unsubscribe_owned(uint32_t token);
size_t upstream_subscription_count();

// A single transient read avoids changing the subscription list or reconnecting HA.
bool read_state_once(void *owner, std::string entity, std::string attribute, StateCallback callback);
void cancel_state_read(void *owner);
void deliver_state_read(const void *connection, esphome::StringRef entity,
                        esphome::StringRef attribute, esphome::StringRef state);
void set_subscription_maintenance(void (*maintenance)());
// Coalesced current-value refresh, paced by main-loop maintenance.
void request_state_refresh();
void maintain_subscriptions();
}  // namespace espcontrol::ha
