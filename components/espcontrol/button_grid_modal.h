#pragma once

#include "lvgl_object_flags.h"
#include "modal_page_cover.h"

// Internal implementation detail for button_grid.h. Include button_grid.h from device YAML.

// Shared control modal helpers.

#include "control_modal_service.h"
#include "espcontrol_app_core.h"

constexpr lv_coord_t CONTROL_MODAL_REFERENCE_SIDE_PX = DISPLAY_MODAL_REFERENCE_SIDE_PX;
constexpr lv_coord_t CONTROL_MODAL_ARC_STROKE_REF_PX = DISPLAY_MODAL_ARC_STROKE_REF_PX;
constexpr lv_coord_t CONTROL_MODAL_BACK_BUTTON_REF_PX = DISPLAY_MODAL_BACK_BUTTON_REF_PX;
constexpr lv_coord_t CONTROL_MODAL_BUTTON_REF_PX = DISPLAY_MODAL_BUTTON_REF_PX;
constexpr lv_coord_t CONTROL_MODAL_INSET_REF_PX = DISPLAY_MODAL_INSET_REF_PX;
constexpr lv_coord_t CONTROL_MODAL_CONTROLS_GAP_REF_PX = DISPLAY_MODAL_CONTROLS_GAP_REF_PX;
constexpr lv_coord_t CONTROL_MODAL_CONTROLS_DOWN_REF_PX = DISPLAY_MODAL_CONTROLS_DOWN_REF_PX;
constexpr lv_coord_t CONTROL_MODAL_TITLE_GAP_REF_PX = DISPLAY_MODAL_TITLE_GAP_REF_PX;

enum class ControlModalPresentation {
  ARC_CONTROL,
  TABBED_CONTROL,
  LIST,
  CONFIRMATION,
  STATUS,
  KEYPAD,
  IMAGE,
};

enum class ControlModalChrome {
  BACK,
  CLOSE,
};

struct ControlModalDefinition {
  ControlModalPresentation presentation = ControlModalPresentation::LIST;
  ControlModalChrome chrome = ControlModalChrome::BACK;
  ControlModalDismissPolicy dismiss_policy = ControlModalDismissPolicy::DISMISS;
};

inline ControlModalDefinition control_modal_definition(ControlModalKind kind) {
  switch (kind) {
    case ControlModalKind::MEDIA_VOLUME:
      return {ControlModalPresentation::ARC_CONTROL, ControlModalChrome::BACK,
              ControlModalDismissPolicy::DISMISS};
    case ControlModalKind::CLIMATE:
    case ControlModalKind::FAN_CONTROL:
    case ControlModalKind::COVER_CONTROL:
    case ControlModalKind::LIGHT_CONTROL:
    case ControlModalKind::MEDIA_CONTROL:
      return {ControlModalPresentation::TABBED_CONTROL, ControlModalChrome::BACK,
              ControlModalDismissPolicy::DISMISS};
    case ControlModalKind::SWITCH_CONFIRMATION:
      return {ControlModalPresentation::CONFIRMATION, ControlModalChrome::CLOSE,
              ControlModalDismissPolicy::DISMISS};
    case ControlModalKind::OPTION_SELECT:
    case ControlModalKind::FAN_PRESET:
      return {ControlModalPresentation::LIST, ControlModalChrome::CLOSE,
              ControlModalDismissPolicy::DISMISS};
    case ControlModalKind::WEATHER_FORECAST:
    case ControlModalKind::NETWORK_STATUS:
      return {ControlModalPresentation::STATUS, ControlModalChrome::CLOSE,
              ControlModalDismissPolicy::DISMISS};
    case ControlModalKind::ALARM_PIN:
      return {ControlModalPresentation::KEYPAD, ControlModalChrome::BACK,
              ControlModalDismissPolicy::DISMISS};
    case ControlModalKind::ALARM_CONTROL:
      return {ControlModalPresentation::TABBED_CONTROL, ControlModalChrome::BACK,
              ControlModalDismissPolicy::PRESERVE_DURING_DISPLAY_TAKEOVER};
    case ControlModalKind::IMAGE_CARD:
      return {ControlModalPresentation::IMAGE, ControlModalChrome::BACK,
              ControlModalDismissPolicy::DISMISS};
    case ControlModalKind::WIFI_QR:
      return {ControlModalPresentation::TABBED_CONTROL, ControlModalChrome::BACK,
              ControlModalDismissPolicy::DISMISS};
    case ControlModalKind::NONE:
      return {};
  }
  return {};
}

using ControlModalActive = ControlModalActiveState<lv_obj_t>;
using ControlModalNestedActive = ControlModalNestedActiveState<lv_obj_t>;
using ButtonGridModalService = ControlModalStateService<lv_obj_t>;

inline ButtonGridModalService &control_modal_service() {
  if (auto *core = espcontrol::active_espcontrol_app_core()) {
    return core->modal_state_service<ButtonGridModalService>();
  }
  // A component can request modal cleanup while ESPHome is still bringing the
  // application core online.  Treat that transition as an empty modal state;
  // aborting here turns a harmless startup callback into a boot loop.
  static ButtonGridModalService service;
  return service;
}

inline ControlModalActive &control_modal_active() {
  return control_modal_service().active();
}

inline void control_modal_reset_active() {
  control_modal_service().reset_active();
  set_clock_bar_modal_label("");
}

inline void control_modal_clear_active(ControlModalKind kind) {
  if (control_modal_active().kind == kind) control_modal_reset_active();
}

inline void control_modal_delete_overlay(ControlModalKind kind, lv_obj_t *&overlay) {
  lv_obj_t *deleted = overlay;
  overlay = nullptr;
  if (deleted) lv_obj_del(deleted);
  control_modal_clear_active(kind);
}

inline void control_modal_set_active(ControlModalKind kind, lv_obj_t *overlay,
                                     ControlModalCloseCallback close_callback,
                                     ControlModalDismissPolicy dismiss_policy) {
  control_modal_service().set_active(kind, overlay, close_callback, dismiss_policy);
}

inline bool control_modal_close_guard_active(const ControlModalActive &active) {
  return active.close_guard_until_ms != 0 &&
         (int32_t)(lv_tick_get() - active.close_guard_until_ms) < 0;
}

inline void control_modal_block_close_for(uint32_t delay_ms) {
  control_modal_service().block_close_for(lv_tick_get(), delay_ms);
}

inline void control_modal_close_active_internal(bool honor_close_guard) {
  ControlModalKind closing_kind = ControlModalKind::NONE;
  ControlModalCloseCallback close_callback = nullptr;
  if (!control_modal_service().begin_active_close(
          lv_tick_get(), honor_close_guard, &closing_kind, &close_callback)) {
    return;
  }
  if (close_callback) close_callback();
  if (control_modal_active().kind == closing_kind) control_modal_reset_active();
}

inline void control_modal_close_active() {
  control_modal_close_active_internal(true);
}

inline void control_modal_force_close_active() {
  control_modal_close_active_internal(false);
}

inline void control_modal_close_for_display_takeover(bool preserve_policy_active) {
  const ControlModalActive &active = control_modal_active();
  if (active.kind == ControlModalKind::NONE ||
      (active.dismiss_policy == ControlModalDismissPolicy::PRESERVE_DURING_DISPLAY_TAKEOVER &&
       preserve_policy_active)) {
    return;
  }
  control_modal_force_close_active();
}

