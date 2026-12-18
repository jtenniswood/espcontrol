#pragma once

#include "lvgl_object_flags.h"

#include <memory>
#include "button_grid_weather_reading.h"
#include "wind_direction.h"

inline void weather_wind_layout(BtnSlot &slot, const DisplayProfile &display) {
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.icon_lbl, false);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.sensor_container, false);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.unit_lbl, true);
  weather_reading_layout(slot, display);
}

inline void subscribe_weather_wind(BtnSlot &slot, const std::string &entity,
                                   const std::string &speed_sensor = "", bool sensors = false,
                                   bool reverse_arrow = false) {
  struct WindState {
    lv_obj_t *icon, *label, *speed;
    uint32_t generation;
    int direction = -1;
    std::string value = "--", unit;
    bool available = true, reverse_arrow = false;
    void render() const {
      if (generation != ha_subscription_generation() || !lv_obj_is_valid(icon) ||
          !lv_obj_is_valid(label) || !lv_obj_is_valid(speed)) return;
      const int point = available ? direction : -1;
      lv_label_set_display_text(icon, find_icon(espcontrol::wind::icon(espcontrol::wind::arrow_direction(point, reverse_arrow))));
      lv_label_set_display_text(label, espcontrol_i18n(espcontrol::wind::label(point)));
      const std::string text = available && value != "--"
        ? value + (unit.empty() ? "" : " " + unit) : "--";
      lv_label_set_display_text(speed, text.c_str());
      notify_dashboard_content_changed();
    }
  };
  auto state = std::make_shared<WindState>();
  state->reverse_arrow = reverse_arrow;
  state->icon = slot.icon_lbl;
  state->label = slot.text_lbl;
  state->speed = slot.sensor_lbl;
  state->generation = ha_subscription_generation();
  state->render();
  if (sensors) {
    if (!entity.empty()) ha_subscribe_state(entity, [state](esphome::StringRef value) {
      state->direction = espcontrol::wind::direction(string_ref_limited(value, HA_SHORT_STATE_MAX_LEN));
      state->render();
    });
    if (!speed_sensor.empty()) {
      ha_subscribe_state(speed_sensor, [state](esphome::StringRef value) {
        state->value = espcontrol::wind::speed(string_ref_limited(value, HA_SHORT_STATE_MAX_LEN));
        state->render();
      });
      ha_subscribe_attribute(speed_sensor, "unit_of_measurement", [state](esphome::StringRef value) {
        state->unit = string_ref_limited(value, HA_SHORT_STATE_MAX_LEN);
        if (state->unit == "unknown" || state->unit == "unavailable") state->unit.clear();
        state->render();
      });
    }
    return;
  }
  if (entity.empty()) return;
  ha_subscribe_state(entity, [state](esphome::StringRef value) {
    const std::string text = string_ref_limited(value, HA_SHORT_STATE_MAX_LEN);
    state->available = !text.empty() && text != "unknown" && text != "unavailable";
    state->render();
  });
  ha_subscribe_attribute(entity, "wind_bearing", [state](esphome::StringRef value) {
    state->direction = espcontrol::wind::direction(string_ref_limited(value, HA_SHORT_STATE_MAX_LEN));
    state->render();
  });
  ha_subscribe_attribute(entity, "wind_speed", [state](esphome::StringRef value) {
    state->value = espcontrol::wind::speed(string_ref_limited(value, HA_SHORT_STATE_MAX_LEN));
    state->render();
  });
  ha_subscribe_attribute(entity, "wind_speed_unit", [state](esphome::StringRef value) {
    state->unit = string_ref_limited(value, HA_SHORT_STATE_MAX_LEN);
    if (state->unit == "unknown" || state->unit == "unavailable") state->unit.clear();
    state->render();
  });
}
