#pragma once

#include "lvgl_object_flags.h"
#include "screensaver_pin.h"
#include "screen_lock_state.h"
#include "pin_keypad.h"

struct ScreensaverPinUi {
  lv_obj_t *overlay{nullptr};
  lv_obj_t *label{nullptr};
  lv_coord_t screen_w{0};
  lv_coord_t screen_h{0};
  std::string entry;
  bool touch_blocked{false};
};
inline ScreensaverPinUi &screensaver_pin_ui() {
  static ScreensaverPinUi ui;
  return ui;
}
inline void screensaver_pin_hide() {
  auto &ui = screensaver_pin_ui();
  if (ui.overlay) lv_obj_del(ui.overlay);
  ui = {};
}
inline void screensaver_pin_update_entry_label() {
  auto &ui = screensaver_pin_ui();
  std::string masked;
  for (size_t i = 0; i < ui.entry.size(); ++i) masked += "\u2022";
  lv_label_set_display_text(ui.label, ui.entry.empty() ? espcontrol_i18n("Enter Pin") : masked.c_str());
}
inline std::function<void()> &return_screen_lock_view() {
  static std::function<void()> action;
  return action;
}
inline void screensaver_pin_restore_previous_view(espcontrol::DisplayModeController &controller,
                                                 const espcontrol::DisplayTransition &view) {
  using espcontrol::DisplayRequestSource;
  controller.clear(DisplayRequestSource::USER_WAKE);
  const auto source = view.winning_source;
  // Schedule and boot requests are rebuilt from live state by reconciliation.
  if (source && source != DisplayRequestSource::SCREEN_SCHEDULE &&
      source != DisplayRequestSource::BOOT_GUARD) {
    controller.request(*source, view.target_mode);
  }
}
inline void screensaver_pin_key_cb(lv_event_t *event) {
  auto &ui = screensaver_pin_ui();
  const char *key = static_cast<const char *>(lv_event_get_user_data(event));
  if (!key || !ui.label || ui.touch_blocked) return;
  if (std::strcmp(key, "submit") == 0) {
    if (espcontrol::screensaver_pin().submit(ui.entry)) {
      screen_lock_apply();
      // Defer deletion until LVGL has finished dispatching this click.
      lv_async_call([](void *) {
        if (!espcontrol::screensaver_pin().locked()) screensaver_pin_hide();
      }, nullptr);
      return;
    }
    ui.entry.clear();
    lv_label_set_display_text(ui.label, espcontrol_i18n("Incorrect PIN"));
    return;
  }
  if (std::strcmp(key, "back") == 0) {
    if (ui.entry.empty()) {
      if (!espcontrol::screensaver_pin().dismiss_keypad()) return;
      // Leave the keypad in place until LVGL finishes dispatching this click.
      lv_async_call([](void *) {
        auto &pin = espcontrol::screensaver_pin();
        if (!pin.locked() || pin.keypad_requested()) return;
        if (return_screen_lock_view()) return_screen_lock_view()();
        else if (show_screen_lock_pin()) show_screen_lock_pin()();
      }, nullptr);
      return;
    }
    ui.entry.clear();
  } else if (ui.entry.size() < 16 && key[0] >= '0' && key[0] <= '9') {
    ui.entry += key[0];
  }
  screensaver_pin_update_entry_label();
}
inline void screensaver_pin_guard_cb(lv_event_t *) {
  if (screensaver_pin_ui().touch_blocked) return;
  espcontrol::screensaver_pin().request_keypad();
  // Consume the whole gesture before replacing the guard with keys, so this
  // first touch cannot also become a digit or activate an underlying control.
  lv_async_call([](void *) {
    if (show_screen_lock_pin()) show_screen_lock_pin()();
  }, nullptr);
}
inline void screensaver_pin_refresh(bool active, const lv_font_t *label_font,
                                    const lv_font_t *key_font, const lv_font_t *icon_font,
                                    bool touch_blocked) {
  if (active) espcontrol::screensaver_pin().wake();
  screen_lock_apply();
  if (!active || !espcontrol::screensaver_pin().locked()) {
    screensaver_pin_hide();
    return;
  }
  auto &ui = screensaver_pin_ui();
  // The tap that woke a dark screen must finish before it can enter a digit.
  ui.touch_blocked = touch_blocked;
  const bool keypad_requested = espcontrol::screensaver_pin().keypad_requested();
  auto *display = lv_disp_get_default();
  const lv_coord_t screen_w = display ? lv_disp_get_hor_res(display) : 480;
  const lv_coord_t screen_h = display ? lv_disp_get_ver_res(display) : 480;
  if (ui.overlay && (ui.label != nullptr) == keypad_requested &&
      ui.screen_w == screen_w && ui.screen_h == screen_h) return;
  std::string entry = ui.label && keypad_requested ? ui.entry : "";
  if (ui.overlay) screensaver_pin_hide();
  ui.entry = std::move(entry);
  ui.screen_w = screen_w;
  ui.screen_h = screen_h;
  ui.touch_blocked = touch_blocked;
  // The system layer is above clock, artwork, status icons, and all control
  // modals. Its full-screen clickable surface consumes every underlying touch.
  // The overlay stays above the active page when navigation changes it.
  ui.overlay = lv_obj_create(lv_layer_sys());
  control_modal_style_overlay(ui.overlay);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(ui.overlay, true);
  if (!keypad_requested) {
    lv_obj_add_event_cb(ui.overlay, screensaver_pin_guard_cb, LV_EVENT_RELEASED, nullptr);
    return;
  }
  const auto layout = control_modal_calc_layout(100);
  auto *panel = lv_obj_create(ui.overlay);
  control_modal_style_panel(panel, control_modal_card_radius(nullptr));
  control_modal_apply_panel_layout(ui.overlay, panel, layout, 0);
  ui.label = pin_keypad_create(panel, layout, label_font, key_font, icon_font,
                              100, screensaver_pin_key_cb, espcontrol::screensaver_pin().randomize_keypad(), true,
                              layout.inset);
  screensaver_pin_update_entry_label();
}