struct ControlModalGridMetrics {
  lv_obj_t *page = nullptr;
  lv_obj_t *first_card = nullptr;
  int cols = 3;
  int rows = 3;
};

inline ControlModalGridMetrics &control_modal_grid_metrics() {
  static ControlModalGridMetrics metrics;
  return metrics;
}

using MediaHomeGridMetrics = ControlModalGridMetrics;

inline MediaHomeGridMetrics &media_home_grid_metrics() {
  return control_modal_grid_metrics();
}

inline void set_control_modal_grid_metrics(lv_obj_t *page, int cols, int rows,
                                           lv_obj_t *first_card = nullptr) {
  ControlModalGridMetrics &metrics = control_modal_grid_metrics();
  metrics.page = page;
  metrics.first_card = first_card;
  metrics.cols = cols > 0 ? cols : 3;
  metrics.rows = rows > 0 ? rows : 3;
}

inline void set_media_home_grid_metrics(lv_obj_t *page, int cols, int rows,
                                        lv_obj_t *first_card = nullptr) {
  set_control_modal_grid_metrics(page, cols, rows, first_card);
}

struct ControlModalLayout {
  lv_coord_t sw = 480;
  lv_coord_t sh = 480;
  lv_coord_t short_side = 480;
  lv_coord_t panel_x = 4;
  lv_coord_t panel_y = 0;
  lv_coord_t panel_w = 472;
  lv_coord_t panel_h = 480;
  lv_coord_t inset = CONTROL_MODAL_INSET_REF_PX;
  lv_coord_t back_inset_x = CONTROL_MODAL_INSET_REF_PX;
  lv_coord_t back_inset_y = CONTROL_MODAL_INSET_REF_PX;
  lv_coord_t back_size = CONTROL_MODAL_BACK_BUTTON_REF_PX;
  lv_coord_t btn_size = CONTROL_MODAL_BUTTON_REF_PX;
  lv_coord_t arc_stroke = CONTROL_MODAL_ARC_STROKE_REF_PX;
  lv_coord_t controls_gap = CONTROL_MODAL_CONTROLS_GAP_REF_PX;
  lv_coord_t arc_size = 320;
  lv_coord_t arc_center_x = 0;
  lv_coord_t arc_center_y = 0;
  lv_coord_t value_center_y = 0;
  lv_coord_t title_gap = CONTROL_MODAL_TITLE_GAP_REF_PX;
  lv_coord_t controls_center_y = 0;
  DisplayModalProfile profile;
};

struct ControlModalTabLayout {
  int tab_count = 1;
  bool show_tab_bar = false;
  lv_coord_t tab_size = 48;
  lv_coord_t selected_tab_size = 54;
  lv_coord_t tab_frame_pad = 9;
  lv_coord_t tab_gap = 12;
  lv_coord_t tabs_total_w = 48;
  lv_coord_t tab_frame_w = 66;
  lv_coord_t tab_frame_h = 66;
  lv_coord_t tab_safe_left = 0;
  lv_coord_t centered_left = 0;
  lv_coord_t row_left = 0;
  lv_coord_t content_gap = 16;
};

struct ControlModalShell {
  lv_obj_t *overlay = nullptr;
  lv_obj_t *panel = nullptr;
  lv_obj_t *close_btn = nullptr;
  ControlModalLayout layout;
  lv_coord_t content_w = 0;
};

struct ControlModalNestedShell {
  lv_obj_t *overlay = nullptr;
  lv_obj_t *panel = nullptr;
};

// Only the shared shell chrome is owned here. Modal-specific controls keep
// their own state/accent colors and can register a separate refresh adapter.
// Select lists own up to 64 rows; fan/climate controls need up to 52/51
// simultaneous targets, including hidden tabs. Keep allocation bounded.
constexpr uint8_t CONTROL_MODAL_THEME_PRESSED_CAPACITY = 64;

struct ControlModalThemeTargets {
  lv_obj_t *overlay = nullptr;
  lv_obj_t *panel = nullptr;
  lv_obj_t *close_button = nullptr;
  bool nested = false;
  bool content_owned = false;
  lv_obj_t *theme_tabs[10]{};
  uint8_t theme_tab_count = 0;
  lv_obj_t *theme_pressed[CONTROL_MODAL_THEME_PRESSED_CAPACITY]{};
  uint8_t theme_pressed_count = 0;
  lv_obj_t *theme_disabled[8]{};
  uint8_t theme_disabled_count = 0;
};

inline ControlModalThemeTargets (&control_modal_theme_targets())[2] {
  static ControlModalThemeTargets targets[2]{};
  return targets;
}

inline ControlModalThemeTargets *control_modal_theme_owner(lv_obj_t *obj) {
  if (!obj) return nullptr;
  for (auto &targets : control_modal_theme_targets()) {
    if (!targets.panel || targets.content_owned) continue;
    for (lv_obj_t *parent = obj; parent; parent = lv_obj_get_parent(parent))
      if (parent == targets.panel) return &targets;
  }
  return nullptr;
}

inline void control_modal_theme_child_deleted(lv_event_t *event) {
  lv_obj_t *obj = static_cast<lv_obj_t *>(lv_event_get_target(event));
  for (auto &targets : control_modal_theme_targets()) {
    for (uint8_t i = 0; i < targets.theme_tab_count;) {
      if (targets.theme_tabs[i] != obj) { ++i; continue; }
      for (uint8_t j = i + 1; j < targets.theme_tab_count; ++j)
        targets.theme_tabs[j - 1] = targets.theme_tabs[j];
      targets.theme_tabs[--targets.theme_tab_count] = nullptr;
    }
    for (uint8_t i = 0; i < targets.theme_pressed_count;) {
      if (targets.theme_pressed[i] != obj) { ++i; continue; }
      for (uint8_t j = i + 1; j < targets.theme_pressed_count; ++j)
        targets.theme_pressed[j - 1] = targets.theme_pressed[j];
      targets.theme_pressed[--targets.theme_pressed_count] = nullptr;
    }
    for (uint8_t i = 0; i < targets.theme_disabled_count;) {
      if (targets.theme_disabled[i] != obj) { ++i; continue; }
      for (uint8_t j = i + 1; j < targets.theme_disabled_count; ++j)
        targets.theme_disabled[j - 1] = targets.theme_disabled[j];
      targets.theme_disabled[--targets.theme_disabled_count] = nullptr;
    }
  }
}

inline void control_modal_track_theme_tab(lv_obj_t *tab) {
  auto *targets = control_modal_theme_owner(tab);
  if (!targets) return;
  for (uint8_t i = 0; i < targets->theme_tab_count; ++i)
    if (targets->theme_tabs[i] == tab) return;
  if (targets->theme_tab_count < 10) {
    bool tracked = false;
    for (uint8_t i = 0; i < targets->theme_pressed_count; ++i)
      if (targets->theme_pressed[i] == tab) tracked = true;
    for (uint8_t i = 0; i < targets->theme_disabled_count; ++i)
      if (targets->theme_disabled[i] == tab) tracked = true;
    if (!tracked) lv_obj_add_event_cb(tab, control_modal_theme_child_deleted, LV_EVENT_DELETE, nullptr);
    targets->theme_tabs[targets->theme_tab_count++] = tab;
  } else {
    ESP_LOGW("theme", "Modal tab targets full (10); control will not follow theme changes");
  }
}

