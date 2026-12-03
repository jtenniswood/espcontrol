// =============================================================================
// BUTTON GRID - LVGL button grid layout, parsing, and HA entity binding
// =============================================================================
// Shared C++ utilities included by each device's sensors.yaml lambda. Handles:
//   - Parsing semicolon-delimited button config strings into structured fields
//   - Grid layout with double-height (d), double-wide (w), and 2×2 big (b) cells
//   - LVGL visual setup for toggle buttons, sensor/time cards, and slider widgets
//   - Home Assistant state subscriptions and action dispatch
//   - Subpage creation (nested grid screens with back button)
// =============================================================================
#pragma once
#include <string>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <cctype>
#include <cstdint>
#include <ctime>
#include <cmath>
#include <algorithm>
#include <vector>
#include <functional>
#include "esphome/components/api/homeassistant_service.h"
#include "esphome/components/http_request/http_request.h"
#include "esphome/components/artwork_image/artwork_image.h"
#include "esphome/components/lvgl/lvgl_esphome.h"
#include "esphome/core/string_ref.h"
#include "i18n_generated.h"
#include "icons.h"
#include "backlight.h"

// Public compatibility include. Device YAML includes this file, while the
// implementation is split into focused headers below for easier review.
#include "button_grid_limits.h"
#include "button_grid_string.h"
#include "display_text.h"

#include "button_grid_ha.h"
#include "ha_connection_warning.h"
#include "button_grid_config.h"
#include "button_grid_style.h"
#include "button_grid_continuous_corners.h"
#include "theme_runtime_tree.h"
#include "button_grid_card_runtime.h"
#include "button_grid_layout.h"
#include "button_grid_touch.h"
#include "button_grid_display.h"
#include "button_grid_cards.h"
#include "button_grid_modal.h"
#include "button_grid_subscriptions.h"
#include "button_grid_vacuum.h"
#include "button_grid_lawn_mower.h"
#include "button_grid_timer.h"
#include "button_grid_flights.h"
#include "button_grid_actions.h"
#include "button_grid_media_group.h"
#include "button_grid_media_slider_lifecycle.h"
#include "button_grid_sliders.h"
#include "button_grid_fan.h"
#include "button_grid_climate.h"
#include "button_grid_confirm.h"
#include "button_grid_option_select.h"
#include "battery_status.h"
#include "button_grid_media.h"
#include "button_grid_subpages.h"
#include "network_status.h"
#include "button_grid_alarm.h"
#include "screensaver_pin_ui.h"
#include "button_grid_navigation.h"
#include "theme_runtime_ui.h"
#include "button_grid_grid.h"

#include "button_grid_remote_modal.h"
#include "button_grid_navigation_receipt.h"

// Compiled adapter; production selection waits for complete renderer parity.
#include "page_climate_modal.h"
#include "page_light_cover_modal.h"

#include "page_ha_forecast_requests.h"
#include "page_ha_agenda.h"
#include "page_ha_media_transport.h"

#include "page_weather_modal.h"

#include "page_media_volume_modal.h"

#include "page_media_control_modal.h"

#include "page_fan_control_modal.h"
#include "page_fan_preset_modal.h"
#include "page_option_select_modal.h"
#include "page_esphome_local_sensor_provider.h"
#include "page_internal_relay_provider.h"

#include "family_calendar_ui.h"

#include "page_native_modal_bank.h"
#include "editable_clock_bar.h"
