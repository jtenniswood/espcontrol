#pragma once

#include <cstdint>
#include <cstdio>
#include <vector>

#include "custom_icon_glyphs.h"
#include "panel_config_document.h"
#include "panel_config_representation.h"
#include "configuration_release_policy.h"
#include "device_ui_limits.h"
#include "wallpaper_format.h"

namespace espcontrol::configuration {

constexpr uint16_t PANEL_CONFIG_API_VERSION = 1;
// Version 2 editors send the reset epoch on configuration writes.
constexpr uint16_t PANEL_CONFIG_WEB_ASSET_VERSION = 2;
// Size of the response without custom icons; each custom icon adds at most
// PANEL_CONFIG_CAPABILITIES_BYTES_PER_CUSTOM_ICON ("10FFFD" in quotes, comma).
constexpr size_t PANEL_CONFIG_CAPABILITIES_BASE_JSON_BYTES = 1056;
constexpr size_t PANEL_CONFIG_CAPABILITIES_BYTES_PER_CUSTOM_ICON = 9;
// Reader depth and writable depth are separate rollout capabilities. A
// depth-two reader must ship before a release can enable durable graph writes.
struct PanelConfigResourceLimits {
  size_t cards{0}, pages{0}, page_store_bytes{0}, state_metadata_bytes{0}, ha_state_bytes{0};
};
#ifdef ESPCONTROL_DEVICE_UI_SLOT_COUNT
constexpr unsigned PANEL_CONFIG_READ_NAVIGATION_DEPTH = DEVICE_UI_LIMITS.max_navigation_depth;
static_assert(PANEL_CONFIG_READ_NAVIGATION_DEPTH == PANEL_CONFIG_STORAGE_READ_NAVIGATION_DEPTH);
constexpr PanelConfigResourceLimits PANEL_CONFIG_RESOURCE_LIMITS{
    DEVICE_UI_LIMITS.max_cards(), DEVICE_UI_LIMITS.max_pages(), DEVICE_UI_LIMITS.page_store_bytes,
    DEVICE_UI_LIMITS.state_metadata_bytes, DEVICE_UI_LIMITS.ha_state_bytes};
#else
constexpr unsigned PANEL_CONFIG_READ_NAVIGATION_DEPTH = PANEL_CONFIG_STORAGE_READ_NAVIGATION_DEPTH;
constexpr PanelConfigResourceLimits PANEL_CONFIG_RESOURCE_LIMITS{};
#endif
constexpr unsigned PANEL_CONFIG_WRITE_NAVIGATION_DEPTH =
    PANEL_CONFIG_STORAGE_WRITE_NAVIGATION_DEPTH;
constexpr const char *PANEL_CONFIG_WEB_ASSET_DELIVERY = "manifest";

inline bool &panel_config_read_supported() {
  static bool supported = false;
  return supported;
}

inline void set_panel_config_read_supported(bool supported) {
  panel_config_read_supported() = supported;
}

inline bool &panel_config_write_supported() {
  static bool supported = false;
  return supported;
}

inline void set_panel_config_write_supported(bool supported) {
  panel_config_write_supported() = supported;
}

// The icons compiled into font_icon_main beyond the built-in set come from
// custom_icon_glyphs.h, the same list find_icon() draws from. The web icon
// picker only offers these, so it never suggests a glyph the display lacks.
inline size_t panel_config_capabilities_json_capacity() {
  return PANEL_CONFIG_CAPABILITIES_BASE_JSON_BYTES +
         custom_icon_glyphs().size() * PANEL_CONFIG_CAPABILITIES_BYTES_PER_CUSTOM_ICON;
}

// The delivery marker lets the hosted bridge distinguish firmware that
// understands the versioned web-asset manifest from earlier installations.
inline bool write_panel_config_capabilities_json(char *output,
                                                 size_t output_capacity,
                                                 size_t *output_size,
                                                 size_t durable_document_bytes = 0,
                                                 bool wallpaper_available = false) {
  if (output == nullptr || output_size == nullptr || output_capacity == 0)
    return false;
  int written = std::snprintf(
      output, output_capacity,
      "{\"clock_bar\":{\"version\":1},\"background\":{\"version\":1,\"wallpaper_dimming\":true},\"wallpaper\":{\"version\":1,\"available\":%s,\"opacity\":true,\"state_opacity\":true,\"jpeg\":%s,\"max_side\":%u,\"max_pixels\":%u,\"max_bytes\":%u},\"screensaver_pin\":{\"version\":1},\"identity\":{\"version\":1},\"api\":{\"version\":%u},\"configuration\":{\"document_versions\":[%s],\"default_document_version\":1,\"durable_document_version\":%u,\"max_v2_document_bytes\":%u,\"max_navigation_depth\":%u,\"writable_navigation_depth\":%u,"
      "\"max_durable_document_bytes\":%u,\"max_runtime_cards\":%u,\"max_runtime_pages\":%u,\"max_page_store_bytes\":%u,\"max_state_metadata_bytes\":%u,\"max_ha_state_bytes\":%u,"
      "\"read\":%s,\"write\":%s,\"max_record_body_bytes\":%u,\"preserves_inactive_records\":%s},\"web_assets\":{\"versions\":[%u],"
      "\"delivery\":\"%s\"},\"card_colors\":{\"rules_version\":1,\"extended_rules\":true,\"action_rules\":true},"
      "\"reset\":{\"modes\":[\"customization\",\"factory\"],\"status\":\"/api/v1/reset\"},"
      "\"icons\":{\"custom\":[",
      wallpaper_available ? "true" : "false",
#ifdef USE_ARTWORK_IMAGE_JPEG_SUPPORT
      "true",
#else
      "false",
#endif
      static_cast<unsigned>(WALLPAPER_JPEG_MAX_SIDE),
      static_cast<unsigned>(WALLPAPER_JPEG_MAX_PIXELS),
      static_cast<unsigned>(WALLPAPER_MAX_BYTES),
      static_cast<unsigned>(PANEL_CONFIG_API_VERSION),
      panel_config_read_supported() && panel_config_write_supported() ? "1,2" : "1",
      static_cast<unsigned>(PANEL_CONFIG_DURABLE_WRITE_VERSION),
      static_cast<unsigned>(PANEL_CONFIG_V2_HTTP_MAX_BYTES),
      PANEL_CONFIG_READ_NAVIGATION_DEPTH,
      PANEL_CONFIG_WRITE_NAVIGATION_DEPTH,
      static_cast<unsigned>(durable_document_bytes),
      static_cast<unsigned>(PANEL_CONFIG_RESOURCE_LIMITS.cards),
      static_cast<unsigned>(PANEL_CONFIG_RESOURCE_LIMITS.pages),
      static_cast<unsigned>(PANEL_CONFIG_RESOURCE_LIMITS.page_store_bytes),
      static_cast<unsigned>(PANEL_CONFIG_RESOURCE_LIMITS.state_metadata_bytes),
      static_cast<unsigned>(PANEL_CONFIG_RESOURCE_LIMITS.ha_state_bytes),
      panel_config_read_supported() ? "true" : "false",
      panel_config_write_supported() ? "true" : "false",
      static_cast<unsigned>(PANEL_CONFIG_MAX_RECORD_BODY_BYTES),
      panel_config_read_supported() && panel_config_write_supported() ? "true" : "false",
      static_cast<unsigned>(PANEL_CONFIG_WEB_ASSET_VERSION),
      PANEL_CONFIG_WEB_ASSET_DELIVERY);
  if (written < 0 || static_cast<size_t>(written) >= output_capacity)
    return false;
  size_t length = static_cast<size_t>(written);
  const std::vector<CustomIconGlyph> &icons = custom_icon_glyphs();
  for (size_t i = 0; i < icons.size(); i++) {
    written = std::snprintf(output + length, output_capacity - length, "%s\"%X\"",
                            i == 0 ? "" : ",", static_cast<unsigned>(icons[i].codepoint));
    if (written < 0 || static_cast<size_t>(written) >= output_capacity - length)
      return false;
    length += static_cast<size_t>(written);
  }
  written = std::snprintf(output + length, output_capacity - length, "]}}");
  if (written < 0 || static_cast<size_t>(written) >= output_capacity - length)
    return false;
  *output_size = length + static_cast<size_t>(written);
  return true;
}

}  // namespace espcontrol::configuration