inline void control_modal_track_theme_pressed(lv_obj_t *button) {
  auto *targets = control_modal_theme_owner(button);
  if (!targets) return;
  for (uint8_t i = 0; i < targets->theme_pressed_count; ++i)
    if (targets->theme_pressed[i] == button) return;
  if (targets->theme_pressed_count < CONTROL_MODAL_THEME_PRESSED_CAPACITY) {
    bool tracked = false;
    for (uint8_t i = 0; i < targets->theme_tab_count; ++i)
      if (targets->theme_tabs[i] == button) tracked = true;
    for (uint8_t i = 0; i < targets->theme_disabled_count; ++i)
      if (targets->theme_disabled[i] == button) tracked = true;
    if (!tracked) lv_obj_add_event_cb(button, control_modal_theme_child_deleted, LV_EVENT_DELETE, nullptr);
    targets->theme_pressed[targets->theme_pressed_count++] = button;
  } else {
    ESP_LOGW("theme", "Modal pressed targets full (%u); control will not follow theme changes",
             static_cast<unsigned>(CONTROL_MODAL_THEME_PRESSED_CAPACITY));
  }
}

inline void control_modal_track_theme_disabled(lv_obj_t *button) {
  auto *targets = control_modal_theme_owner(button);
  if (!targets) return;
  for (uint8_t i = 0; i < targets->theme_disabled_count; ++i)
    if (targets->theme_disabled[i] == button) return;
  if (targets->theme_disabled_count < 8) {
    bool tracked = false;
    for (uint8_t i = 0; i < targets->theme_tab_count; ++i)
      if (targets->theme_tabs[i] == button) tracked = true;
    for (uint8_t i = 0; i < targets->theme_pressed_count; ++i)
      if (targets->theme_pressed[i] == button) tracked = true;
    if (!tracked) lv_obj_add_event_cb(button, control_modal_theme_child_deleted, LV_EVENT_DELETE, nullptr);
    targets->theme_disabled[targets->theme_disabled_count++] = button;
  } else {
    ESP_LOGW("theme", "Modal disabled targets full (8); control will not follow theme changes");
  }
}

inline void control_modal_apply_readable_content_foreground(lv_obj_t *obj,
                                                             uint32_t color) {
  if (!obj) return;
  if (lv_obj_check_type(obj, &lv_label_class))
    lv_obj_set_style_text_color(obj, lv_color_hex(color), LV_PART_MAIN);
  const uint32_t child_count = lv_obj_get_child_cnt(obj);
  for (uint32_t i = 0; i < child_count; ++i)
    control_modal_apply_readable_content_foreground(lv_obj_get_child(obj, i), color);
}

inline void control_modal_apply_theme(void *context, const ThemePalette &theme) {
  const auto &targets = *static_cast<ControlModalThemeTargets *>(context);
  if (targets.nested && targets.overlay) {
    lv_obj_set_style_bg_color(targets.overlay, lv_color_hex(theme.overlay), LV_PART_MAIN);
  }
  if (targets.panel) {
    lv_obj_set_style_bg_color(targets.panel,
                              lv_color_hex(theme_display_color(theme.surface_secondary)),
                              LV_PART_MAIN);
  }
  if (targets.close_button) {
    theme_restyle_pressed_fill(targets.close_button, theme);
    lv_obj_t *label = lv_obj_get_child(targets.close_button, 0);
    if (label) lv_obj_set_style_text_color(label, lv_color_hex(theme.text_primary), LV_PART_MAIN);
  }
  if (!targets.content_owned && targets.panel)
    theme_restyle_tree(targets.panel, theme_refresh_previous(), theme);
  if (!targets.content_owned) {
    for (uint8_t i = 0; i < targets.theme_tab_count; ++i)
      theme_restyle_tab(targets.theme_tabs[i], theme);
    for (uint8_t i = 0; i < targets.theme_pressed_count; ++i) {
      lv_obj_t *button = targets.theme_pressed[i];
      theme_restyle_pressed_fill(button, theme);
      if (button && espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_USER_1>(button) &&
          !espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_USER_3>(button)) {
        const lv_color32_t button_color = lv_color_to_32(
            lv_obj_get_style_bg_color(button, LV_PART_MAIN), LV_OPA_COVER);
        const uint32_t button_rgb = (static_cast<uint32_t>(button_color.red) << 16) |
                                    (static_cast<uint32_t>(button_color.green) << 8) |
                                    button_color.blue;
        control_modal_apply_readable_content_foreground(
            button, readable_text_color_for_bg(button_rgb));
      }
    }
    for (uint8_t i = 0; i < targets.theme_disabled_count; ++i)
      theme_restyle_disabled_step(targets.theme_disabled[i], theme);
  }
}

inline void control_modal_register_theme(const ControlModalThemeTargets &targets) {
  auto &stored = control_modal_theme_targets()[targets.nested ? 1 : 0];
  const bool new_owner = stored.overlay != targets.overlay;
  stored = targets;
  if (!stored.overlay) return;
  if (!register_theme_refresh(stored.overlay, control_modal_apply_theme, &stored))
    ESP_LOGW("theme", "Refresh registry full; modal will not follow theme changes");
  if (new_owner) {
    lv_obj_add_event_cb(stored.overlay, [](lv_event_t *event) {
      lv_obj_t *owner = static_cast<lv_obj_t *>(lv_event_get_target(event));
      unregister_theme_refresh(owner);
      for (auto &entry : control_modal_theme_targets())
        if (entry.overlay == owner) entry = {};
    }, LV_EVENT_DELETE, nullptr);
  }
  apply_current_theme();
}

struct ControlModalToastShell {
  lv_obj_t *box = nullptr;
};

inline ControlModalNestedActive &control_modal_nested_active() {
  return control_modal_service().nested_active();
}

inline void control_modal_reset_nested_menu() {
  control_modal_service().reset_nested_menu();
}

inline void control_modal_clear_nested_menu(lv_obj_t *overlay) {
  control_modal_service().clear_nested_menu(overlay);
}

inline void control_modal_delete_nested_overlay(lv_obj_t *&overlay) {
  lv_obj_t *deleted = overlay;
  overlay = nullptr;
  if (deleted) lv_obj_del(deleted);
  control_modal_clear_nested_menu(deleted);
}

inline void control_modal_close_nested_menu() {
  lv_obj_t *closing_overlay = nullptr;
  ControlModalCloseCallback close_callback = nullptr;
  if (!control_modal_service().begin_nested_close(&closing_overlay, &close_callback)) {
    return;
  }
  if (close_callback) close_callback();
  else if (closing_overlay) lv_obj_del(closing_overlay);
  if (control_modal_nested_active().overlay == closing_overlay) control_modal_reset_nested_menu();
}

inline lv_coord_t control_modal_scaled_px(lv_coord_t px, lv_coord_t short_side) {
  return display_modal_scaled_px(px, short_side);
}

