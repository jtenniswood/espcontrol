#pragma once

#include "lvgl_object_flags.h"

// Shared main-grid/subpage lifecycle. The grid releases tracked allocations
// before rebinding; WasteCardCtx releases its subscriptions and popup.
template<typename T>
inline T *grid_track_runtime_allocation(lv_obj_t *owner, T *ptr);

namespace espcontrol::cards {
inline bool waste_driver_matches(const Context &context) {
  return context.runtime.driver == card_runtime::CardDriverId::WASTE_COLLECTION;
}

inline bool waste_driver_setup_visual(
    BtnSlot &slot, const ParsedCfg &config, const Context &context) {
  if (!waste_driver_matches(context)) return false;
  lv_obj_set_user_data(slot.btn, nullptr);
  const char *icon = config.icon.empty() || config.icon == "Auto"
    ? "Trash Can" : config.icon.c_str();
  lv_label_set_display_text(slot.icon_lbl, find_icon(icon));
  lv_label_set_display_text(slot.text_lbl, "--");
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.sensor_container, true);
  apply_push_button_transition(slot.btn);
  return true;
}

inline bool waste_driver_bind_data(
    BtnSlot &slot, const ParsedCfg &config, const Context &context,
    const CardPalette &palette, const DisplayProfile &display) {
  if (!waste_driver_matches(context)) return false;
  lv_obj_set_user_data(slot.btn, nullptr);
  if (config.entity.compare(0, 7, "sensor.") != 0) return true;
  auto *waste = grid_track_runtime_allocation(slot.btn, new WasteCardCtx());
  waste->entity_id = config.entity;
  waste->btn = slot.btn;
  waste->label_lbl = slot.text_lbl;
  waste->label_font = lv_obj_get_style_text_font(slot.text_lbl, LV_PART_MAIN);
  waste->icon_font = lv_obj_get_style_text_font(slot.icon_lbl, LV_PART_MAIN);
  waste->display = display;
  waste->width_compensation_percent = display_main_width_percent(display);
  waste->accent_color = palette.has_on
    ? palette.on_val : display_correct_color(DEFAULT_ACCENT_COLOR, display);
  lv_obj_set_user_data(slot.btn, waste);
  subscribe_waste_card(waste);
  return true;
}

inline bool waste_driver_bind_subpage(
    BtnSlot &slot, const ParsedCfg &config, const Context &context,
    const CardPalette &palette, const DisplayProfile &display) {
  if (!waste_driver_bind_data(slot, config, context, palette, display)) return false;
  auto *waste = static_cast<WasteCardCtx *>(lv_obj_get_user_data(slot.btn));
  if (waste) {
    bind_navigation_button_action(slot.btn, [](lv_event_t *event) {
      waste_open_modal(static_cast<WasteCardCtx *>(lv_event_get_user_data(event)));
    }, waste);
  }
  return true;
}

inline bool waste_driver_handle_main_click(
    const Context &context, const ParsedCfg &, lv_obj_t *button) {
  if (!waste_driver_matches(context)) return false;
  if (button) waste_open_modal(static_cast<WasteCardCtx *>(lv_obj_get_user_data(button)));
  return true;
}

}  // namespace espcontrol::cards
