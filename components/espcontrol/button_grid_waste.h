#pragma once

#include <cstdio>
#include <cstdlib>

// Internal implementation detail for button_grid.h. Include button_grid.h from device YAML.

// Read-only waste collection card. A Home Assistant template sensor provides
// the next collection date as its state, plus these attributes:
//   days_until  whole days from today (0 = today, 1 = tomorrow)
//   bins        comma-separated bin names collected on that date
//   color       #RRGGBB highlight colour, empty to use the card accent colour
//               (the "#" stops Home Assistant turning 000000 into the number 0)

constexpr int WASTE_MAX_BINS = 8;
constexpr size_t WASTE_BINS_TEXT_MAX_LEN = 255;

struct WasteCardCtx {
  std::string entity_id;
  std::string date;
  std::string bins;
  int days_until = -1;
  bool available = false;
  bool has_color = false;
  uint32_t color = 0;
  uint32_t accent_color = 0;
  DisplayProfile display{};
  int width_compensation_percent = 100;
  lv_obj_t *btn = nullptr;
  lv_obj_t *label_lbl = nullptr;
  const lv_font_t *label_font = nullptr;
  const lv_font_t *icon_font = nullptr;
  void detach();
  ~WasteCardCtx() { detach(); }
};

struct WasteModalUi {
  lv_obj_t *overlay = nullptr;
  WasteCardCtx *active = nullptr;
};

inline WasteModalUi &waste_modal_ui() {
  static WasteModalUi ui;
  return ui;
}

inline void waste_hide_modal() {
  WasteModalUi &ui = waste_modal_ui();
  lv_obj_t *overlay = ui.overlay;
  ui = WasteModalUi();
  control_modal_delete_overlay(ControlModalKind::WASTE_COLLECTION, overlay);
}

inline void WasteCardCtx::detach() {
  ha_release_callbacks_for_owner(this);
  if (waste_modal_ui().active == this) waste_hide_modal();
  btn = nullptr;
  label_lbl = nullptr;
}

inline bool waste_card_ready(const WasteCardCtx *ctx) {
  return ctx && ctx->available && ctx->days_until >= 0 && ctx->date.size() >= 10;
}

// "Mo, 28.12." from an ISO date, using the localized weekday abbreviation.
inline std::string waste_date_label(const std::string &date) {
  if (date.size() < 10 || date[4] != '-' || date[7] != '-') return "--";
  const int month = std::atoi(date.c_str() + 5);
  const int day = std::atoi(date.c_str() + 8);
  if (month < 1 || month > 12 || day < 1 || day > 31) return "--";
  std::string weekday = espcontrol_i18n(std::string(
    espcontrol::weather::WEEKDAY_LABELS[espcontrol::weather::weekday(date.c_str())]));
  if (!weekday.empty() && weekday.back() == '.') weekday.pop_back();
  char buf[32];
  snprintf(buf, sizeof(buf), "%s, %d.%d.", weekday.c_str(), day, month);
  return buf;
}

inline std::string waste_card_title(const WasteCardCtx *ctx) {
  if (!waste_card_ready(ctx)) return "--";
  if (ctx->days_until == 0) return espcontrol_i18n(std::string("Today"));
  if (ctx->days_until == 1) return espcontrol_i18n(std::string("Tomorrow"));
  return waste_date_label(ctx->date);
}

// Dark highlight colours (black residual waste bin) would vanish on the black
// screen background, so they get a light border.
inline bool waste_color_needs_border(uint32_t color) {
  const uint32_t r = (color >> 16) & 0xFF;
  const uint32_t g = (color >> 8) & 0xFF;
  const uint32_t b = color & 0xFF;
  return (r * 299 + g * 587 + b * 114) / 1000 < 48;
}

inline void waste_apply_card(WasteCardCtx *ctx) {
  if (!ctx || !ctx->btn || !ctx->label_lbl) return;
  lv_label_set_display_text(ctx->label_lbl, waste_card_title(ctx).c_str());
  const bool due = waste_card_ready(ctx) && ctx->days_until <= 1;
  const auto checked =
    static_cast<lv_style_selector_t>(LV_PART_MAIN) |
    static_cast<lv_style_selector_t>(LV_STATE_CHECKED);
  int border = 0;
  if (due) {
    const uint32_t fill = ctx->has_color
      ? display_correct_color(ctx->color, ctx->display) : ctx->accent_color;
    apply_button_colors(ctx->btn, true, fill, false, 0);
    if (ctx->has_color && waste_color_needs_border(ctx->color)) border = 3;
  }
  lv_obj_set_style_border_width(ctx->btn, border, checked);
  lv_obj_set_style_border_color(ctx->btn, lv_color_hex(0xB0B0B0), checked);
  set_card_checked_state(ctx->btn, due);
}