inline bool control_modal_uses_compact_portrait_tuning(const ControlModalLayout &layout) {
  return display_modal_uses_family(
    layout.profile, DisplayModalLayoutFamily::COMPACT_PORTRAIT);
}

inline bool control_modal_uses_square_tuning(const ControlModalLayout &layout) {
  return display_modal_is_square_family(layout.profile);
}

inline bool control_modal_uses_compact_square_tuning(const ControlModalLayout &layout) {
  return display_modal_uses_family(
    layout.profile, DisplayModalLayoutFamily::COMPACT_SQUARE);
}

inline bool control_modal_uses_compact_control_tuning(const ControlModalLayout &layout) {
  return control_modal_uses_compact_square_tuning(layout) ||
         control_modal_uses_compact_portrait_tuning(layout);
}

inline bool control_modal_uses_large_square_tuning(const ControlModalLayout &layout) {
  return display_modal_uses_family(
    layout.profile, DisplayModalLayoutFamily::LARGE_SQUARE);
}

inline bool control_modal_uses_large_landscape_tuning(const ControlModalLayout &layout) {
  return display_modal_uses_family(
    layout.profile, DisplayModalLayoutFamily::LARGE_LANDSCAPE);
}

inline bool control_modal_uses_wide_landscape_tuning(const ControlModalLayout &layout) {
  return display_modal_uses_family(
    layout.profile, DisplayModalLayoutFamily::WIDE_LANDSCAPE);
}

inline lv_coord_t control_modal_screen_width(lv_coord_t fallback = 480) {
  lv_disp_t *disp = lv_disp_get_default();
  return disp ? lv_disp_get_hor_res(disp) : fallback;
}

inline bool control_modal_current_uses_compact_portrait_tuning() {
  return display_modal_uses_family(
    display_active_modal_profile(), DisplayModalLayoutFamily::COMPACT_PORTRAIT);
}

inline bool control_modal_current_uses_compact_square_tuning() {
  return display_modal_uses_family(
    display_active_modal_profile(), DisplayModalLayoutFamily::COMPACT_SQUARE);
}

inline lv_coord_t control_modal_controls_down_px(const ControlModalLayout &layout) {
  return control_modal_scaled_px(CONTROL_MODAL_CONTROLS_DOWN_REF_PX, layout.short_side);
}

inline espcontrol::modal::FrameLayout control_modal_geometry_frame(
    const ControlModalLayout &layout) {
  espcontrol::modal::FrameLayout frame;
  frame.screen_width = layout.sw;
  frame.screen_height = layout.sh;
  frame.short_side = layout.short_side;
  frame.panel_x = layout.panel_x;
  frame.panel_y = layout.panel_y;
  frame.panel_width = layout.panel_w;
  frame.panel_height = layout.panel_h;
  frame.inset = layout.inset;
  frame.back_inset_x = layout.back_inset_x;
  frame.back_inset_y = layout.back_inset_y;
  frame.back_size = layout.back_size;
  frame.button_size = layout.btn_size;
  frame.arc_stroke = layout.arc_stroke;
  frame.controls_gap = layout.controls_gap;
  frame.arc_size = layout.arc_size;
  frame.arc_center_x = layout.arc_center_x;
  frame.arc_center_y = layout.arc_center_y;
  frame.value_center_y = layout.value_center_y;
  frame.title_gap = layout.title_gap;
  frame.controls_center_y = layout.controls_center_y;
  return frame;
}

inline lv_coord_t control_modal_shared_tab_content_gap(const ControlModalLayout &layout) {
  return espcontrol::modal::shared_tab_content_gap(
    layout.profile, control_modal_geometry_frame(layout));
}

inline ControlModalTabLayout control_modal_calc_tab_layout(
    const ControlModalLayout &layout, int tab_count, bool show_tab_bar,
    bool avoid_back_button = true) {
  ControlModalTabLayout tabs_layout;
  espcontrol::modal::TabRequest request;
  request.tab_count = tab_count;
  request.show_tab_bar = show_tab_bar;
  request.avoid_back_button = avoid_back_button;
  const espcontrol::modal::TabLayout planned = espcontrol::modal::calculate_tabs(
    layout.profile, control_modal_geometry_frame(layout), request);
  tabs_layout.tab_count = planned.tab_count;
  tabs_layout.show_tab_bar = planned.show_tab_bar;
  tabs_layout.tab_size = planned.tab_size;
  tabs_layout.selected_tab_size = planned.selected_tab_size;
  tabs_layout.tab_frame_pad = planned.frame_padding;
  tabs_layout.tab_gap = planned.tab_gap;
  tabs_layout.tabs_total_w = planned.tabs_total_width;
  tabs_layout.tab_frame_w = planned.frame_width;
  tabs_layout.tab_frame_h = planned.frame_height;
  tabs_layout.tab_safe_left = planned.safe_left;
  tabs_layout.centered_left = planned.centered_left;
  tabs_layout.row_left = planned.row_left;
  tabs_layout.content_gap = planned.content_gap;
  return tabs_layout;
}

inline espcontrol::modal::ContentLayout control_modal_calc_content_layout(
    const ControlModalLayout &layout,
    const ControlModalTabLayout &tabs_layout,
    bool show_tab_bar,
    lv_coord_t minimum_height = 0,
    lv_coord_t safe_top = 0) {
  espcontrol::modal::ContentRequest request;
  request.show_tab_bar = show_tab_bar;
  request.tab_frame_height = tabs_layout.tab_frame_h;
  request.tab_content_gap = tabs_layout.content_gap;
  request.top_without_tabs = layout.inset * 2;
  request.safe_top = safe_top;
  request.minimum_height = minimum_height;
  request.fallback_height = layout.panel_h / 2;
  return espcontrol::modal::calculate_content(control_modal_geometry_frame(layout), request);
}

inline void control_modal_apply_tab_row(lv_obj_t *tab_row,
                                        const ControlModalLayout &layout,
                                        const ControlModalTabLayout &tabs_layout,
                                        int width_compensation_percent) {
  if (!tab_row) return;
  if (tabs_layout.show_tab_bar) {
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(tab_row, false);
    lv_obj_set_size(tab_row, tabs_layout.tab_frame_w, tabs_layout.tab_frame_h);
    apply_width_compensation(tab_row, width_compensation_percent);
    lv_obj_set_style_radius(tab_row, tabs_layout.tab_frame_h / 2, LV_PART_MAIN);
    lv_obj_align(tab_row, LV_ALIGN_TOP_LEFT, tabs_layout.row_left, layout.inset + 2);
  } else {
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(tab_row, true);
  }
}

