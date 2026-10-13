#pragma once

#include <cstring>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "esphome/components/api/homeassistant_service.h"
#include "esphome/components/lvgl/lvgl_esphome.h"
#include "ha_read_coordinator.h"
#include "home_assistant_binding_service.h"
#include "external_memory_allocator.h"
#include "espcontrol_app_core.h"
#include "home_assistant_transport_runtime.h"
#include "interaction_trace.h"

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

// Internal implementation detail for button_grid.h. Include button_grid.h from device YAML.

// ── Home Assistant API boundary ──────────────────────────────────────

using HomeAssistantStateCallback = std::function<void(esphome::StringRef)>;
using HomeAssistantActionResponseCallback =
  std::function<void(const esphome::api::ActionResponse &)>;

#ifndef ESPCONTROL_HA_SUBSCRIPTION_SCOPE_CONSTANTS_DEFINED
constexpr uint32_t HA_SUBSCRIPTION_SCOPE_ALL = 0;
constexpr uint32_t HA_SUBSCRIPTION_SCOPE_DEFAULT = 1u << 0;
constexpr uint32_t HA_SUBSCRIPTION_SCOPE_COVER_ART = 1u << 1;
constexpr uint32_t HA_SUBSCRIPTION_SCOPE_PHASE3 = 1u << 2;
constexpr uint32_t HA_SUBSCRIPTION_SCOPE_COVER_ART_PROGRESS = 1u << 3;
#define ESPCONTROL_HA_SUBSCRIPTION_SCOPE_CONSTANTS_DEFINED 1
#endif

inline bool ha_api_available() {
  return esphome::api::global_api_server != nullptr;
}

inline bool ha_api_connected() {
  return ha_api_available() && esphome::api::global_api_server->is_connected();
}

inline bool ha_api_state_connected() {
  return ha_api_available() && esphome::api::global_api_server->is_connected_with_state_subscription();
}

constexpr size_t HA_READ_INTERNAL_FREE_MIN_BYTES = 8 * 1024;
constexpr size_t HA_READ_INTERNAL_LARGEST_MIN_BYTES = 4 * 1024;
constexpr size_t HA_ACTION_INTERNAL_FREE_MIN_BYTES = 8 * 1024;
constexpr size_t HA_ACTION_INTERNAL_LARGEST_MIN_BYTES = 4 * 1024;

inline bool ha_internal_heap_available(const char *stage,
                                       size_t min_free = HA_ACTION_INTERNAL_FREE_MIN_BYTES,
                                       size_t min_largest = HA_ACTION_INTERNAL_LARGEST_MIN_BYTES) {
#ifdef ESP_PLATFORM
  size_t internal_free = heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  size_t internal_largest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  if (internal_free < min_free || internal_largest < min_largest) {
    ESP_LOGW("ha", "Deferring %s: internal heap free=%u largest=%u",
             stage ? stage : "Home Assistant request",
             (unsigned) internal_free, (unsigned) internal_largest);
    return false;
  }
#else
  (void) stage;
  (void) min_free;
  (void) min_largest;
#endif
  return true;
}

struct EspHomeHaReadTransport {
  using State = esphome::StringRef;
  using Callback = HomeAssistantStateCallback;
  static constexpr bool RECLAIMABLE_SUBSCRIPTIONS = true;

  bool available() const { return ha_api_available(); }
  bool state_connected() const { return ha_api_state_connected(); }

  uint32_t subscribe(const std::string &entity_id,
                 const std::string &attribute,
                 Callback callback) {
    return espcontrol::ha::subscribe_owned(entity_id, attribute, std::move(callback));
  }
  void unsubscribe(uint32_t token) { espcontrol::ha::unsubscribe_owned(token); }

