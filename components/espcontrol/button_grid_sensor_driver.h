#pragma once

#include "lvgl_object_flags.h"

// Shared lifecycle driver for Home Assistant sensors and the local-sensor
// compatibility form. Numeric, text, icon, duration, and local ESPHome values
// all use the same setup/binding path on the main grid and subpages.

namespace espcontrol::cards {

inline bool sensor_driver_matches(const Context &context) {
  return context.runtime.driver == card_runtime::CardDriverId::SENSOR;
}

inline bool sensor_driver_is_local(
    const ParsedCfg &config, const Context &context) {
  return context.runtime.type == card_runtime::CardTypeId::LOCAL_SENSOR ||
         sensor_card_local_sensor(config);
}

inline bool sensor_driver_is_text(
    const ParsedCfg &config, const Context &context) {
  return sensor_driver_is_local(config, context)
    ? config.precision == "text"
    : is_text_sensor_card(config);
}

inline void sensor_driver_apply_background(
    BtnSlot &slot, const CardPalette &palette) {
  if (!palette.has_sensor_color) return;
  lv_obj_set_style_bg_color(
    slot.btn, lv_color_hex(palette.surface_sensor_val),
    static_cast<lv_style_selector_t>(LV_PART_MAIN) |
      static_cast<lv_style_selector_t>(LV_STATE_DEFAULT));
}

inline bool sensor_driver_setup_visual(
    BtnSlot &slot, const ParsedCfg &config, const Context &context,
    const CardPalette &palette) {
  if (!sensor_driver_matches(context)) return false;

  const bool local = sensor_driver_is_local(config, context);
  sensor_driver_apply_background(slot, palette);
  if ((local && config.entity.empty()) || (!local && config.sensor.empty())) {
    return true;
  }

  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(slot.btn, false);

  if (sensor_large_text_enabled(config)) {
    // Large Text reuses the value label in place of the icon, centred in the
    // card. The font is chosen from the card size in
    // sensor_driver_refresh_layout(). The unit label is hidden and the
    // container is not scrollable, so a full-width value cannot overflow the
    // row and show a scrollbar under the text.
    lv_obj_add_flag(slot.icon_lbl, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(slot.unit_lbl, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(slot.sensor_container, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(slot.sensor_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(slot.sensor_container, lv_pct(100));
    lv_obj_align(slot.sensor_container, LV_ALIGN_CENTER, 0, 0);
    lv_label_set_long_mode(slot.sensor_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_width(slot.sensor_lbl, lv_pct(100));
    lv_obj_set_style_text_align(slot.sensor_lbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_display_text(slot.sensor_lbl, "--");
    lv_label_set_display_text(slot.unit_lbl, "");
    lv_label_set_display_text(slot.text_lbl, "");
    lv_obj_add_flag(slot.text_lbl, LV_OBJ_FLAG_HIDDEN);
    return true;
  }

  if (sensor_driver_is_text(config, context)) {
    setup_toggle_visual(slot, config);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.icon_lbl, false);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.sensor_container, true);
    set_wrapped_button_label_text(slot.text_lbl, "--");
    return true;
  }

  if (!local && config.precision == "icon") {
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.icon_lbl, false);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.sensor_container, true);
    lv_label_set_display_text(slot.icon_lbl, find_icon("Minus"));
    set_card_disabled_state(slot.btn, true);
    if (!config.label.empty()) lv_label_set_display_text(slot.text_lbl, config.label.c_str());
    return true;
  }

  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.icon_lbl, true);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.sensor_container, false);
  if (local) lv_label_set_display_text(slot.sensor_lbl, "--");
  if (config.precision == "time") lv_label_set_display_text(slot.unit_lbl, "");
  if (!config.unit.empty()) {
    const std::string unit = trim_display_unit(config.unit);
    lv_label_set_display_text(slot.unit_lbl, unit.c_str());
  }
  if (!config.label.empty()) lv_label_set_display_text(slot.text_lbl, config.label.c_str());
  return true;
}

inline bool sensor_driver_attach_interaction(
    BtnSlot &slot, const ParsedCfg &, const Context &context) {
  if (!sensor_driver_matches(context)) return false;
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(slot.btn, false);
  return true;
}

inline bool sensor_driver_refresh_layout(
    BtnSlot &slot, const ParsedCfg &config, const Context &context,
    const DisplayProfile &display, int row_span, int col_span) {
  if (!sensor_driver_matches(context)) return false;
  if (sensor_large_text_enabled(config)) {
    // Wide and Large cards get the media-control title font; a Single card
    // keeps the smaller title font so short words still fit its width.
    const lv_font_t *font = col_span > 1
      ? display_media_control_title_font(display)
      : display_media_title_font(display);
    if (slot.sensor_lbl && font) {
      lv_obj_set_style_text_font(slot.sensor_lbl, font, LV_PART_MAIN);
    }
    if (slot.sensor_container) lv_obj_align(slot.sensor_container, LV_ALIGN_CENTER, 0, 0);
    return true;
  }
  if (sensor_driver_is_local(config, context) ||
      sensor_driver_is_text(config, context) || config.precision == "icon") {
    return true;
  }
  const bool use_large_font =
    large_number_square_card_layout(row_span, col_span) &&
    card_large_numbers_active_for_layout(config, row_span, col_span) &&
    display_large_sensor_font(display);
  if (use_large_font) {
    apply_large_sensor_number_style(
      slot, display_large_sensor_font(display),
      display_large_sensor_unit_offset_percent(display));
  } else {
    if (slot.sensor_lbl && display_sensor_font(display)) {
      lv_obj_set_style_text_font(slot.sensor_lbl, display_sensor_font(display), LV_PART_MAIN);
    }
    if (slot.unit_lbl) {
      lv_obj_set_style_translate_y(slot.unit_lbl, 0, LV_PART_MAIN);
    }
  }
  return true;
}

inline bool sensor_driver_cleanup(
    BtnSlot &slot, const ParsedCfg &, const Context &context) {
  // This is called before every visual rebind, including a change to a
  // different card family. Stop old local values reaching reused labels.
  local_sensor_unregister_owner(slot.btn);
  lv_obj_remove_event_cb(slot.btn, local_sensor_owner_deleted);
  return sensor_driver_matches(context);
}

inline void sensor_driver_register_local_value(
    BtnSlot &slot, const ParsedCfg &config) {
  const bool is_text = config.precision == "text";
  LocalSensorControl control;
  control.key = config.entity;
  control.is_text = is_text;
  control.precision = 0;
  control.sensor_lbl = is_text ? nullptr : slot.sensor_lbl;
  control.text_lbl = is_text ? slot.text_lbl : nullptr;
  control.owner = slot.btn;
  if (!is_text && !config.precision.empty()) {
    control.precision = atoi(config.precision.c_str());
  }

  local_sensor_unregister_owner(control.owner);
  local_sensor_registry().push_back(control);
  lv_obj_remove_event_cb(control.owner, local_sensor_owner_deleted);
  lv_obj_add_event_cb(control.owner, local_sensor_owner_deleted, LV_EVENT_DELETE, nullptr);

#ifdef USE_SENSOR
  if (!is_text) {
    for (auto *esp_sensor : esphome::App.get_sensors()) {
      char object_id[128];
      if (std::string(esp_sensor->get_object_id_to(object_id).c_str()) != control.key) continue;
      if (!local_sensor_callback_registered(control.key, false)) {
        const std::string key = control.key;
        esp_sensor->add_on_state_callback([key](float value) {
          local_sensor_apply_value(key, value);
        });
      }
      local_sensor_render_numeric(control.sensor_lbl, control.precision, esp_sensor->state);
      break;
    }
  }
#endif
#ifdef USE_TEXT_SENSOR
  if (is_text) {
    for (auto *esp_text_sensor : esphome::App.get_text_sensors()) {
      char object_id[128];
      if (std::string(esp_text_sensor->get_object_id_to(object_id).c_str()) != control.key) continue;
      if (!local_sensor_callback_registered(control.key, true)) {
        const std::string key = control.key;
        esp_text_sensor->add_on_state_callback([key](std::string value) {
          local_sensor_apply_text(key, value);
        });
      }
      if (!esp_text_sensor->state.empty() && control.text_lbl) {
        set_wrapped_button_label_text(control.text_lbl, esp_text_sensor->state);
      }
      break;
    }
  }
#endif
}

inline bool sensor_driver_bind_data(
    BtnSlot &slot, const ParsedCfg &config, const Context &context,
    const CardPalette &palette, int col_span = 1) {
  if (!sensor_driver_matches(context)) return false;

  if (sensor_driver_is_local(config, context)) {
    if (!config.entity.empty()) sensor_driver_register_local_value(slot, config);
    return true;
  }
  const bool text = is_text_sensor_card(config);
  if (!config.sensor.empty()) {
    auto colors = sensor_color_rules(config.options);
    const bool conditional = !colors.rules.empty();
    const bool active = !conditional && sensor_active_color_enabled(config);
    const bool independent = config.precision == "icon" || config.precision == "time" ||
      (!colors.entity.empty() && colors.entity != config.sensor);
    uint32_t background = palette.custom_background ? palette.surface_sensor_val : UINT32_MAX;
    if (conditional && colors.fallback) {
      const bool theme = *colors.fallback == UINT32_MAX;
      background = theme ? UINT32_MAX : current_grid_correct_color(*colors.fallback);
      apply_sensor_background(slot.btn,
        theme ? current_grid_sensor_surface_color() : background, !theme);
    }

    if (config.precision == "icon") {
      subscribe_sensor_icon_state(slot.btn, slot.icon_lbl, config, active);
    } else if (config.precision == "time") {
      TimeSensorCtx *time = slot.config == nullptr
        ? grid_delete_with_owner(slot.btn, new TimeSensorCtx())
        : grid_track_runtime_allocation(slot.btn, new TimeSensorCtx());
      time->sensor_lbl = slot.sensor_lbl;
      time->unit_lbl = slot.unit_lbl;
      subscribe_time_sensor_value(
        time, config.sensor,
        cfg_option_value(config.options, SENSOR_TIME_UNIT_OPTION),
        col_span > 1 ? 2 : 1);
    } else {
      auto displayed_rules = independent ? std::vector<SensorColorRule>() : std::move(colors.rules);
      if (text) {
        const bool large_text = sensor_large_text_enabled(config);
        subscribe_sensor_text_card_value(large_text ? slot.sensor_lbl : slot.text_lbl, config, slot.btn, active,
          palette.on_val, true, background, std::move(displayed_rules), !large_text);
      } else {
        subscribe_sensor_value(slot.sensor_lbl, config.sensor, parse_precision(config.precision),
          slot.unit_lbl, config.unit, slot.btn, active, palette.on_val, true, background,
          std::move(displayed_rules));
      }
    }
    if (independent && conditional) {
      if (colors.entity.empty()) colors.entity = config.sensor;
      subscribe_sensor_color_rules(slot.btn, std::move(colors), background);
    }
    if (!text && config.label.empty()) subscribe_friendly_name(slot.text_lbl, config.sensor);
  }
  return true;
}

}  // namespace espcontrol::cards
