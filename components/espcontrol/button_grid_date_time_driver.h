#pragma once

#include "lvgl_object_flags.h"

// Shared lifecycle driver for Calendar, Clock, and World Clock runtime types.
// Calendar binds to Home Assistant's date source; the local-time variants use
// the central timezone update registry.

namespace espcontrol::cards {

inline bool date_time_driver_matches(const Context &context) {
  using Type = card_runtime::CardTypeId;
  if (context.runtime.driver != card_runtime::CardDriverId::DATE_TIME) return false;
  return context.runtime.type == Type::CALENDAR ||
         context.runtime.type == Type::CLOCK ||
         context.runtime.type == Type::TIMEZONE;
}

inline bool date_time_driver_setup_visual(
    BtnSlot &slot, const ParsedCfg &config, const Context &context,
    const CardPalette &palette) {
  if (!date_time_driver_matches(context)) return false;

  if (palette.has_sensor_color) {
    lv_obj_set_style_bg_color(
      slot.btn, lv_color_hex(palette.surface_sensor_val),
      static_cast<lv_style_selector_t>(LV_PART_MAIN) |
        static_cast<lv_style_selector_t>(LV_STATE_DEFAULT));
  }
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.icon_lbl, true);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.sensor_container, false);
  const bool calendar =
    context.runtime.type == card_runtime::CardTypeId::CALENDAR;
  lv_label_set_display_text(slot.sensor_lbl, calendar ? "--" : "--:--");
  lv_label_set_display_text(slot.unit_lbl, "");

  if (calendar) {
    lv_label_set_display_text(slot.text_lbl, espcontrol_i18n("Date"));
    register_calendar_card(
      slot.sensor_lbl, slot.unit_lbl, slot.text_lbl,
      calendar_card_shows_time(config), cfg_option_token_present(config.options, "weekday"));
  } else if (context.runtime.type == card_runtime::CardTypeId::TIMEZONE) {
    const std::string label = config.label.empty()
      ? timezone_city_label(config.entity)
      : config.label;
    lv_label_set_display_text(slot.text_lbl, label.c_str());
    register_timezone_card(
      slot.sensor_lbl, slot.unit_lbl, slot.text_lbl,
      config.entity, config.label);
  } else {
    lv_label_set_display_text(slot.text_lbl, "");
    register_timezone_card(
      slot.sensor_lbl, slot.unit_lbl, slot.text_lbl,
      config.entity, "", false);
  }
  return true;
}

inline bool date_time_driver_attach_interaction(
    BtnSlot &slot, const ParsedCfg &, const Context &context) {
  if (!date_time_driver_matches(context)) return false;
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(slot.btn, false);
  return true;
}

inline bool date_time_driver_bind_data(
    BtnSlot &, const ParsedCfg &config, const Context &context) {
  if (!date_time_driver_matches(context)) return false;
  if (context.runtime.type == card_runtime::CardTypeId::CALENDAR) {
    subscribe_calendar_date_source(config.entity);
  }
  // Local-time cards are registered during visual setup and receive updates
  // from update_timezone_cards(). They do not own an HA subscription.
  return date_time_driver_matches(context);
}

inline bool date_time_driver_large_layout(
    const Context &context, int row_span, int col_span) {
  if (context.runtime.type == card_runtime::CardTypeId::CLOCK) {
    return large_number_square_card_layout(row_span, col_span) ||
           card_span_is_wide(row_span, col_span) ||
           col_span > CARD_SIZE_WIDE_COL_SPAN;
  }
  return large_number_square_card_layout(row_span, col_span);
}

inline bool date_time_driver_refresh_layout(
    BtnSlot &slot, const ParsedCfg &config, const Context &context,
    const DisplayProfile &display, int row_span, int col_span) {
  if (!date_time_driver_matches(context)) return false;
  if (context.runtime.type == card_runtime::CardTypeId::CALENDAR) {
    if (large_number_square_card_layout(row_span, col_span) &&
        card_large_numbers_active_for_layout(config, row_span, col_span) &&
        display_large_sensor_font(display)) {
      apply_large_sensor_number_style(
        slot, display_large_sensor_font(display),
        display_large_sensor_unit_offset_percent(display));
      if (wide_large_date_time_card_layout(row_span, col_span)) {
        apply_wide_large_date_time_card_layout(
          slot, calendar_card_shows_time(config)
            ? LV_ALIGN_LEFT_MID
            : LV_ALIGN_CENTER);
      }
    }
    return true;
  }
  const bool large_layout =
    date_time_driver_large_layout(context, row_span, col_span);
  const bool large_numbers = card_large_numbers_supported(config) &&
    !card_large_numbers_disabled(config) &&
    (large_layout || card_large_numbers_enabled(config));
  const bool explicitly_large_clock =
    context.runtime.type == card_runtime::CardTypeId::CLOCK &&
    card_large_numbers_enabled(config);
  if ((!large_layout && !explicitly_large_clock) ||
      !large_numbers || !display_large_sensor_font(display)) {
    return true;
  }

  apply_large_sensor_number_style(
    slot, display_large_sensor_font(display),
    display_large_sensor_unit_offset_percent(display));
  if (context.runtime.type == card_runtime::CardTypeId::CLOCK &&
      col_span > CARD_SIZE_WIDE_COL_SPAN) {
    const lv_align_t align = cfg_option_token_present(config.options, "center_clock")
      ? LV_ALIGN_CENTER
      : LV_ALIGN_LEFT_MID;
    apply_wide_large_date_time_card_layout(slot, align);
  } else if (card_span_is_wide(row_span, col_span)) {
    const lv_align_t align =
      context.runtime.type == card_runtime::CardTypeId::CLOCK
        ? LV_ALIGN_LEFT_MID
        : LV_ALIGN_CENTER;
    apply_wide_large_date_time_card_layout(slot, align);
  }
  return true;
}

inline bool date_time_driver_cleanup(
    BtnSlot &, const ParsedCfg &, const Context &context) {
  // The central calendar/timezone registries are reset before each grid
  // rebuild. These cards own no dynamic allocations.
  return date_time_driver_matches(context);
}

}  // namespace espcontrol::cards