  bool request(std::string_view entity_id, std::string_view attribute) {
    if (!state_connected()) return false;
    // The coordinator already owns a persistent subscription for this pair.
    // Ask for its current value directly: get_home_assistant_state appends a
    // permanent callback and its const-char overload borrows these strings.
    // Appending also cannot wake an already-finished subscription handshake.
    esphome::api::SubscribeHomeAssistantStateResponse request;
    request.entity_id = esphome::StringRef(entity_id.data(), entity_id.size());
    request.attribute = esphome::StringRef(attribute.data(), attribute.size());
    request.once = true;
    bool sent = false;
    for (const auto &client : esphome::api::global_api_server->active_clients()) {
      if (!client || client->is_marked_for_removal() || !client->is_authenticated()) continue;
      const char *name = client->get_name();
      if (name == nullptr || std::string(name).find("Home Assistant") == std::string::npos) continue;
      sent = client->send_message(request) || sent;
    }
    return sent;
  }
};

struct EspHomeHaHeapProbe {
  bool available(const char *stage, size_t min_free, size_t min_largest) const {
    return ha_internal_heap_available(stage, min_free, min_largest);
  }
};

using EspHomeHaStorageAllocator = EspControlExternalAllocator<std::byte>;
using EspHomeHaReadCoordinator =
    HaReadCoordinator<EspHomeHaReadTransport, EspHomeHaHeapProbe,
                      EspHomeHaStorageAllocator>;
using EspHomeHaBindingService =
    HomeAssistantBindingService<EspHomeHaReadTransport, EspHomeHaHeapProbe,
                                EspHomeHaStorageAllocator>;

inline EspHomeHaBindingService &pre_core_ha_binding_service() {
  static EspHomeHaBindingService service;
  return service;
}

inline bool &pre_core_ha_binding_service_is_active() {
  static bool active = false;
  return active;
}

inline EspHomeHaBindingService &ha_binding_service() {
  if (auto *core = espcontrol::active_espcontrol_app_core(); core != nullptr &&
      !pre_core_ha_binding_service_is_active()) {
    return core->home_assistant_binding_service<EspHomeHaBindingService>();
  }
  // ESPHome can reset subscriptions before the application core starts. Once
  // that happens, preserve this service for the firmware lifetime so callback
  // ownership and deferred subscriptions never switch to a different object.
  pre_core_ha_binding_service_is_active() = true;
  return pre_core_ha_binding_service();
}

inline EspHomeHaReadCoordinator &ha_read_coordinator() {
  espcontrol::ha::set_subscription_maintenance([]() {
    ha_binding_service().read_coordinator().reclaim_unused_channels();
  });
  return ha_binding_service().read_coordinator();
}

inline void *&ha_callback_owner() {
  return ha_binding_service().callback_owner_ref();
}

class HaCallbackOwnerScope {
 public:
  explicit HaCallbackOwnerScope(void *owner)
      : scope_(ha_binding_service().callback_owner_scope(owner)) {}
 private:
  EspHomeHaBindingService::CallbackOwnerScope scope_;
};

inline void ha_release_callbacks_for_owner(void *owner) { ha_read_coordinator().release_owner(owner); }

inline uint32_t &ha_subscription_generation() {
  return ha_read_coordinator().generation_ref();
}

inline void ha_reset_subscription_callbacks(uint32_t scope = HA_SUBSCRIPTION_SCOPE_ALL) {
  ha_read_coordinator().reset_subscriptions(scope);
}
#define ESPCONTROL_HA_SUBSCRIPTION_HELPERS_DEFINED 1

