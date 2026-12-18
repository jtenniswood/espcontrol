#pragma once

#include "firmware_update_policy.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>

#include "application_scene_runtime.h"
#include "configuration_buffer.h"
#include "card_asset_service.h"
#include "card_asset_http_api.h"
#include "espcontrol_app_core.h"
#include "esphome/core/component.h"
#include "home_assistant_endpoint_resolver.h"
#include "panel_config_text_storage.h"
#include "panel_flash_layout.h"
#include "panel_identity.h"

namespace espcontrol {

namespace configuration {
class PanelConfigField;
}

// The main ESPHome component boundary for EspControl runtime services.
// PanelIdentity runs separately because network identity must be restored earlier.
// YAML remains a compatibility/wiring layer and accesses services through this
// owner while behaviour moves into compiled modules.
class EspControlApp : public esphome::Component {
 public:
  static constexpr size_t PANEL_CONFIG_STORAGE_SLOT_CAPACITY = espcontrol::PANEL_CONFIG_STORAGE_SLOT_CAPACITY;
  static constexpr size_t PANEL_CONFIG_NVS_SLOT_CAPACITY = 16 * 1024;

  EspControlApp();
  ~EspControlApp();

  void setup() override;
  void loop() override;
  void on_safe_shutdown() override;
  void on_shutdown() override;
  float get_setup_priority() const override {
    // The native configuration wiring can refresh the display.
    // P4 display services are only
    // ready once Wifi setup has completed. Starting the owner earlier makes
    // P4 firmware reset before ESPHome can confirm a new OTA boot.
    return esphome::setup_priority::AFTER_WIFI;
  }

  DisplayModeController &display() { return core_.display(); }
  const DisplayModeController &display() const { return core_.display(); }
  CardAssetService &card_assets() { return card_assets_; }
  const CardAssetService &card_assets() const { return card_assets_; }
  AppLifecycleState lifecycle_state() const { return core_.lifecycle_state(); }
  HomeAssistantEndpointResolver &home_assistant_endpoint() {
    return home_assistant_endpoint_;
  }

  // The scene belongs to the firmware application's UI owner and outlives this
  // component. Installation cannot switch a running legacy grid underneath it.
  bool install_application_scene(ApplicationSceneRuntime& scene);
  // Selected device startup calls this before reserving native UI resources.
  // A failed allocation then refuses writes instead of silently using legacy
  // UI.
  bool require_application_scene();
  // Existing text-entity automations debounce edits before requesting this.
  // The application loop performs all model/storage work at a safe boundary.
  void request_configuration_text_refresh() {
    configuration_text_refresh_pending_ = true;
  }
  void set_panel_config_device_profile(const char *device_profile);
  void set_gpio_relay_pin_mask(uint32_t pin_mask) { gpio_relay_pin_mask_ = pin_mask; }
  void set_panel_config_button_order(configuration::PanelConfigField *button_order);
  void set_panel_config_button_on_color(configuration::PanelConfigField *button_on_color);
  void set_panel_config_button(
      uint8_t slot, configuration::PanelConfigField *button,
      configuration::PanelConfigField *subpage_0, configuration::PanelConfigField *subpage_1,
      configuration::PanelConfigField *subpage_2, configuration::PanelConfigField *subpage_3,
      configuration::PanelConfigField *subpage_4 = nullptr,
      configuration::PanelConfigField *subpage_5 = nullptr,
      configuration::PanelConfigField *subpage_6 = nullptr,
      configuration::PanelConfigField *subpage_7 = nullptr);
  // Codepoints added to font_icon_main beyond the built-in icons (from codegen).
  void set_custom_icons(std::initializer_list<uint32_t> codepoints);
  void set_panel_config_card_images_storage(bool enabled) {
    panel_config_card_images_storage_ = enabled;
  }
  void set_web_auth_credentials(const char *username, const char *password) {
    web_auth_username_ = username;
    web_auth_password_ = password;
    card_asset_http::set_auth_credentials(username, password);
  }

 private:
  class NativeConfigurationRuntime;

  configuration::ConfigurationRuntimeAdapter* selected_configuration_runtime();
  void register_panel_config_endpoints();
  void initialize_native_configuration();
  void defer_native_configuration_initialization();
  void apply_boot_configuration();
  void apply_configuration_text_refresh();
  void retry_configuration_compatibility();
  static bool clear_card_asset_references(void *context, const std::string &id);
  static CardAssetReferenceState check_recovery_references(void *context, const std::string &id);
  bool native_configuration_requested() const;
  bool create_native_configuration_runtime();

  struct PanelConfigTextSources {
    configuration::PanelConfigField *button{nullptr};
    std::array<configuration::PanelConfigField *, configuration::PANEL_CONFIG_TEXT_CHUNK_COUNT> subpages{};
  };

  const char *panel_config_device_profile_{nullptr};
  uint32_t gpio_relay_pin_mask_{0};
  configuration::PanelConfigField *panel_config_button_order_{nullptr};
  configuration::PanelConfigField *panel_config_button_on_color_{nullptr};
  std::array<PanelConfigTextSources, configuration::PANEL_CONFIG_TEXT_SLOT_COUNT> panel_config_button_texts_{};
  bool panel_config_card_images_storage_{false};
  // This owns every non-trivial configuration object. Keeping it separate
  // leaves the ESPHome-created application object safe to construct before
  // the framework's allocators and component setup are ready.
  std::unique_ptr<NativeConfigurationRuntime> native_configuration_runtime_;
  EspControlAppCore core_{};
  CardAssetService card_assets_{};
  HomeAssistantEndpointResolver home_assistant_endpoint_{};
  ApplicationSceneRuntime* application_scene_{nullptr};
  bool application_scene_required_{false};
  bool configuration_text_refresh_pending_{false};
  bool shutting_down_{false};
  bool native_configuration_initialized_{false};
  bool native_configuration_initialization_pending_{false};
  configuration::ConfigurationBufferRetry configuration_buffer_retry_{};
  bool native_configuration_applied_{false};
  bool panel_config_http_context_bound_{false};
  const char *web_auth_username_{nullptr};
  const char *web_auth_password_{nullptr};
};

}  // namespace espcontrol
