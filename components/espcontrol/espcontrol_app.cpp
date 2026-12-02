#include "espcontrol_app.h"
#include "device_reset.h"
#include "espcontrol_mcp_endpoint.h"
#include "display_capture_endpoint.h"
#include "home_assistant_transport_runtime.h"
#include "esphome/components/artwork_image/transfer_observer.h"

#include <algorithm>
#include <array>
#include <cinttypes>
#include <new>

#ifdef USE_ESP32
#include <esp_heap_caps.h>
#endif

#include "esphome/core/log.h"

#include "button_grid.h"
#include "configuration_main_loop.h"
#include "panel_config_asset_references.h"
#include "configuration_release_policy.h"
#include "configuration_service.h"
#include "configuration_store.h"
#include "panel_config_capabilities_endpoint.h"
#include "panel_config_endpoint_policy.h"
#include "panel_config_field.h"
#include "panel_config_espidf_storage.h"
#include "panel_config_http_context.h"
#include "panel_config_legacy_adapter.h"
#include "panel_config_read_endpoint.h"
#include "panel_entity_reference_response.h"
#include "panel_config_runtime_adapter.h"
#include "panel_config_service_validator.h"
#include "panel_config_storage_selection.h"
#include "panel_config_storage_migration.h"
#include "panel_config_transient_storage.h"
#include "panel_config_write_endpoint.h"
#include "panel_identity_endpoint.h"
#include "wifi_settings_endpoint.h"
#include "ha_entity_catalog_endpoint.h"
#include "panel_backup_endpoint.h"
#include "screensaver_pin_endpoint.h"
#include "gpio_relays_endpoint.h"
#include "clock_bar_endpoint.h"

// Optional bridge for the IDF event stream. Both callers run on the firmware
// loop; no HTTP-task request or full configuration read is needed.
extern "C" bool espcontrol_native_configuration_generation(uint32_t *generation) {
  const auto &context = espcontrol::configuration::panel_config_http_context();
  if (!generation || !context.ready.load(std::memory_order_acquire) || !context.service)
    return false;
  const auto state = context.service->compatibility_state();
  if (!state.known) return false;
  *generation = state.generation;
  return true;
}

extern "C" void espcontrol_register_web_server_handlers(
    esphome::web_server_idf::AsyncWebServer *server) {
#ifdef USE_WEBSERVER
  if (server == nullptr) return;
  espcontrol::reset::register_handlers(*server);
  espcontrol::mcp::register_endpoint(*server);
  espcontrol::card_asset_http::register_endpoints(*server);
  espcontrol::register_panel_identity_endpoint(*server);
#ifdef USE_CAPTIVE_PORTAL
  server->addHandler(&espcontrol::WifiSettingsHandler::instance());
#endif
  espcontrol::register_display_capture_endpoint(*server);
  espcontrol::backup::register_panel_backup_endpoint(*server);
  espcontrol::register_screensaver_pin_endpoint(*server);
#ifdef USE_ESPCONTROL_GPIO_RELAYS
  // The web server can register handlers before EspControlApp::setup().
  espcontrol::register_gpio_relays_endpoint(*server);
#endif
  espcontrol::clockbar::register_endpoint(*server);
  espcontrol::register_ha_entity_catalog_endpoint(*server);
  register_local_sensor_endpoint(*server);
  register_local_action_endpoint(*server);
  espcontrol::configuration::register_panel_config_capabilities_endpoint(*server);
  espcontrol::configuration::register_panel_config_read_endpoint(*server);
  espcontrol::configuration::register_panel_entity_references(*server);
  espcontrol::configuration::register_panel_config_write_endpoint(*server);
#else
  (void) server;
#endif
}