inline void ha_log_subscription_diagnostics(const char *stage) {
  auto &coordinator = ha_read_coordinator();
  size_t upstream_subscriptions = 0;
  size_t internal_free = 0;
  size_t internal_largest = 0;
  size_t psram_free = 0;
#ifdef USE_API_HOMEASSISTANT_STATES
  if (ha_api_available()) {
    upstream_subscriptions = espcontrol::ha::upstream_subscription_count();
  }
#endif
#ifdef ESP_PLATFORM
  internal_free = heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  internal_largest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  psram_free = heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
#endif
  ESP_LOGD("ha", "Subscriptions %s: active=%u retained=%u channels=%u/%u pending=%u deferred=%u upstream=%u container_bytes=%u alloc_external_bytes=%u alloc_internal_bytes=%u fallback=%u failed=%u heap_internal=%u heap_largest=%u psram_free=%u",
           stage ? stage : "status",
           static_cast<unsigned>(coordinator.subscription_count()),
           static_cast<unsigned>(coordinator.retained_channel_count()),
           static_cast<unsigned>(coordinator.subscription_channel_count()),
           static_cast<unsigned>(coordinator.subscription_channel_capacity()),
           static_cast<unsigned>(coordinator.pending_read_count()),
           static_cast<unsigned>(coordinator.deferred_count()),
           static_cast<unsigned>(upstream_subscriptions),
           static_cast<unsigned>(coordinator.persistent_container_capacity_bytes()),
           static_cast<unsigned>(EspControlExternalAllocatorStats::external_bytes),
           static_cast<unsigned>(EspControlExternalAllocatorStats::internal_bytes),
           static_cast<unsigned>(EspControlExternalAllocatorStats::internal_fallbacks),
           static_cast<unsigned>(EspControlExternalAllocatorStats::failed_allocations),
           static_cast<unsigned>(internal_free),
           static_cast<unsigned>(internal_largest),
           static_cast<unsigned>(psram_free));
}

inline void ha_reset_deferred_state_requests() {
  ha_read_coordinator().reset_deferred();
}
#define ESPCONTROL_HA_DEFERRED_HELPERS_DEFINED 1

// A card family can clear its live snapshot with the same disconnect event;
// the HA coordinator continues to own replay and reconnect subscriptions.
inline void (*&ha_retained_state_invalidated_handler())() {
  static void (*handler)() = nullptr;
  return handler;
}

inline void ha_invalidate_retained_state() {
  ha_read_coordinator().invalidate_retained_state();
  if (auto handler = ha_retained_state_invalidated_handler()) handler();
  ha_log_subscription_diagnostics("client-disconnected");
}

inline void bump_ha_subscription_generation() {
  ha_read_coordinator().bump_generation(
      HA_SUBSCRIPTION_SCOPE_DEFAULT | HA_SUBSCRIPTION_SCOPE_COVER_ART_PROGRESS);
}
#define ESPCONTROL_HA_GENERATION_HELPERS_DEFINED 1

inline void ha_flush_deferred_state_requests(size_t max_requests = 8) {
  ha_read_coordinator().flush(
      max_requests, HA_READ_INTERNAL_FREE_MIN_BYTES, HA_READ_INTERNAL_LARGEST_MIN_BYTES);
}

// Refresh current values without adding another remote persistent listener.
// Native registration changes reconnect HA separately from loop maintenance.
inline void ha_reannounce_state_subscriptions() {
  espcontrol::ha::request_state_refresh();
  ha_log_subscription_diagnostics("grid-refresh-requested");
}

template<typename String>
inline void ha_set_action_string(String &field, std::string_view value) {
  field = String(value.data() != nullptr ? value.data() : "", value.size());
}

template<typename String>
inline void ha_set_action_string(String &field, const char *value) {
  ha_set_action_string(field, std::string_view(value != nullptr ? value : ""));
}

inline bool ha_action_begin(esphome::api::HomeassistantActionRequest &req,
                            const char *service,
                            bool is_event,
                            size_t data_count,
                            uint32_t call_id = 0) {
  if (!ha_api_available() || service == nullptr || service[0] == '\0') return false;
  ha_set_action_string(req.service, service);
  req.is_event = is_event;
  if (call_id != 0) req.call_id = call_id;
  req.data.init(data_count);
  return true;
}

// Request fields may borrow their bytes until ha_action_send() returns.
inline void ha_action_add_data(esphome::api::HomeassistantActionRequest &req,
                               const char *key,
                               std::string_view value) {
  auto &kv = req.data.emplace_back();
  ha_set_action_string(kv.key, key);
  ha_set_action_string(kv.value, value);
}

inline void ha_action_add_data(esphome::api::HomeassistantActionRequest &req,
                               const char *key,
                               const char *value) {
  ha_action_add_data(req, key, std::string_view(value != nullptr ? value : ""));
}

