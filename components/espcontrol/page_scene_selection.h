#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "device_ui_limits.h"

namespace espcontrol {
// One application-lifetime destination for the existing navigation/settings
// entry points. Queries borrow immutable model data only for the current call.
struct PanelPageChoice {
  std::string key;
  std::string path;
};
struct PanelPageChoices {
  static constexpr size_t PAGE_SIZE = 12;
  std::vector<PanelPageChoice> pages;
  bool more{false};
};
class ApplicationSceneNavigation {
public:
  virtual ~ApplicationSceneNavigation() = default;
  virtual bool navigation_ready() const = 0;
  virtual bool grid_configured() const = 0;
  virtual bool has_local_relay_control() const { return false; }
  virtual int subpage_slot() const = 0;
  virtual std::string_view subpage_label() const = 0;
  // Empty when the dashboard is not being presented.
  virtual std::string visible_page_path() const { return {}; }
  virtual bool list_panel_pages(size_t, PanelPageChoices &) const { return false; }
  virtual bool list_message_cards(size_t, PanelPageChoices &) { return false; }
  virtual bool can_open_page_key(std::string_view) const { return false; }
  virtual bool open_page_key(std::string_view) { return false; }
  virtual bool critical_active() const = 0;
  virtual bool can_open_modal(std::string_view) const = 0;
  virtual bool open_modal(std::string_view) = 0;
  virtual bool can_open_subpage(std::string_view) const = 0;
  virtual bool open_subpage(std::string_view) = 0;
  virtual bool close_subpage() = 0;
  virtual bool navigate(std::string_view) = 0;
  virtual bool home() = 0;
  virtual void close_modal() = 0;
  virtual bool open_settings() = 0;
  virtual void close_settings() = 0;
  virtual void display_takeover() = 0;
  virtual void refresh_chrome() = 0;
  // Producer requests are coalesced by the selected application loop.
  const char *message_status{"not_ready"};
  virtual const char *set_card_sublabel(std::string_view, std::string_view, int, bool = false) { return "not_ready"; }
  virtual void refresh_content() {}
  virtual void refresh_weather_forecasts() {}
  // False refreshes image cards and their fresh metadata; true also refreshes
  // media cover art for shared reconnect/endpoint maintenance.
  virtual void refresh_images(bool) {}
  // Temperature policy can change through units, timezone or time sync.
  // Only repaint the retained bank; this is not a configuration replacement.
  virtual void refresh_temperature_unit(bool) {}
  // Forecast high/low order changed; re-render forecast text.
  virtual void refresh_forecast_order() {}
};
inline void limit_home_assistant_page_state(std::string &path) {
  constexpr size_t max_state_bytes = 255;
  if (path.size() <= max_state_bytes) return;
  size_t end = max_state_bytes;
  // At the first excluded byte, back up over a partial UTF-8 character.
  while (end > 0 && (static_cast<unsigned char>(path[end]) & 0xc0) == 0x80) --end;
  path.resize(end);
}

inline ApplicationSceneNavigation *&application_scene_navigation() {
  static ApplicationSceneNavigation *navigation = nullptr;
  return navigation;
}
// The selected renderer is immutable for one boot, including startup failure.
// Device startup declares the selection before reserving any native resources.
inline bool &pooled_application_selection() {
  static bool selected = false;
  return selected;
}
#ifdef ESPCONTROL_DEVICE_UI_SLOT_COUNT
// A generated production UI profile always installs the native bank. Select
// that renderer at compile time, including during startup/allocation failure.
inline constexpr bool pooled_application_selected() { return true; }
inline void select_pooled_application() {}
#else
// Standalone consumers without a selected UI profile retain explicit boot selection.
inline bool pooled_application_selected() {
  return pooled_application_selection();
}
inline void select_pooled_application() {
  pooled_application_selection() = true;
}
#endif
inline bool application_grid_configured(bool legacy_configured) {
  if (!pooled_application_selected())
    return legacy_configured;
  auto *scene = application_scene_navigation();
  return scene && scene->grid_configured();
}
} // namespace espcontrol