namespace espcontrol {

static const char *const TAG = "espcontrol.config";
// This component is shared by devices whose OTA rollback window can be as
// short as 10 seconds. Leave enough of that window for initialization itself
// to fail safely after the display and restored text entities have settled.
constexpr uint32_t NATIVE_CONFIGURATION_INITIALIZATION_DELAY_MS = 5000;

static uint8_t *allocate_configuration_slot(size_t size) {
#ifdef USE_ESP32
  // Native v1/v2 conversion scratch requires eight-byte alignment. Ordinary
  // ESP32 PSRAM allocations only guarantee four bytes, so heap reuse can make
  // an otherwise valid configuration fail representation conversion.
  return static_cast<uint8_t *>(
      heap_caps_aligned_alloc(8, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
#else
  (void)size;
  return nullptr;
#endif
}

static void release_configuration_slot(uint8_t *buffer) {
#ifdef USE_ESP32
  heap_caps_free(buffer);
#else
  (void)buffer;
#endif
}

class EspControlApp::NativeConfigurationRuntime {
 public:
   // The profile-sized owner is below the ordinary malloc internal-preference
   // threshold on several devices. Keep its metadata explicitly in PSRAM and
   // preserve the existing fallible initialization contract.
   static void *operator new(size_t size, const std::nothrow_t &) noexcept {
#ifdef USE_ESP32
     return allocate_configuration_slot(size);
#else
     return ::operator new(size, std::nothrow);
#endif
   }
   static void operator delete(void *storage) noexcept {
#ifdef USE_ESP32
     release_configuration_slot(static_cast<uint8_t *>(storage));
#else
     ::operator delete(storage);
#endif
   }
   static void operator delete(void *storage, const std::nothrow_t &) noexcept {
     operator delete(storage);
   }

   NativeConfigurationRuntime()
       : legacy_config(text_bindings, allocate_configuration_slot, release_configuration_slot),
         runtime_config(text_bindings, allocate_configuration_slot, release_configuration_slot),
         validator(allocate_configuration_slot, release_configuration_slot),
         backend(blobs, allocate_configuration_slot,
                 release_configuration_slot),
         store(backend) {}

   configuration::PanelConfigTextBindings text_bindings{};
   configuration::PanelConfigLegacyAdapter legacy_config;
   configuration::PanelConfigRuntimeAdapter runtime_config;
   configuration::PanelConfigDocumentValidator validator{};
   configuration::EspIdfPanelConfigBlobStorage blobs{};
   configuration::TransientBlobStorageBackend<
       PANEL_CONFIG_STORAGE_SLOT_CAPACITY>
       backend;
   configuration::ConfigurationStore store;
   configuration::ConfigurationMainLoop transactions;
   configuration::ConfigurationCompatibilityRetry compatibility_retry;
   bool document_available{false};
   bool service_configured{false};
   bool storage_ready{false};
   size_t slot_capacity{0};
   bool boot_configuration_pending{false};
   bool boot_configuration_due{false};
};

EspControlApp::EspControlApp() = default;

EspControlApp::~EspControlApp() = default;

void EspControlApp::set_custom_icons(std::initializer_list<uint32_t> codepoints) {
  set_custom_icon_codepoints(codepoints);
}

bool EspControlApp::install_application_scene(ApplicationSceneRuntime& scene) {
  if (shutting_down_ || !scene.ready()) return false;
  if (application_scene_) return application_scene_ == &scene;
  if (native_configuration_initialized_ || core_.configuration_service()) return false;
  application_scene_ = &scene;
  return true;
}

bool EspControlApp::require_application_scene() {
  if (shutting_down_ || native_configuration_initialized_ ||
      core_.configuration_service())
    return false;
  application_scene_required_ = true;
  return true;
}

configuration::ConfigurationRuntimeAdapter* EspControlApp::selected_configuration_runtime() {
  if (application_scene_)
    return application_scene_;
  if (application_scene_required_) {
    class Unavailable final
        : public configuration::ConfigurationRuntimeAdapter {
    public:
      bool prepare(uint16_t, const uint8_t *, size_t) override { return false; }
      bool apply(uint16_t, const uint8_t *, size_t) override { return false; }
    };
    static Unavailable unavailable;
    return &unavailable;
  }
  return native_configuration_runtime_ ? &native_configuration_runtime_->runtime_config : nullptr;
}

void EspControlApp::set_panel_config_device_profile(const char *device_profile) {
  panel_config_device_profile_ = device_profile;
}

void EspControlApp::set_panel_config_button_order(
    configuration::PanelConfigField *button_order) {
  panel_config_button_order_ = button_order;
}

void EspControlApp::set_panel_config_button_on_color(
    configuration::PanelConfigField *button_on_color) {
  panel_config_button_on_color_ = button_on_color;
}

void EspControlApp::set_panel_config_button(
    uint8_t slot, configuration::PanelConfigField *button,
    configuration::PanelConfigField *subpage_0, configuration::PanelConfigField *subpage_1,
      configuration::PanelConfigField *subpage_2, configuration::PanelConfigField *subpage_3,
      configuration::PanelConfigField *subpage_4, configuration::PanelConfigField *subpage_5,
      configuration::PanelConfigField *subpage_6, configuration::PanelConfigField *subpage_7) {
  if (slot == 0 || slot > panel_config_button_texts_.size()) return;
  auto &sources = panel_config_button_texts_[slot - 1];
  sources = {};
  sources.button = button;
  const std::array<configuration::PanelConfigField *, 8> chunks = {
      subpage_0, subpage_1, subpage_2, subpage_3,
      subpage_4, subpage_5, subpage_6, subpage_7};
  std::copy_n(chunks.begin(), sources.subpages.size(),
              sources.subpages.begin());
}

bool EspControlApp::native_configuration_requested() const {
  return panel_config_device_profile_ != nullptr &&
         panel_config_button_order_ != nullptr;
}

bool EspControlApp::create_native_configuration_runtime() {
  if (native_configuration_runtime_ != nullptr) return true;
  NativeConfigurationRuntime *runtime =
      new (std::nothrow) NativeConfigurationRuntime();
  if (runtime == nullptr) {
    ESP_LOGE(TAG, "Native configuration runtime memory is unavailable");
    return false;
  }
  native_configuration_runtime_.reset(runtime);
  runtime->text_bindings.set_device_profile(panel_config_device_profile_);
  runtime->text_bindings.set_button_order(panel_config_button_order_);
  runtime->text_bindings.set_button_on_color(panel_config_button_on_color_);
  for (size_t index = 0; index < panel_config_button_texts_.size(); ++index) {
    const PanelConfigTextSources &sources = panel_config_button_texts_[index];
    // Device profiles only provide text entities for their real panel slots.
    // Do not register placeholder fields for the remaining fixed-capacity
    // entries: a restored document would correctly try to clear them, but the
    // placeholders cannot accept a value.
    if (sources.button == nullptr) continue;
    std::array<configuration::PanelConfigTextValue *,
               configuration::PanelConfigTextBindings::MAX_SUBPAGE_CHUNKS>
        subpages{};
    for (size_t subpage = 0; subpage < sources.subpages.size(); ++subpage) {
      subpages[subpage] = sources.subpages[subpage];
    }
    if (!runtime->text_bindings.set_button(static_cast<uint8_t>(index + 1),
                                          sources.button, subpages)) {
      ESP_LOGE(TAG, "Configured layout fields exceed their compiled capacity");
      native_configuration_runtime_.reset();
      return false;
    }
  }
  return true;
}

void EspControlApp::register_panel_config_endpoints() {
  // Do not let an early reconnect cache a legacy-only capability response
  // while the deferred native configuration setup is still in progress.
  if (!native_configuration_initialized_ || panel_config_http_context_bound_)
    return;
  configuration::ConfigurationService *const panel_config_service =
      core_.configuration_service();
  NativeConfigurationRuntime *const runtime = native_configuration_runtime_.get();
  const bool can_bind_document_endpoints =
      panel_config_service != nullptr && runtime != nullptr &&
      runtime->document_available && runtime->slot_capacity > 0;
  if (!can_bind_document_endpoints) {
    ESP_LOGE(TAG,
             "Native configuration endpoints unavailable: service=%s "
             "runtime=%s document=%s",
             panel_config_service != nullptr ? "ready" : "missing",
             runtime != nullptr ? "ready" : "missing",
             runtime != nullptr && runtime->document_available ? "ready"
                                                               : "missing");
    configuration::set_panel_config_read_supported(false);
    configuration::set_panel_config_write_supported(false);
    panel_config_http_context_bound_ = true;
    configuration::set_panel_config_http_context_initialization_complete(true);
    return;
  }
  configuration::bind_panel_config_http_context(
      *panel_config_service, runtime->transactions, runtime->slot_capacity,
      allocate_configuration_slot, release_configuration_slot,
      web_auth_username_ == nullptr ? "" : web_auth_username_,
      web_auth_password_ == nullptr ? "" : web_auth_password_);
  configuration::set_panel_config_read_supported(true);
  configuration::set_panel_config_write_supported(true);
  // The context transitions from not-ready to ready once. Rebinding it from
  // loop() would briefly make concurrent requests observe a false readiness
  // flag and rewrite the shared pointers while the web task is using them.
  panel_config_http_context_bound_ = true;
  configuration::set_panel_config_http_context_initialization_complete(true);
}

void EspControlApp::apply_boot_configuration() {
  if (shutting_down_) return;
  NativeConfigurationRuntime *const runtime = native_configuration_runtime_.get();
  if (runtime == nullptr || !runtime->boot_configuration_pending ||
      runtime->slot_capacity == 0)
    return;

  // The timeout establishes the startup delay. A busy scene keeps this work
  // pending for a later safe application loop, without scheduling more timers.
  runtime->boot_configuration_due = true;
  if (application_scene_ && !application_scene_->maintenance_ready()) return;
  if (!configuration_buffer_retry_.ready(esphome::millis()))
    return;
  configuration::ConfigurationService *const panel_config_service =
      core_.configuration_service();
  if (panel_config_service == nullptr) return;
  configuration::ConfigurationBuffer buffer(allocate_configuration_slot,
                                            release_configuration_slot);
  auto *document = buffer.allocate(runtime->slot_capacity);
  if (!document) {
    configuration_buffer_retry_.failed(esphome::millis());
    return;
  }
  // Reload the newest durable generation now, never a setup-time snapshot.
  // This scoped output stays alive through preparation, activation and
  // publication.
  const configuration::ServiceLoadResult loaded =
      panel_config_service->load_and_apply_runtime(document,
                                                   runtime->slot_capacity);
  if (loaded.status == configuration::ServiceStatus::ALLOCATION_FAILED) {
    configuration_buffer_retry_.failed(esphome::millis());
    return;
  }
  runtime->boot_configuration_pending = false;
  runtime->boot_configuration_due = false;
  configuration_buffer_retry_.clear();
  if (loaded.status == configuration::ServiceStatus::LEGACY_MIRROR_FAILED) {
    native_configuration_applied_ = true;
    ESP_LOGW(TAG, "Native configuration restored; compatibility text "
                  "publication is incomplete");
    return;
  }
  if (!loaded.ok()) {
    ESP_LOGE(TAG, "Native configuration could not reload for the live grid (%u)",
             static_cast<unsigned>(loaded.status));
    return;
  }
  native_configuration_applied_ = true;
}

CardAssetReferenceState EspControlApp::check_recovery_references(
    void *context, const std::string &id) {
  auto *app = static_cast<EspControlApp *>(context);
  if (app == nullptr) return CardAssetReferenceState::UNAVAILABLE;
  if (!app->native_configuration_requested()) return CardAssetReferenceState::USE_LEGACY;
  auto *runtime = app->native_configuration_runtime_.get();
  auto *service = app->core_.configuration_service();
  if (!app->native_configuration_initialized_ || !app->native_configuration_applied_ ||
      runtime == nullptr || runtime->slot_capacity == 0 || service == nullptr)
    return CardAssetReferenceState::UNAVAILABLE;
  configuration::ConfigurationBuffer buffer(allocate_configuration_slot, release_configuration_slot);
  auto *document = buffer.allocate(runtime->slot_capacity);
  if (!document) return CardAssetReferenceState::UNAVAILABLE;
  const auto loaded = service->load(document, runtime->slot_capacity);
  if (loaded.status == configuration::ServiceStatus::EMPTY)
    return CardAssetReferenceState::UNREFERENCED;
  bool referenced = false;
  if (!loaded.ok() || !panel_config_references_asset(document, loaded.document_size, id, referenced,
      allocate_configuration_slot, release_configuration_slot))
    return CardAssetReferenceState::UNAVAILABLE;
  return referenced ? CardAssetReferenceState::REFERENCED : CardAssetReferenceState::UNREFERENCED;
}

bool EspControlApp::clear_card_asset_references(void *context, const std::string &id) {
  auto *app = static_cast<EspControlApp *>(context);
  if (app == nullptr || !app->native_configuration_initialized_) return false;
  auto *service = app->core_.configuration_service();
  if (service == nullptr) return false;
  // This buffer belongs to this transaction, not the HTTP handler or startup
  // recovery. Keep the large document off the small device task stack/heap.
  const size_t capacity = service->maximum_document_size();
  configuration::ConfigurationBuffer buffer(allocate_configuration_slot,
                                            release_configuration_slot);
  auto *document = buffer.allocate(capacity);
  if (!document) return false;
  struct Context { const std::string &id; size_t capacity; } transform_context{id, capacity};
  const auto result = service->transform_current(document, capacity,
      [](void *context, uint8_t *data, size_t &size) {
        const auto &request = *static_cast<Context *>(context);
        return clear_panel_config_asset_references(data, size, request.capacity, request.id,
            allocate_configuration_slot, release_configuration_slot);
      }, &transform_context);
  if (result.status != configuration::ServiceStatus::OK) {
    ESP_LOGE(TAG, "Card image reference transaction failed (%u)", static_cast<unsigned>(result.status));
    return false;
  }
  return true;
}

void EspControlApp::apply_configuration_text_refresh() {
  if (!configuration_text_refresh_pending_ || !application_scene_ ||
      shutting_down_)
    return;
  auto *runtime = native_configuration_runtime_.get();
  auto *service = core_.configuration_service();
  if (!runtime || !runtime->slot_capacity || !service ||
      runtime->boot_configuration_pending ||
      !application_scene_->maintenance_ready())
    return;
  if (!configuration_buffer_retry_.ready(esphome::millis()))
    return;
  configuration::ConfigurationBuffer buffer(allocate_configuration_slot,
                                            release_configuration_slot);
  auto *document = buffer.allocate(runtime->slot_capacity);
  if (!document) {
    configuration_buffer_retry_.failed(esphome::millis());
    return;
  }
  const auto synchronized =
      service->synchronize_legacy_runtime(document, runtime->slot_capacity);
  if (synchronized.status == configuration::ServiceStatus::ALLOCATION_FAILED) {
    configuration_buffer_retry_.failed(esphome::millis());
    return;
  }
  configuration_text_refresh_pending_ = false;
  configuration_buffer_retry_.clear();
  if (synchronized.status ==
      configuration::ServiceStatus::LEGACY_MIRROR_FAILED) {
    ESP_LOGW(
        TAG,
        "Configuration updated; compatibility synchronization is incomplete");
    return;
  }
  if (!synchronized.ok())
    ESP_LOGE(TAG, "Configuration text edits could not be applied (%u)",
             static_cast<unsigned>(synchronized.status));
}

void EspControlApp::retry_configuration_compatibility() {
  if (shutting_down_ || configuration_text_refresh_pending_ ||
      !reset::ready() || reset::pending()) return;
  auto *runtime = native_configuration_runtime_.get();
  auto *service = core_.configuration_service();
  if (!runtime || !service || !runtime->slot_capacity || runtime->boot_configuration_pending ||
      (application_scene_ && !application_scene_->maintenance_ready())) return;
  const auto state = service->compatibility_state();
  if (!state.retry_pending()) {
    runtime->compatibility_retry.clear();
    return;
  }
  if (!runtime->compatibility_retry.ready(esphome::millis(), state.generation)) return;
  reset::ConfigurationWriteLease lease;
  if (!lease.ready()) {
    runtime->compatibility_retry.failed(esphome::millis());
    return;
  }
  configuration::ConfigurationBuffer buffer(allocate_configuration_slot, release_configuration_slot);
  auto *document = buffer.allocate(runtime->slot_capacity);
  if (!document) {
    runtime->compatibility_retry.failed(esphome::millis());
    return;
  }
  const auto repaired = service->retry_compatibility(document, runtime->slot_capacity);
  if (service->compatibility_state().retry_pending()) {
    runtime->compatibility_retry.failed(esphome::millis());
    ESP_LOGW(TAG, "Compatibility copy remains incomplete; retry deferred (%u)",
             static_cast<unsigned>(repaired.status));
  } else {
    runtime->compatibility_retry.clear();
    if (!repaired.ok())
      ESP_LOGW(TAG, "Compatibility copy cannot represent this native configuration (%u)",
               static_cast<unsigned>(repaired.status));
  }
}

void EspControlApp::setup() {
#if defined(USE_WEBSERVER) && defined(USE_CAPTIVE_PORTAL)
  esphome::wifi::global_wifi_component->add_scan_results_listener(&WifiSettingsHandler::instance());
#endif
  screensaver_pin().setup();
  gpio_relays().setup(gpio_relay_pin_mask_);
  if (gpio_relays().ready()) {
    const auto settings = gpio_relays().settings();
    for (size_t i = 0; i < settings.controls.size(); ++i) {
      const std::string key = "gpio_relay_" + std::to_string(i + 1);
      const std::string label = settings.controls[i].name[0] ? settings.controls[i].name : "GPIO Control " + std::to_string(i + 1);
      register_internal_relay(key, label,
          [i](bool on) { gpio_relays().set(i, on); },
          [i]() { gpio_relays().set(i, true, true); },
          [i]() { return gpio_relays().state(i); });
    }
  }
  home_assistant_endpoint_.setup();
  esphome::artwork_image::TransferObserver::instance().set(
      [this](const std::string &origin) -> uint32_t {
        return home_assistant_endpoint::parse_origin(origin) == home_assistant_endpoint_.origin()
            ? home_assistant_endpoint_.generation() : 0;
      },
      [this](const esphome::artwork_image::TransferNotice &notice) {
        using Failure = esphome::artwork_image::TransferFailure;
        home_assistant_endpoint_.report_download(
            home_assistant_endpoint::parse_origin(notice.request.origin),
            notice.request.endpoint_generation, notice.status,
            notice.failure == Failure::NONE, notice.failure == Failure::TRANSPORT);
      });
  if (core_.start()) {
    cards::set_card_runtime_registry_service(&core_.card_runtime_registry());
  } else {
    ESP_LOGE(TAG, "Application core failed to start");
  }
  card_assets_.set_recovery_reference_callback(&EspControlApp::check_recovery_references, this);
  if (native_configuration_requested())
    card_assets_.set_reference_transaction_callback(
        &EspControlApp::clear_card_asset_references, this);
  if (!card_assets_.start()) {
    ESP_LOGE(TAG, "Card asset service failed to start");
  }

  // Let the display settle before loading and applying the native layout.
  // Keep enough time in the OTA rollback window to detect startup failure.
  ESP_LOGI(TAG, "Deferring native configuration initialization for %" PRIu32 " ms",
           NATIVE_CONFIGURATION_INITIALIZATION_DELAY_MS);
  this->set_timeout(NATIVE_CONFIGURATION_INITIALIZATION_DELAY_MS,
                    [this]() { this->initialize_native_configuration(); });
}

void EspControlApp::defer_native_configuration_initialization() {
  native_configuration_initialization_pending_ = true;
  configuration_buffer_retry_.failed(esphome::millis());
  ESP_LOGW(TAG, "Native configuration is waiting for temporary memory");
}

void EspControlApp::initialize_native_configuration() {
  if (shutting_down_ || native_configuration_initialized_)
    return;
  native_configuration_initialization_pending_ = false;
  ESP_LOGI(TAG, "Starting native configuration initialization");
  if (!native_configuration_requested()) {
    ESP_LOGD(TAG, "Native configuration is not requested for this device");
    native_configuration_initialized_ = true;
    register_panel_config_endpoints();
    return;
  }
  if (!create_native_configuration_runtime()) {
    defer_native_configuration_initialization();
    return;
  }
  NativeConfigurationRuntime &runtime = *native_configuration_runtime_;
  if (!runtime.service_configured) {
    if (!core_.configure_configuration_service(
            runtime.store, runtime.legacy_config, &runtime.validator,
            configuration::PANEL_CONFIG_LEGACY_MODE)) {
      ESP_LOGE(TAG, "Native configuration service is already configured");
      native_configuration_initialized_ = true;
      register_panel_config_endpoints();
      return;
    }
    runtime.service_configured = true;
  }
  configuration::ConfigurationService *const panel_config_service =
      core_.configuration_service();
  if (panel_config_service == nullptr) {
    ESP_LOGE(TAG, "Native configuration service is unavailable");
    defer_native_configuration_initialization();
    return;
  }
  if (!runtime.text_bindings.configured()) {
    ESP_LOGW(TAG, "Native configuration sources are not configured");
    defer_native_configuration_initialization();
    return;
  } else {
    panel_config_service->set_runtime_adapter(nullptr);
    if (!runtime.storage_ready) {
      const configuration::PanelConfigStorageSelection storage =
          configuration::begin_panel_config_storage(
              runtime.blobs, panel_config_card_images_storage_,
              PANEL_CONFIG_STORAGE_SLOT_CAPACITY,
              PANEL_CONFIG_NVS_SLOT_CAPACITY);
      if (!storage.ready || !runtime.backend.begin(storage.slot_capacity)) {
        ESP_LOGE(TAG, "Native configuration storage is unavailable");
        native_configuration_initialized_ = true;
        register_panel_config_endpoints();
        return;
      }
      runtime.slot_capacity = storage.slot_capacity;
      runtime.storage_ready = true;
      if (storage.used_nvs_fallback) {
        ESP_LOGW(TAG,
                 "Card-images partition is unavailable; using NVS with %u-byte "
                 "slots",
                 static_cast<unsigned>(runtime.slot_capacity));
      }
    }
    if (runtime.blobs.supports_range_io()) {
      configuration::EspIdfPanelConfigBlobStorage original;
      // An unreadable NVS source blocks legacy import unless a valid
      // destination already exists.
      original.begin_read_only();
      const auto migrated =
          configuration::migrate_panel_config_storage<PANEL_CONFIG_STORAGE_SLOT_CAPACITY>(
              original, runtime.backend, allocate_configuration_slot,
              release_configuration_slot);
      if (migrated == configuration::StoreStatus::ALLOCATION_FAILED) {
        defer_native_configuration_initialization();
        return;
      }
      if (migrated != configuration::StoreStatus::OK &&
          migrated != configuration::StoreStatus::EMPTY) {
        ESP_LOGE(TAG, "Native storage migration failed (%u); preserving NVS configuration",
                 static_cast<unsigned>(migrated));
        native_configuration_initialized_ = true;
        register_panel_config_endpoints();
        return;
      }
    }
    panel_config_service->set_buffer_allocator(allocate_configuration_slot,
                                               release_configuration_slot);
    configuration::ConfigurationBuffer buffer(allocate_configuration_slot,
                                              release_configuration_slot);
    auto *document = buffer.allocate(runtime.slot_capacity);
    if (!document) {
      defer_native_configuration_initialization();
      return;
    }
    ESP_LOGI(TAG, "Loading native configuration document");
    // Seed first-boot defaults before attaching the scene. The grid applies the
    // stored document after startup, when its LVGL objects are ready.
    configuration::ServiceLoadResult loaded =
        panel_config_service->load(document, runtime.slot_capacity);
    if (configuration::PANEL_CONFIG_LEGACY_MODE ==
            configuration::LegacyConfigurationMode::NATIVE_ONLY &&
        loaded.status == configuration::ServiceStatus::EMPTY) {
      size_t document_size = 0;
      if (runtime.text_bindings.write_document(document, runtime.slot_capacity,
                                               &document_size)) {
        const auto seeded = panel_config_service->save_if_generation(
            0, configuration::PANEL_CONFIG_DOCUMENT_VERSION, document,
            document_size);
        if (seeded.ok()) {
          loaded = panel_config_service->load(document, runtime.slot_capacity);
        } else {
          loaded.status = seeded.status;
        }
      } else {
        loaded.status = configuration::ServiceStatus::INVALID_DOCUMENT;
      }
    }
    panel_config_service->set_runtime_adapter(selected_configuration_runtime());
    if (loaded.status == configuration::ServiceStatus::ALLOCATION_FAILED) {
      defer_native_configuration_initialization();
      return;
    }
    runtime.document_available =
        configuration::panel_config_load_allows_native_endpoints(loaded.status);
    if (!runtime.document_available) {
      ESP_LOGW(TAG,
               "Native configuration initial load failed (%u)",
               static_cast<unsigned>(loaded.status));
    }
    if (loaded.ok()) {
      // Publishing the restored values triggers the existing grid-refresh
      // automations. Run that only after every ESPHome component has completed
      // setup: on P4 panels the grid and LVGL objects are not safe to refresh
      // while this component's WiFi-priority setup callback is still running.
      // Browser PUT requests still apply immediately through the runtime
      // adapter; this deferral is strictly for startup restoration.
      runtime.boot_configuration_pending = true;
      this->set_timeout(1000, [this]() { this->apply_boot_configuration(); });
    } else if (loaded.status == configuration::ServiceStatus::EMPTY) {
      native_configuration_applied_ = true;
    }
  }
  native_configuration_initialized_ = true;
  configuration_buffer_retry_.clear();
  register_panel_config_endpoints();
}

void EspControlApp::loop() {
  if (shutting_down_) return;
  if (native_configuration_initialization_pending_ &&
      !native_configuration_initialized_ &&
      configuration_buffer_retry_.ready(esphome::millis()))
    initialize_native_configuration();
  const bool scene_ready = !application_scene_ || application_scene_->maintenance_ready();
  if (scene_ready && native_configuration_runtime_ != nullptr && core_.configuration_service() != nullptr) {
    native_configuration_runtime_->transactions.process(*core_.configuration_service());
    if (native_configuration_runtime_->boot_configuration_due) apply_boot_configuration();
    apply_configuration_text_refresh();
    retry_configuration_compatibility();
  }
  if (shutting_down_) return;

  gpio_relays().loop(esphome::millis(), [](size_t i, bool on) {
    const std::string key = "gpio_relay_" + std::to_string(i + 1);
    bool label_changed = false;
    if (auto *relay = find_internal_relay(key)) {
      const auto settings = gpio_relays().settings();
      const std::string label = settings.controls[i].name[0]
                                    ? settings.controls[i].name
                                    : "GPIO Control " + std::to_string(i + 1);
      if (relay->label != label) {
        relay->label = label;
        label_changed = true;
      }
    }
    notify_internal_relay_changed(key, on, label_changed);
  });
  home_assistant_endpoint_.loop();
  core_.run_once();
  ha::maintain_subscriptions();
  card_assets_.loop();
  // The app core starts before WiFi so Home Assistant boot automations are
  // safe. The IDF web server starts later, so retry idempotent registrations.
  if (shutting_down_) return;
  register_panel_config_endpoints();
  if (application_scene_ && application_scene_->maintenance_ready()) application_scene_->loop();
}

void EspControlApp::on_safe_shutdown() {
  // ESPHome runs all safe-shutdown hooks before any on_shutdown hook. mDNS
  // shuts down before this AFTER_WIFI component, freeing outstanding query
  // handles, so release our discovery query while the service is still alive.
  home_assistant_endpoint_.shutdown();
}

void EspControlApp::on_shutdown() {
  if (shutting_down_) return;
  shutting_down_ = true;
  if (native_configuration_runtime_ != nullptr)
    native_configuration_runtime_->transactions.stop();
  if (application_scene_) application_scene_->stop();

  gpio_relays().shutdown();
  esphome::artwork_image::TransferObserver::instance().set({}, {});
  cards::set_card_runtime_registry_service(nullptr);
  card_assets_.stop();
  core_.stop();
}

}  // namespace espcontrol