inline void ha_action_add_data_template(esphome::api::HomeassistantActionRequest &req,
                                        const char *key,
                                        const char *value) {
  auto &kv = req.data_template.emplace_back();
  ha_set_action_string(kv.key, key);
  ha_set_action_string(kv.value, value);
}

inline void ha_action_add_variable(esphome::api::HomeassistantActionRequest &req,
                                   const char *key,
                                   const char *value) {
  auto &kv = req.variables.emplace_back();
  ha_set_action_string(kv.key, key);
  ha_set_action_string(kv.value, value);
}

inline void ha_action_add_entity(esphome::api::HomeassistantActionRequest &req,
                                 const std::string &entity_id) {
  ha_action_add_data(req, "entity_id", entity_id.c_str());
}

// Leave background forecast reads queued while the touch fixture owns action dispatch.
inline bool ha_timing_fixture_active() {
#ifdef ESP_PLATFORM
  const auto &trace = espcontrol::interaction_trace();
  return trace.synthetic && trace.window_ms && trace.active(lv_tick_get());
#else
  return false;
#endif
}

inline bool ha_action_send(esphome::api::HomeassistantActionRequest &req) {
  if (!ha_api_state_connected()) return false;
  if (!ha_internal_heap_available("Home Assistant action",
                                  HA_ACTION_INTERNAL_FREE_MIN_BYTES,
                                  HA_ACTION_INTERNAL_LARGEST_MIN_BYTES)) return false;
#ifdef ESP_PLATFORM
  auto &trace = espcontrol::interaction_trace();
  if (trace.synthetic && trace.window_ms) {
    const auto now = lv_tick_get();
    if (trace.active(now)) {
      const auto view = [](const auto &field) {
        return std::string_view(field.progmem_ptr(), field.size());
      };
      const auto service = view(req.service);
      std::string_view entity;
      bool direct = !req.is_event && req.data_template.empty() && req.variables.empty();
      for (const auto &entry : req.data) {
        const auto key = view(entry.key);
        if (key == "entity_id" && entity.empty()) entity = view(entry.value);
        else if (key != "value" || service != "input_number.set_value") direct = false;
      }
      if (!trace.allow_action(now, service, entity, direct)) return false;
    }
  }
#endif
  esphome::api::global_api_server->send_homeassistant_action(req);
  return true;
}

#include "trigger_card_event.h"


inline bool ha_send_entity_action(const std::string &entity_id,
                                  const char *service) {
  if (entity_id.empty()) return false;
  esphome::api::HomeassistantActionRequest req;
  if (!ha_action_begin(req, service, false, 1)) return false;
  ha_action_add_entity(req, entity_id);
  return ha_action_send(req);
}

inline bool ha_send_entity_action(const std::string &entity_id,
                                  const char *service,
                                  const char *data_key,
                                  const char *data_value) {
  if (entity_id.empty()) return false;
  esphome::api::HomeassistantActionRequest req;
  if (!ha_action_begin(req, service, false, data_key && data_value ? 2 : 1)) return false;
  ha_action_add_entity(req, entity_id);
  if (data_key && data_value) ha_action_add_data(req, data_key, data_value);
  return ha_action_send(req);
}

#ifdef ESPCONTROL_SDK_HA_ACTION_IDS
inline uint32_t ha_next_sdk_action_response_call_id() {
  auto *server = esphome::api::global_api_server;
  return server ? server->next_action_response_call_id() : 0;
}
#endif

inline bool ha_register_action_response_callback(uint32_t call_id,
                                                 HomeAssistantActionResponseCallback callback) {
  if (!ha_api_available() || call_id == 0) return false;
#ifdef ESPCONTROL_SDK_HA_ACTION_IDS
  // EspControl registers before sending and handles send failure synchronously.
  esphome::api::global_api_server->register_action_response_callback(call_id, true, std::move(callback));
#else
  esphome::api::global_api_server->register_action_response_callback(call_id, std::move(callback));
#endif
  return true;
}