inline std::vector<std::string> waste_split_bins(const std::string &text) {
  std::vector<std::string> bins;
  size_t start = 0;
  while (start <= text.size() && static_cast<int>(bins.size()) < WASTE_MAX_BINS) {
    size_t end = text.find(',', start);
    if (end == std::string::npos) end = text.size();
    size_t first = start;
    size_t last = end;
    while (first < last && text[first] == ' ') first++;
    while (last > first && text[last - 1] == ' ') last--;
    if (last > first) bins.push_back(text.substr(first, last - first));
    start = end + 1;
  }
  return bins;
}

inline void waste_open_modal(WasteCardCtx *ctx) {
  if (!waste_card_ready(ctx) || !ctx->btn) return;
  ControlModalShell shell = control_modal_open_shell(
    ControlModalKind::WASTE_COLLECTION, ctx->btn, ctx->width_compensation_percent,
    ctx->icon_font, waste_hide_modal);
  if (!shell.overlay || !shell.panel) return;
  WasteModalUi &ui = waste_modal_ui();
  ui.overlay = shell.overlay;
  ui.active = ctx;

  ControlModalLayout &layout = shell.layout;
  lv_coord_t gap = control_modal_scaled_px(12, layout.short_side);
  if (gap < 8) gap = 8;
  lv_coord_t row_h = control_modal_scaled_px(48, layout.short_side);
  if (row_h < 34) row_h = 34;
  const lv_coord_t list_y = layout.inset + layout.back_size + gap;
  lv_coord_t list_h = layout.panel_h - list_y - layout.inset;
  if (list_h < row_h) list_h = row_h;

  std::string title = waste_card_title(ctx);
  if (ctx->days_until <= 1) title += ", " + waste_date_label(ctx->date);
  lv_obj_t *title_lbl = control_modal_create_title(
    shell.panel, title, shell.content_w - layout.back_size - gap,
    ctx->label_font, ctx->width_compensation_percent);
  lv_obj_align(title_lbl, LV_ALIGN_TOP_MID, 0, layout.inset);

  lv_obj_t *list = control_modal_create_scroll_list(shell.panel, shell.content_w, list_h, gap);
  lv_obj_align(list, LV_ALIGN_TOP_LEFT, layout.inset, list_y);
  const uint32_t row_color = theme_display_color(current_theme().surface_primary);
  for (const std::string &bin : waste_split_bins(ctx->bins)) {
    lv_obj_t *row = control_modal_create_list_row(
      list, bin, false, row_h, row_h / 3, ctx->accent_color, row_color,
      ctx->label_font, ctx->width_compensation_percent);
    if (row) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(row, false);
  }
  lv_obj_move_foreground(shell.overlay);
}

// The open popup is a snapshot, so close it when the data behind it changes.
inline void waste_data_changed(WasteCardCtx *ctx) {
  if (waste_modal_ui().active == ctx) waste_hide_modal();
  waste_apply_card(ctx);
}

inline void subscribe_waste_card(WasteCardCtx *ctx) {
  if (!ctx || ctx->entity_id.empty()) return;
  HaCallbackOwnerScope callback_owner(ctx);
  ha_subscribe_state(
    ctx->entity_id,
    std::function<void(esphome::StringRef)>([ctx](esphome::StringRef state) {
      const bool available = !ha_entity_state_unavailable_ref(ctx->entity_id, state);
      const std::string date = available ? string_ref_limited(state, 10) : "";
      if (available == ctx->available && date == ctx->date) return;
      ctx->available = available;
      ctx->date = date;
      waste_data_changed(ctx);
    }), HA_SUBSCRIPTION_SCOPE_DEFAULT, true
  );
  ha_subscribe_attribute(
    ctx->entity_id, "days_until",
    std::function<void(esphome::StringRef)>([ctx](esphome::StringRef value) {
      const std::string text = string_ref_limited(value, 6);
      const int days = !text.empty() && std::isdigit(static_cast<unsigned char>(text[0]))
        ? std::atoi(text.c_str()) : -1;
      if (days == ctx->days_until) return;
      ctx->days_until = days;
      waste_data_changed(ctx);
    }), HA_SUBSCRIPTION_SCOPE_DEFAULT, true
  );
  ha_subscribe_attribute(
    ctx->entity_id, "bins",
    std::function<void(esphome::StringRef)>([ctx](esphome::StringRef value) {
      const std::string bins = string_ref_limited(value, WASTE_BINS_TEXT_MAX_LEN);
      if (bins == ctx->bins) return;
      ctx->bins = bins;
      waste_data_changed(ctx);
    }), HA_SUBSCRIPTION_SCOPE_DEFAULT, true
  );
  ha_subscribe_attribute(
    ctx->entity_id, "color",
    std::function<void(esphome::StringRef)>([ctx](esphome::StringRef value) {
      bool valid = false;
      std::string text = string_ref_limited(value, 7);
      if (!text.empty() && text[0] == '#') text.erase(0, 1);
      const uint32_t color = parse_hex_color(text, valid);
      if (valid == ctx->has_color && (!valid || color == ctx->color)) return;
      ctx->has_color = valid;
      ctx->color = valid ? color : 0;
      waste_data_changed(ctx);
    }), HA_SUBSCRIPTION_SCOPE_DEFAULT, true
  );
}