inline lv_obj_t *control_modal_create_tab_row(lv_obj_t *panel) {
  if (!panel) return nullptr;
  lv_obj_t *tab_row = lv_obj_create(panel);
  if (!tab_row) return nullptr;
  lv_obj_set_style_bg_color(tab_row, lv_color_hex(theme_display_color(current_theme().surface_primary)), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(tab_row, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(tab_row, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(tab_row, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(tab_row, 0, LV_PART_MAIN);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(tab_row, false);
  return tab_row;
}

inline void control_modal_center_tab_icon(lv_obj_t *label) {
  if (!label) return;
  lv_obj_update_layout(label);
  lv_obj_set_style_transform_pivot_x(label, lv_obj_get_width(label) / 2, LV_PART_MAIN);
  lv_obj_set_style_transform_pivot_y(label, lv_obj_get_height(label) / 2, LV_PART_MAIN);
  lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
}

inline uint16_t control_modal_tab_icon_zoom(const ControlModalLayout &layout) {
  return espcontrol::modal::tab_icon_zoom(layout.profile);
}

inline void control_modal_layout_tab_button(lv_obj_t *tab_btn,
                                            const ControlModalLayout &layout,
                                            const ControlModalTabLayout &tabs_layout,
                                            int index, bool active, bool position_only = false) {
  if (!tab_btn || !tabs_layout.show_tab_bar) return;
  lv_coord_t tab_btn_size = active ? tabs_layout.selected_tab_size : tabs_layout.tab_size;
  lv_obj_set_size(tab_btn, tab_btn_size, tab_btn_size);
  lv_obj_set_style_radius(tab_btn, tab_btn_size / 2, LV_PART_MAIN);
  lv_coord_t first_tab_x = (tabs_layout.tab_frame_w - tabs_layout.tabs_total_w) / 2;
  lv_coord_t tab_x = first_tab_x + index * (tabs_layout.tab_size + tabs_layout.tab_gap);
  lv_obj_align(tab_btn, LV_ALIGN_LEFT_MID, tab_x - (tab_btn_size - tabs_layout.tab_size) / 2, 0);
  if (position_only) return;
  lv_obj_t *label = lv_obj_get_child(tab_btn, 0);
  if (label) lv_obj_set_style_transform_zoom(label, control_modal_tab_icon_zoom(layout), LV_PART_MAIN);
  control_modal_center_tab_icon(label);
}

inline lv_coord_t control_modal_card_radius(lv_obj_t *btn) {
  if (btn) return lv_obj_get_style_radius(btn, LV_PART_MAIN);
  ControlModalGridMetrics &metrics = control_modal_grid_metrics();
  return metrics.first_card ? lv_obj_get_style_radius(metrics.first_card, LV_PART_MAIN) : 18;
}

inline lv_coord_t control_modal_home_card_width(lv_obj_t *btn,
                                                const ControlModalLayout &layout) {
  lv_coord_t width = 0;
  if (btn) {
    lv_obj_update_layout(btn);
    width = lv_obj_get_width(btn);
  }

  ControlModalGridMetrics &metrics = control_modal_grid_metrics();
  if (width <= 0 && metrics.first_card) {
    lv_obj_update_layout(metrics.first_card);
    width = lv_obj_get_width(metrics.first_card);
  }
  if (width <= 0 && metrics.page) {
    lv_obj_update_layout(metrics.page);
    lv_coord_t gap = lv_obj_get_style_pad_column(metrics.page, LV_PART_MAIN);
    width = (layout.panel_w - gap * (metrics.cols - 1)) / metrics.cols;
  }
  if (width <= 0) width = layout.panel_w - layout.inset * 3;

  lv_coord_t max_width = layout.panel_w - layout.inset * 3;
  if (max_width > 0 && width > max_width) width = max_width;
  if (width < 1) width = 1;
  return width;
}

inline ControlModalLayout control_modal_calc_layout(int width_compensation_percent,
                                                    bool allow_compact_portrait_tuning = true) {
  lv_disp_t *disp = lv_disp_get_default();
  espcontrol::modal::FrameRequest request;
  request.screen_width = disp ? lv_disp_get_hor_res(disp) : 480;
  request.screen_height = disp ? lv_disp_get_ver_res(disp) : 480;
  request.width_compensation_percent = width_compensation_percent;
  request.width_compensation_vertical = width_compensation_vertical_axis();
  request.allow_compact_portrait_tuning = allow_compact_portrait_tuning;
  ControlModalGridMetrics &metrics = control_modal_grid_metrics();
  if (metrics.page) {
    lv_obj_update_layout(metrics.page);
    request.panel_left = lv_obj_get_style_pad_left(metrics.page, LV_PART_MAIN);
    request.panel_top = lv_obj_get_style_pad_top(metrics.page, LV_PART_MAIN);
    request.panel_right = lv_obj_get_style_pad_right(metrics.page, LV_PART_MAIN);
    request.panel_bottom = lv_obj_get_style_pad_bottom(metrics.page, LV_PART_MAIN);
  }

  DisplayModalProfile profile = display_active_modal_profile();
  espcontrol::modal::FrameLayout frame = espcontrol::modal::calculate_frame(profile, request);
  ControlModalLayout layout;
  layout.sw = frame.screen_width;
  layout.sh = frame.screen_height;
  layout.short_side = frame.short_side;
  layout.panel_x = frame.panel_x;
  layout.panel_y = frame.panel_y;
  layout.panel_w = frame.panel_width;
  layout.panel_h = frame.panel_height;
  layout.inset = frame.inset;
  layout.back_inset_x = frame.back_inset_x;
  layout.back_inset_y = frame.back_inset_y;
  layout.back_size = frame.back_size;
  layout.btn_size = frame.button_size;
  layout.arc_stroke = frame.arc_stroke;
  layout.controls_gap = frame.controls_gap;
  layout.arc_size = frame.arc_size;
  layout.arc_center_x = frame.arc_center_x;
  layout.arc_center_y = frame.arc_center_y;
  layout.value_center_y = frame.value_center_y;
  layout.title_gap = frame.title_gap;
  layout.controls_center_y = frame.controls_center_y;
  layout.profile = profile;
  return layout;
}

inline bool control_modal_uses_panel_bounds(ControlModalKind kind) {
#ifdef USE_ESPCONTROL_CLIMATE_MODAL_PANEL_BOUNDS
  return kind == ControlModalKind::CLIMATE;
#else
  (void)kind;
  return false;
#endif
}

inline void control_modal_style_overlay(lv_obj_t *overlay, bool panel_bounds = false) {
  if (!overlay) return;
  if (!panel_bounds) lv_obj_set_size(overlay, lv_pct(100), lv_pct(100));
  lv_obj_set_style_bg_opa(overlay, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(overlay, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(overlay, 0, LV_PART_MAIN);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(overlay, false);
}

inline void control_modal_style_panel(lv_obj_t *panel, lv_coord_t radius) {
  if (!panel) return;
  lv_obj_set_style_bg_color(panel, lv_color_hex(theme_display_color(current_theme().surface_secondary)), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(panel, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(panel, 0, LV_PART_MAIN);
  lv_obj_set_style_radius(panel, radius, LV_PART_MAIN);
  lv_obj_set_style_pad_all(panel, 0, LV_PART_MAIN);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(panel, false);
}

inline lv_obj_t *control_modal_create_panel(lv_obj_t *overlay, lv_coord_t radius) {
  auto *panel = lv_obj_create(overlay);
  if (panel) {
    control_modal_style_panel(panel, radius);
    espcontrol::modal_page_cover::attach(panel);
  }
  return panel;
}

inline void control_modal_apply_panel_layout(lv_obj_t *overlay, lv_obj_t *panel,
                                             const ControlModalLayout &layout,
                                             lv_coord_t radius, bool panel_bounds = false) {
  if (overlay && panel_bounds) {
    lv_obj_set_pos(overlay, layout.panel_x, layout.panel_y);
    lv_obj_set_size(overlay, layout.panel_w, layout.panel_h);
    // The transparent overlay still intercepts taps outside the panel.
    lv_obj_set_ext_click_area(overlay, std::max(layout.sw, layout.sh));
  } else if (overlay) {
    lv_obj_set_size(overlay, lv_pct(100), lv_pct(100));
  }
  if (!panel) return;
  lv_obj_set_size(panel, layout.panel_w, layout.panel_h);
  lv_obj_set_pos(panel, panel_bounds ? 0 : layout.panel_x, panel_bounds ? 0 : layout.panel_y);
  lv_obj_set_style_radius(panel, radius, LV_PART_MAIN);
}

inline void control_modal_apply_back_button_layout(lv_obj_t *btn,
                                                   const ControlModalLayout &layout) {
  if (!btn) return;
  lv_obj_set_size(btn, layout.back_size, layout.back_size);
  lv_obj_set_style_radius(btn, layout.back_size / 2, LV_PART_MAIN);
  lv_obj_align(btn, LV_ALIGN_TOP_LEFT, layout.back_inset_x, layout.back_inset_y);
}

inline void control_modal_apply_arc_layout(lv_obj_t *arc,
                                           const ControlModalLayout &layout,
                                           int width_compensation_percent,
                                           bool with_knob = true) {
  if (!arc) return;
  lv_obj_set_size(arc, layout.arc_size, layout.arc_size);
  apply_width_compensation(arc, width_compensation_percent);
  lv_obj_align(arc, LV_ALIGN_CENTER, layout.arc_center_x, layout.arc_center_y);
  lv_obj_set_style_arc_width(arc, layout.arc_stroke, LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, layout.arc_stroke, LV_PART_INDICATOR);
  if (with_knob) lv_obj_set_style_pad_all(arc, layout.short_side < 520 ? 4 : 6, LV_PART_KNOB);
}

inline void control_modal_apply_step_buttons_layout(lv_obj_t *minus_btn,
                                                    lv_obj_t *plus_btn,
                                                    const ControlModalLayout &layout,
                                                    bool align_bottom = false,
                                                    lv_coord_t bottom_inset = 0,
                                                    int fallback_icon_zoom = 0) {
  lv_coord_t button_size = layout.btn_size;
  const bool compact_landscape =
    display_modal_uses_compact_landscape_controls(layout.profile);
  if (compact_landscape) {
    lv_coord_t compact_size = control_modal_scaled_px(56, layout.short_side);
    if (compact_size < layout.profile.base_touch_target)
      compact_size = layout.profile.base_touch_target;
    if (button_size > compact_size) button_size = compact_size;
  }
  const auto alignment = align_bottom ? LV_ALIGN_BOTTOM_MID : LV_ALIGN_CENTER;
  const lv_coord_t offset_y = align_bottom ? -bottom_inset : layout.controls_center_y;
  if (minus_btn) {
    lv_obj_set_size(minus_btn, button_size, button_size);
    lv_obj_set_style_radius(minus_btn, button_size / 2, LV_PART_MAIN);
    lv_obj_align(minus_btn, alignment,
      -(button_size + layout.controls_gap) / 2, offset_y);
  }
  if (plus_btn) {
    lv_obj_set_size(plus_btn, button_size, button_size);
    lv_obj_set_style_radius(plus_btn, button_size / 2, LV_PART_MAIN);
    lv_obj_align(plus_btn, alignment,
      (button_size + layout.controls_gap) / 2, offset_y);
  }
  // Preserve caller-owned sizing unless the volume view supplies its baseline.
  if (fallback_icon_zoom <= 0) return;
  const int icon_zoom = compact_landscape ? 200 : fallback_icon_zoom;
  for (lv_obj_t *button : {minus_btn, plus_btn}) {
    lv_obj_t *label = button ? lv_obj_get_child(button, 0) : nullptr;
    if (!label) continue;
    lv_obj_set_style_transform_zoom(label, icon_zoom, LV_PART_MAIN);
    control_modal_center_tab_icon(label);
  }
}

inline void control_modal_apply_pressed_fill(lv_obj_t *btn) {
  if (!btn) return;
  control_modal_track_theme_pressed(btn);
  lv_obj_set_style_bg_color(btn, lv_color_hex(theme_display_color(current_theme().surface_primary)),
    static_cast<lv_style_selector_t>(LV_PART_MAIN) | static_cast<lv_style_selector_t>(LV_STATE_PRESSED));
  lv_obj_set_style_bg_opa(btn, LV_OPA_COVER,
    static_cast<lv_style_selector_t>(LV_PART_MAIN) | static_cast<lv_style_selector_t>(LV_STATE_PRESSED));
  apply_push_button_transition(btn);
}

using ControlModalBinaryToggleCallback = void (*)();

struct ControlModalBinaryToggle {
  ControlModalBinaryToggleCallback callback = nullptr;
};

// Make a two-state modal control behave as one large toggle target.  The two
// child buttons remain visual state indicators, so either half always toggles.
inline void control_modal_setup_binary_toggle(
    lv_obj_t *group, lv_obj_t *first_option, lv_obj_t *second_option,
    ControlModalBinaryToggle *toggle) {
  if (!group || !toggle) return;
  control_modal_apply_pressed_fill(group);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(group, true);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(group, false);
  if (first_option) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(first_option, false);
  if (second_option) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(second_option, false);
  lv_obj_add_event_cb(group, [](lv_event_t *e) {
    ControlModalBinaryToggle *toggle = static_cast<ControlModalBinaryToggle *>(
      lv_event_get_user_data(e));
    if (toggle && toggle->callback) toggle->callback();
  }, LV_EVENT_CLICKED, toggle);
}

inline void control_modal_apply_pressed_fill_color(lv_obj_t *btn,
                                                   uint32_t pressed_color) {
  if (!btn) return;
  theme_set_content_pressed_fill(btn);
  control_modal_apply_pressed_fill(btn);
  lv_obj_set_style_bg_color(btn, lv_color_hex(pressed_color),
    static_cast<lv_style_selector_t>(LV_PART_MAIN) | static_cast<lv_style_selector_t>(LV_STATE_PRESSED));
  lv_obj_set_style_bg_opa(btn, LV_OPA_COVER,
    static_cast<lv_style_selector_t>(LV_PART_MAIN) | static_cast<lv_style_selector_t>(LV_STATE_PRESSED));
}

inline lv_obj_t *control_modal_icon_label(lv_obj_t *btn) {
  return btn && lv_obj_get_child_cnt(btn) > 0 ? lv_obj_get_child(btn, 0) : nullptr;
}

inline lv_obj_t *control_modal_create_flat_icon_button(
    lv_obj_t *parent,
    const char *icon,
    const lv_font_t *font,
    uint32_t bg_color,
    lv_opa_t bg_opa,
    int width_compensation_percent = 100,
    uint16_t icon_zoom = 256) {
  lv_obj_t *btn = lv_btn_create(parent);
  if (!btn) return nullptr;
  apply_width_compensation(btn, width_compensation_percent);
  lv_obj_set_style_bg_color(btn, lv_color_hex(bg_color), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(btn, bg_opa, LV_PART_MAIN);
  lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
  control_modal_apply_pressed_fill(btn);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(btn, false);

  lv_obj_t *label = lv_label_create(btn);
  if (label) {
    lv_label_set_display_text(label, icon);
    lv_obj_set_style_text_color(label, lv_color_hex(current_theme().text_primary), LV_PART_MAIN);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    if (font) lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    if (icon_zoom != 256) lv_obj_set_style_transform_zoom(label, icon_zoom, LV_PART_MAIN);
    lv_obj_center(label);
  }
  return btn;
}

inline lv_obj_t *control_modal_create_round_button(lv_obj_t *parent, lv_coord_t size,
                                                  const char *text,
                                                  const lv_font_t *font,
                                                  uint32_t border_color,
                                                  uint32_t bg_color,
                                                  int width_compensation_percent = 100) {
  (void) border_color;
  lv_obj_t *btn = lv_btn_create(parent);
  if (!btn) return nullptr;
  lv_obj_set_size(btn, size, size);
  apply_width_compensation(btn, width_compensation_percent);
  lv_obj_set_style_radius(btn, size / 2, LV_PART_MAIN);
  lv_obj_set_style_bg_color(btn, lv_color_hex(bg_color), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
  control_modal_apply_pressed_fill(btn);
  lv_obj_t *label = lv_label_create(btn);
  if (!label) {
    lv_obj_del(btn);
    return nullptr;
  }
  lv_label_set_display_text(label, text);
  lv_obj_set_style_text_color(label, lv_color_hex(current_theme().text_primary), LV_PART_MAIN);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  if (font) lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
  lv_obj_center(label);
  return btn;
}

inline void control_modal_style_chrome_button(lv_obj_t *btn,
                                              const ControlModalLayout &layout,
                                              bool top_right) {
  if (!btn) return;
  lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
  lv_obj_set_size(btn, layout.back_size, layout.back_size);
  lv_obj_set_style_radius(btn, layout.back_size / 2, LV_PART_MAIN);
  if (top_right) lv_obj_align(btn, LV_ALIGN_TOP_RIGHT, -layout.inset, layout.inset);
  else control_modal_apply_back_button_layout(btn, layout);
}

inline void control_modal_style_translucent_chrome_button(lv_obj_t *btn) {
  if (!btn) return;
  lv_obj_set_style_bg_color(btn, lv_color_hex(current_theme().overlay), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(btn, LV_OPA_50, LV_PART_MAIN);
  lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
  control_modal_apply_pressed_fill(btn);
}

struct ControlModalCardLabel {
  lv_obj_t *button = nullptr;
  lv_obj_t *label = nullptr;
};

inline std::vector<ControlModalCardLabel> &control_modal_card_labels() {
  static std::vector<ControlModalCardLabel> labels;
  return labels;
}

inline void control_modal_register_card_label(const BtnSlot &slot) {
  if (!slot.btn || !slot.text_lbl) return;
  auto &labels = control_modal_card_labels();
  for (auto &entry : labels) {
    if (entry.button == slot.btn) {
      entry.label = slot.text_lbl;
      return;
    }
  }
  labels.push_back({slot.btn, slot.text_lbl});
  lv_obj_add_event_cb(slot.btn, [](lv_event_t *event) {
    auto *button = static_cast<lv_obj_t *>(lv_event_get_target(event));
    auto &labels = control_modal_card_labels();
    labels.erase(std::remove_if(labels.begin(), labels.end(),
                               [button](const ControlModalCardLabel &entry) {
                                 return entry.button == button;
                               }), labels.end());
  }, LV_EVENT_DELETE, nullptr);
}

inline std::string control_modal_card_label(lv_obj_t *button) {
  for (const auto &entry : control_modal_card_labels()) {
    if (entry.button == button) return lv_label_get_text(entry.label);
  }
  return "";
}

inline ControlModalShell control_modal_open_shell(ControlModalKind kind,
                                                  lv_obj_t *source_btn,
                                                  int width_compensation_percent,
                                                  const lv_font_t *icon_font,
                                                  ControlModalCloseCallback close_callback) {
  const std::string card_label = control_modal_card_label(source_btn);
  control_modal_close_active();
  const ControlModalDefinition definition = control_modal_definition(kind);
  const bool button_top_right = definition.chrome == ControlModalChrome::CLOSE;
  const char *button_text = button_top_right ? "\U000F0156" : "\U000F0141";

  ControlModalShell shell;
  shell.layout = control_modal_calc_layout(width_compensation_percent);
  lv_coord_t radius = control_modal_card_radius(source_btn);
  shell.content_w = shell.layout.panel_w - shell.layout.inset * 2;
  if (shell.content_w < 120) shell.content_w = shell.layout.panel_w;

  shell.overlay = lv_obj_create(lv_layer_top());
  if (!shell.overlay) {
    ESP_LOGW("control_modal", "Unable to create modal overlay");
    return shell;
  }
  const bool panel_bounds = control_modal_uses_panel_bounds(kind);
  control_modal_style_overlay(shell.overlay, panel_bounds);

  shell.panel = control_modal_create_panel(shell.overlay, radius);
  if (!shell.panel) {
    ESP_LOGW("control_modal", "Unable to create modal panel");
    lv_obj_del(shell.overlay);
    shell.overlay = nullptr;
    return shell;
  }
  control_modal_apply_panel_layout(shell.overlay, shell.panel, shell.layout, radius, panel_bounds);

  if (button_text) {
    shell.close_btn = control_modal_create_round_button(
      shell.panel, 32, button_text, icon_font,
      theme_display_color(current_theme().border), theme_display_color(current_theme().surface_primary), width_compensation_percent);
    if (!shell.close_btn) {
      ESP_LOGW("control_modal", "Unable to create modal close button");
      lv_obj_del(shell.overlay);
      shell.overlay = nullptr;
      shell.panel = nullptr;
      return shell;
    }
    control_modal_style_chrome_button(shell.close_btn, shell.layout, button_top_right);
    bind_navigation_button_action(shell.close_btn, [](lv_event_t *) {
      control_modal_force_close_active();
    }, nullptr);
  }

  control_modal_set_active(kind, shell.overlay, close_callback, definition.dismiss_policy);
  control_modal_register_theme({shell.overlay, shell.panel, shell.close_btn, false,
                                kind == ControlModalKind::IMAGE_CARD});
  set_clock_bar_modal_label(card_label);
  return shell;
}

inline void control_modal_style_nested_overlay(lv_obj_t *overlay) {
  if (!overlay) return;
  lv_obj_set_size(overlay, lv_pct(100), lv_pct(100));
  lv_obj_set_style_bg_color(overlay, lv_color_hex(current_theme().overlay), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(overlay, LV_OPA_50, LV_PART_MAIN);
  lv_obj_set_style_border_width(overlay, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(overlay, 0, LV_PART_MAIN);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(overlay, false);
}

inline void control_modal_style_nested_panel(lv_obj_t *panel, lv_coord_t radius) {
  if (!panel) return;
  lv_obj_set_height(panel, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(panel, lv_color_hex(theme_display_color(current_theme().surface_secondary)), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(panel, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(panel, 0, LV_PART_MAIN);
  lv_obj_set_style_radius(panel, radius, LV_PART_MAIN);
  lv_obj_set_style_pad_all(panel, 14, LV_PART_MAIN);
  lv_obj_set_style_pad_row(panel, 10, LV_PART_MAIN);
  lv_obj_set_layout(panel, LV_LAYOUT_FLEX);
  lv_obj_set_style_flex_flow(panel, LV_FLEX_FLOW_COLUMN, LV_PART_MAIN);
  lv_obj_align(panel, LV_ALIGN_CENTER, 0, 0);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(panel, false);
}

inline ControlModalNestedShell control_modal_open_nested_menu(lv_coord_t width,
                                                              lv_coord_t radius,
                                                              ControlModalCloseCallback close_callback) {
  control_modal_close_nested_menu();

  ControlModalNestedShell shell;
  shell.overlay = lv_obj_create(lv_layer_top());
  control_modal_style_nested_overlay(shell.overlay);
  if (close_callback) {
    lv_obj_add_event_cb(shell.overlay, [](lv_event_t *) {
      control_modal_close_nested_menu();
    }, LV_EVENT_CLICKED, nullptr);
  }

  shell.panel = lv_obj_create(shell.overlay);
  lv_obj_set_width(shell.panel, width);
  control_modal_style_nested_panel(shell.panel, radius);
  espcontrol::modal_page_cover::attach(shell.panel);
  ControlModalNestedActive &active = control_modal_nested_active();
  active.overlay = shell.overlay;
  active.close_callback = close_callback;
  active.closing = false;
  control_modal_register_theme({shell.overlay, shell.panel, nullptr, true});
  return shell;
}

inline void control_modal_style_toast_box(lv_obj_t *box, lv_coord_t radius,
                                          uint32_t bg_color) {
  if (!box) return;
  lv_obj_set_style_bg_color(box, lv_color_hex(bg_color), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(box, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(box, 0, LV_PART_MAIN);
  lv_obj_set_style_radius(box, radius, LV_PART_MAIN);
  lv_obj_set_style_pad_all(box, 12, LV_PART_MAIN);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(box, false);
}

inline ControlModalToastShell control_modal_open_toast(lv_coord_t width,
                                                       lv_coord_t radius,
                                                       uint32_t bg_color) {
  ControlModalToastShell shell;
  shell.box = lv_obj_create(lv_layer_top());
  lv_obj_set_width(shell.box, width);
  control_modal_style_toast_box(shell.box, radius, bg_color);
  espcontrol::modal_page_cover::attach(shell.box);
  return shell;
}

inline lv_obj_t *control_modal_create_title(lv_obj_t *parent,
                                            const std::string &text,
                                            lv_coord_t width,
                                            const lv_font_t *font,
                                            int width_compensation_percent) {
  lv_obj_t *title = lv_label_create(parent);
  lv_label_set_display_text(title, text.c_str());
  lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
  lv_obj_set_width(title, width);
  lv_obj_set_style_text_color(title, lv_color_hex(current_theme().text_primary), LV_PART_MAIN);
  lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  if (font) lv_obj_set_style_text_font(title, font, LV_PART_MAIN);
  (void) width_compensation_percent;
  apply_text_width_compensation(title);
  return title;
}

inline lv_obj_t *control_modal_create_scroll_list(lv_obj_t *parent,
                                                  lv_coord_t width,
                                                  lv_coord_t height,
                                                  lv_coord_t gap) {
  lv_obj_t *list = lv_obj_create(parent);
  lv_obj_set_size(list, width, height);
  lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(list, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(list, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(list, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_row(list, gap, LV_PART_MAIN);
  lv_obj_set_layout(list, LV_LAYOUT_FLEX);
  lv_obj_set_style_flex_flow(list, LV_FLEX_FLOW_COLUMN, LV_PART_MAIN);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  return list;
}

inline lv_obj_t *control_modal_create_list_row(lv_obj_t *parent,
                                               const std::string &label,
                                               bool active,
                                               lv_coord_t height,
                                               lv_coord_t radius,
                                               uint32_t active_color,
                                               uint32_t inactive_color,
                                               const lv_font_t *font,
                                               int width_compensation_percent) {
  lv_obj_t *btn = lv_btn_create(parent);
  lv_obj_set_width(btn, lv_pct(100));
  lv_obj_set_height(btn, height);
  lv_obj_set_style_radius(btn, radius, LV_PART_MAIN);
  theme_set_content_background(btn, active);
  lv_obj_set_style_bg_color(btn, lv_color_hex(active ? active_color : inactive_color), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(btn, false);
  control_modal_apply_pressed_fill(btn);

  lv_obj_t *value = lv_label_create(btn);
  lv_label_set_display_text(value, label.c_str());
  lv_label_set_long_mode(value, LV_LABEL_LONG_DOT);
  lv_obj_set_width(value, lv_pct(100));
  lv_obj_set_style_text_color(value, lv_color_hex(current_theme().text_primary), LV_PART_MAIN);
  lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  if (font) lv_obj_set_style_text_font(value, font, LV_PART_MAIN);
  (void) width_compensation_percent;
  apply_text_width_compensation(value);
  lv_obj_center(value);
  return btn;
}

inline void control_modal_layout_text_button(lv_obj_t* btn, lv_obj_t* label, lv_coord_t max_width,
                                             lv_coord_t min_width, lv_coord_t min_height) {
  lv_obj_set_size(btn, min_width, min_height);
  lv_obj_set_width(label, LV_SIZE_CONTENT);
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  lv_obj_update_layout(label);
  lv_coord_t pad_x = min_height / 2;
  if (pad_x < 14) pad_x = 14;
  lv_coord_t pad_y = min_height / 5;
  if (pad_y < 8) pad_y = 8;

  lv_coord_t natural_width = lv_obj_get_width(label) + pad_x * 2;
  if (natural_width < min_width) natural_width = min_width;
  if (natural_width > max_width) natural_width = max_width;

  lv_coord_t label_width = natural_width - pad_x * 2;
  if (label_width < 24) label_width = 24;
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(label, label_width);
  lv_obj_update_layout(label);

  lv_coord_t button_height = lv_obj_get_height(label) + pad_y * 2;
  if (button_height < min_height) button_height = min_height;
  lv_obj_set_size(btn, natural_width, button_height);
  lv_obj_center(label);
}

inline lv_obj_t *control_modal_create_text_button(
    lv_obj_t *parent,
    const std::string &text,
    lv_coord_t max_width,
    lv_coord_t min_width,
    lv_coord_t min_height,
    lv_coord_t radius,
    uint32_t bg_color,
    const lv_font_t *font) {
  lv_obj_t *btn = lv_btn_create(parent);
  lv_obj_set_size(btn, min_width, min_height);
  lv_obj_set_style_radius(btn, radius, LV_PART_MAIN);
  lv_obj_set_style_bg_color(btn, lv_color_hex(bg_color), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(btn, false);
  control_modal_apply_pressed_fill(btn);

  lv_obj_t *label = lv_label_create(btn);
  lv_label_set_display_text(label, text.c_str());
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  lv_obj_set_style_text_color(label, lv_color_hex(current_theme().text_primary), LV_PART_MAIN);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  if (font) lv_obj_set_style_text_font(label, font, LV_PART_MAIN);

  control_modal_layout_text_button(btn, label, max_width, min_width, min_height);
  return btn;
}