inline bool ha_cancel_action_response_callback(uint32_t call_id, const char *error_message = "cancelled") {
  if (!ha_api_available() || call_id == 0) return false;
  const esphome::StringRef message(error_message ? error_message : "cancelled");
#if defined(ESPCONTROL_SDK_HA_ACTION_IDS) && defined(USE_API_HOMEASSISTANT_ACTION_RESPONSES_JSON)
  esphome::api::global_api_server->handle_action_response(call_id, false, message, nullptr, 0);
#else
  esphome::api::global_api_server->handle_action_response(call_id, false, message);
#endif
  return true;
}

inline bool ha_subscribe_state(const std::string &entity_id,
                               HomeAssistantStateCallback callback,
                               uint32_t scope = HA_SUBSCRIPTION_SCOPE_DEFAULT,
                               bool retain_latest = false) {
  return ha_read_coordinator().subscribe(
      entity_id, std::string(), std::move(callback), scope, ha_callback_owner(), retain_latest);
}

inline bool ha_subscribe_attribute(const std::string &entity_id,
                                   const std::string &attribute,
                                   HomeAssistantStateCallback callback,
                                   uint32_t scope = HA_SUBSCRIPTION_SCOPE_DEFAULT,
                                   bool retain_latest = false) {
  return ha_read_coordinator().subscribe(
      entity_id, attribute, std::move(callback), scope, ha_callback_owner(), retain_latest);
}

inline bool ha_read_retained_attribute(const std::string &entity_id,
                                       const std::string &attribute,
                                       HomeAssistantStateCallback callback,
                                       void *request_owner = nullptr) {
  void *ambient_owner = ha_callback_owner();
  void *owner = request_owner != nullptr ? request_owner : ambient_owner;
  if (ambient_owner != nullptr && request_owner == nullptr) {
    callback = [owner, callback = std::move(callback)](esphome::StringRef state) {
      if (!lv_obj_is_valid(static_cast<lv_obj_t *>(owner))) return;
      if (callback) callback(state);
    };
  }
  return ha_read_coordinator().read_retained(
      entity_id, attribute, std::move(callback), true,
      HA_READ_INTERNAL_FREE_MIN_BYTES, HA_READ_INTERNAL_LARGEST_MIN_BYTES, owner);
}

inline bool ha_read_retained_state(const std::string &entity_id,
                                   HomeAssistantStateCallback callback,
                                   void *request_owner = nullptr) {
  void *ambient_owner = ha_callback_owner();
  void *owner = request_owner != nullptr ? request_owner : ambient_owner;
  if (ambient_owner != nullptr && request_owner == nullptr) {
    callback = [owner, callback = std::move(callback)](esphome::StringRef state) {
      if (!lv_obj_is_valid(static_cast<lv_obj_t *>(owner))) return;
      if (callback) callback(state);
    };
  }
  return ha_read_coordinator().read_retained(
      entity_id, std::string(), std::move(callback), false,
      HA_READ_INTERNAL_FREE_MIN_BYTES, HA_READ_INTERNAL_LARGEST_MIN_BYTES, owner);
}

// One timer pumps shared refresh work; it stores no consumer pointers.
inline void ha_schedule_metadata_refresh(const std::string &entity_id,
                                         std::initializer_list<const char *> attributes,
                                         uint32_t scope) {
  static lv_timer_t *timer = nullptr;
  if (!timer) {
    timer = lv_timer_create([](lv_timer_t *timer) {
      auto &coordinator = ha_read_coordinator();
      coordinator.flush_fresh(esphome::millis(), HA_READ_INTERNAL_FREE_MIN_BYTES,
                              HA_READ_INTERNAL_LARGEST_MIN_BYTES);
      if (!coordinator.has_scheduled_fresh()) lv_timer_pause(timer);
    }, 50, nullptr);
  }
  if (!timer) return;
  for (const char *attribute : attributes) {
    if (attribute) ha_read_coordinator().schedule_fresh(entity_id, attribute, scope, esphome::millis());
  }
  if (ha_read_coordinator().has_scheduled_fresh()) lv_timer_resume(timer);
}

inline void ha_cancel_metadata_refresh(uint32_t scope) {
  ha_read_coordinator().cancel_fresh(scope);
}
