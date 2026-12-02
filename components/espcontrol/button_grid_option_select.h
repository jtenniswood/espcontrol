#pragma once

#include "lvgl_object_flags.h"
#include "option_select_modal_lifetime.h"

// Internal implementation detail for button_grid.h. Include button_grid.h from device YAML.

// ── Option select card helpers ───────────────────────────────────────

constexpr int OPTION_SELECT_MAX_OPTIONS = 64;
constexpr size_t OPTION_SELECT_OPTION_MAX_LEN = 96;
constexpr size_t OPTION_SELECT_OPTIONS_TEXT_MAX_LEN =
  OPTION_SELECT_MAX_OPTIONS * (OPTION_SELECT_OPTION_MAX_LEN + 4);

struct OptionSelectCtx {
  std::string entity_id;
  std::string configured_label;
  std::string friendly_name;
  std::string current_option;
  std::vector<std::string> options;
  bool available = true;
  lv_obj_t *btn = nullptr;
  lv_obj_t *icon_lbl = nullptr;
  lv_obj_t *value_lbl = nullptr;
  lv_obj_t *unit_lbl = nullptr;
  lv_obj_t *label_lbl = nullptr;
  uint32_t accent_color = DEFAULT_ACCENT_COLOR;
  uint32_t secondary_color = theme_display_color(current_theme().surface_primary);
  uint32_t tertiary_color = theme_display_color(current_theme().surface_secondary);
  int width_compensation_percent = 100;
  const lv_font_t *value_font = nullptr;
  const lv_font_t *label_font = nullptr;
  const lv_font_t *icon_font = nullptr;
};

struct OptionSelectOptionClick {
  OptionSelectCtx *ctx = nullptr;
  std::string value;
};

struct OptionSelectModalUi {
  lv_obj_t *overlay = nullptr;
  lv_obj_t *panel = nullptr;
  lv_obj_t *close_btn = nullptr;
  lv_obj_t *title_lbl = nullptr;
  lv_obj_t *list = nullptr;
  lv_obj_t *empty_lbl = nullptr;
  OptionSelectCtx *active = nullptr;
  lv_obj_t *option_rows[OPTION_SELECT_MAX_OPTIONS] = {};
  OptionSelectOptionClick option_clicks[OPTION_SELECT_MAX_OPTIONS];
};

inline OptionSelectModalUi &option_select_modal_ui() {
  static OptionSelectModalUi ui;
  return ui;
}

inline bool option_select_entity_supported(const std::string &entity_id) {
  return entity_id.compare(0, 7, "select.") == 0 ||
         entity_id.compare(0, 13, "input_select.") == 0;
}

inline const char *option_select_service_for_entity(const std::string &entity_id) {
  if (entity_id.compare(0, 13, "input_select.") == 0) return "input_select.select_option";
  if (entity_id.compare(0, 7, "select.") == 0) return "select.select_option";
  return nullptr;
}

inline std::string option_select_label(OptionSelectCtx *ctx) {
  if (!ctx) return espcontrol_i18n(std::string("Option"));
  if (!ctx->configured_label.empty()) return ctx->configured_label;
  if (!ctx->friendly_name.empty()) return ctx->friendly_name;
  if (!ctx->entity_id.empty()) return ctx->entity_id;
  return espcontrol_i18n(std::string("Option"));
}

inline std::string option_select_display_value(const std::string &value) {
  if (value.empty() || value == "unknown" || value == "unavailable") return "--";
  return value;
}

inline void option_select_apply_card_text(OptionSelectCtx *ctx) {
  if (!option_select_context_current(ctx)) return;
  if (ctx->value_lbl) {
    std::string text = option_select_display_value(ctx->current_option);
    lv_label_set_display_text(ctx->value_lbl, text.c_str());
  }
  if (ctx->unit_lbl) lv_label_set_display_text(ctx->unit_lbl, "");
  if (ctx->label_lbl) {
    std::string label = option_select_label(ctx);
    lv_label_set_display_text(ctx->label_lbl, label.c_str());
  }
}

inline void setup_option_select_card(BtnSlot &s, const ParsedCfg &p,
                                     bool has_sensor_color, uint32_t sensor_val,
                                     const lv_font_t *value_font = nullptr) {
  if (has_sensor_color) {
    lv_obj_set_style_bg_color(s.btn, lv_color_hex(sensor_val),
      static_cast<lv_style_selector_t>(LV_PART_MAIN) | static_cast<lv_style_selector_t>(LV_STATE_DEFAULT));
  }
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(s.icon_lbl, true);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(s.sensor_container, false);
  lv_obj_set_width(s.sensor_container, lv_pct(100));
  lv_label_set_long_mode(s.sensor_lbl, LV_LABEL_LONG_DOT);
  lv_obj_set_width(s.sensor_lbl, lv_pct(100));
  const lv_font_t *text_value_font = value_font
    ? value_font
    : s.text_lbl ? lv_obj_get_style_text_font(s.text_lbl, LV_PART_MAIN) : nullptr;
  if (text_value_font) lv_obj_set_style_text_font(s.sensor_lbl, text_value_font, LV_PART_MAIN);
  lv_label_set_display_text(s.sensor_lbl, "--");
  lv_label_set_display_text(s.unit_lbl, "");
  std::string label = p.label.empty()
    ? (p.entity.empty() ? espcontrol_i18n(std::string("Option")) : p.entity)
    : p.label;
  lv_label_set_display_text(s.text_lbl, label.c_str());
  apply_push_button_transition(s.btn);
}

inline std::string option_select_trim(const std::string &value) {
  return trim_display_unit(value);
}

inline void option_select_add_option(std::vector<std::string> &out,
                                     const std::string &value) {
  // Values are service identifiers. Never strip punctuation or truncate one
  // into a different valid option; omit values beyond the display budget.
  if (value.empty() || value.size() > OPTION_SELECT_OPTION_MAX_LEN) return;
  for (const auto &existing : out) {
    if (existing == value) return;
  }
  if (out.size() < OPTION_SELECT_MAX_OPTIONS) out.push_back(value);
}

inline std::vector<std::string> option_select_parse_delimited_options(
    const std::string &body, char delim) {
  std::vector<std::string> out;
  size_t start = 0;
  while (start <= body.length()) {
    size_t end = body.find(delim, start);
    if (end == std::string::npos) end = body.length();
    option_select_add_option(out, option_select_trim(body.substr(start, end - start)));
    start = end + 1;
  }
  return out;
}

inline std::vector<std::string> option_select_parse_list_options(const std::string &text) {
  if (text.size() < 2) return {};
  const std::string body = text.substr(1, text.size() - 2);
  std::vector<std::string> out;
  std::string token;
  char quote = 0;
  bool escaped = false;
  bool quoted_token = false;
  bool closed_quote = false;
  auto flush = [&]() {
    std::string item = quoted_token ? token : option_select_trim(token);
    option_select_add_option(out, item);
    token.clear();
    quoted_token = closed_quote = false;
  };
  auto append_codepoint = [&](unsigned long codepoint) {
    // NUL cannot be represented by the C-string service payload API.
    if (codepoint == 0 || codepoint > 0x10FFFF ||
        (codepoint >= 0xD800 && codepoint <= 0xDFFF)) return false;
    if (codepoint <= 0x7F) {
      token.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
      token.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
      token.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
      token.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
      token.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
      token.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
      token.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
      token.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
      token.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
      token.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    return true;
  };
  for (size_t index = 0; index < body.size(); ++index) {
    const char ch = body[index];
    if (quote) {
      if (escaped) {
        switch (ch) {
          case 'a': token.push_back('\a'); break;
          case 'b': token.push_back('\b'); break;
          case 'f': token.push_back('\f'); break;
          case 'n': token.push_back('\n'); break;
          case 'r': token.push_back('\r'); break;
          case 't': token.push_back('\t'); break;
          case 'v': token.push_back('\v'); break;
          case '\\': case '\'': case '"': token.push_back(ch); break;
          case 'x': case 'u': case 'U': {
            auto read_hex = [&](size_t digits, unsigned long &value) {
              value = 0;
              if (body.size() - index - 1 < digits) return false;
              for (size_t n = 0; n < digits; ++n) {
                const char digit = body[++index];
                unsigned long part = 0;
                if (digit >= '0' && digit <= '9') part = digit - '0';
                else if (digit >= 'a' && digit <= 'f') part = digit - 'a' + 10;
                else if (digit >= 'A' && digit <= 'F') part = digit - 'A' + 10;
                else return false;
                value = (value << 4) | part;
              }
              return true;
            };
            unsigned long codepoint = 0;
            if (!read_hex(ch == 'x' ? 2 : ch == 'u' ? 4 : 8, codepoint)) return {};
            // Accept JSON's paired UTF-16 form as well as Python's \U form.
            if (ch == 'u' && codepoint >= 0xD800 && codepoint <= 0xDBFF) {
              if (body.size() - index - 1 < 6 ||
                  body[index + 1] != '\\' || body[index + 2] != 'u') return {};
              index += 2;
              unsigned long low = 0;
              if (!read_hex(4, low) || low < 0xDC00 || low > 0xDFFF) return {};
              codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + low - 0xDC00;
            }
            if (!append_codepoint(codepoint)) return {};
            break;
          }
          default: return {};
        }
        escaped = false;
      } else if (ch == '\\') {
        escaped = true;
      } else if (ch == quote) {
        quote = 0;
        closed_quote = true;
      } else {
        token.push_back(ch);
      }
    } else if (ch == ',') {
      flush();
    } else if ((ch == '\'' || ch == '"') && option_select_trim(token).empty() && !closed_quote) {
      token.clear();
      quote = ch;
      quoted_token = true;
    } else if (closed_quote) {
      if (!std::isspace(static_cast<unsigned char>(ch))) return {};
    } else {
      token.push_back(ch);
    }
  }
  // Incomplete quoted input must never become a different action value.
  if (quote || escaped) return {};
  flush();
  return out;
}

inline std::vector<std::string> option_select_parse_options(const std::string &raw) {
  std::string text = option_select_trim(raw);
  if (text.empty() || text == "unknown" || text == "unavailable") return {};
  if (text.front() == '[' || text.front() == '(') {
    const char closing = text.front() == '[' ? ']' : ')';
    // A capped serialized list must never fall back to legacy delimiters:
    // those would treat quotes/brackets as part of the command value.
    if (text.size() < 2 || text.back() != closing) return {};
    return option_select_parse_list_options(text);
  }
  if (text.find('\n') != std::string::npos) return option_select_parse_delimited_options(text, '\n');
  if (text.find('|') != std::string::npos) return option_select_parse_delimited_options(text, '|');
  if (text.find(',') != std::string::npos) return option_select_parse_delimited_options(text, ',');
  std::vector<std::string> out;
  option_select_add_option(out, text);
  return out;
}

inline bool send_option_select_action(OptionSelectCtx *ctx, const std::string &option) {
  const std::string selected = option;
  if (!option_select_action_allowed(ctx) || !ctx->available || !ha_api_state_connected() ||
      ctx->entity_id.empty() || selected.empty())
    return false;
  if (option_select_modal_lifetime().managed_context(ctx) &&
      std::find(ctx->options.begin(), ctx->options.end(), selected) == ctx->options.end())
    return false;
  const char *service = option_select_service_for_entity(ctx->entity_id);
  if (service == nullptr) return false;
  // Dispatch acceptance is not a state acknowledgement. Only the HA state
  // subscription may change the displayed current option.
  return ha_send_entity_action(ctx->entity_id, service, "option", selected.c_str());
}

inline void option_select_hide_modal() {
  OptionSelectModalUi &ui = option_select_modal_ui();
  OptionSelectCtx* closing = ui.active;
  lv_obj_t* overlay = ui.overlay;
  ui = OptionSelectModalUi();
  control_modal_delete_overlay(ControlModalKind::OPTION_SELECT, overlay);
  option_select_modal_lifetime().notify_closed(closing);
}

inline void option_select_refresh_modal_rows(OptionSelectCtx *ctx) {
  if (!option_select_context_current(ctx)) return;
  OptionSelectModalUi &ui = option_select_modal_ui();
  if (ui.active != ctx) return;
  int count = ctx->options.size() > OPTION_SELECT_MAX_OPTIONS
    ? OPTION_SELECT_MAX_OPTIONS
    : static_cast<int>(ctx->options.size());
  for (int i = 0; i < count; i++) {
    lv_obj_t *row = ui.option_rows[i];
    if (!row) continue;
    bool active = !ctx->current_option.empty() && ctx->options[i] == ctx->current_option;
    lv_obj_set_style_bg_color(
      row, lv_color_hex(active ? ctx->accent_color : theme_display_color(current_theme().surface_primary)), LV_PART_MAIN);
    theme_set_content_background(row, active);
    apply_card_descendant_text_color(row, lv_color_hex(active
        ? readable_text_color_for_bg(ctx->accent_color) : current_theme().text_primary));
  }
}

inline bool option_select_can_open_modal(OptionSelectCtx *ctx) {
  return option_select_context_current(ctx) && !ctx->entity_id.empty() && ctx->available &&
         ha_api_state_connected() && option_select_entity_supported(ctx->entity_id);
}

inline void option_select_attach_row(lv_obj_t* row, OptionSelectOptionClick* click) {
  lv_obj_add_event_cb(
      row,
      [](lv_event_t* event) {
        auto* selected = static_cast<OptionSelectOptionClick*>(lv_event_get_user_data(event));
        if (!selected || !option_select_action_allowed(selected->ctx)) return;
        auto* ctx = selected->ctx;
        const auto identity = option_select_modal_lifetime().context_identity(ctx);
        if (send_option_select_action(ctx, selected->value) && option_select_modal_ui().active == ctx &&
            option_select_context_current(ctx) &&
            option_select_modal_lifetime().context_identity(ctx) == identity)
          option_select_hide_modal();
      },
      LV_EVENT_CLICKED, click);
}

inline void option_select_build_modal_rows(OptionSelectCtx* ctx, lv_coord_t row_h, lv_coord_t row_radius) {
  OptionSelectModalUi& ui = option_select_modal_ui();
  if (!option_select_context_current(ctx) || ui.active != ctx || !ui.list) return;
  int count = ctx->options.size() > OPTION_SELECT_MAX_OPTIONS ? OPTION_SELECT_MAX_OPTIONS
                                                              : static_cast<int>(ctx->options.size());
  for (int i = 0; i < count; i++) {
    bool active = ctx->options[i] == ctx->current_option;
    lv_obj_t* btn =
        control_modal_create_list_row(ui.list, ctx->options[i], active, row_h, row_radius, ctx->accent_color,
                                      theme_display_color(current_theme().surface_primary), ctx->label_font,
                                      ctx->width_compensation_percent);
    if (!option_select_context_current(ctx) || ui.active != ctx) return;
    ui.option_rows[i] = btn;
    ui.option_clicks[i].ctx = ctx;
    ui.option_clicks[i].value = ctx->options[i];
    option_select_attach_row(btn, &ui.option_clicks[i]);
  }

  if (count == 0) {
    ui.empty_lbl = lv_label_create(ui.list);
    lv_label_set_display_text(ui.empty_lbl, espcontrol_i18n("No options"));
    lv_label_set_long_mode(ui.empty_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(ui.empty_lbl, lv_pct(100));
    lv_obj_set_style_text_color(ui.empty_lbl, lv_color_hex(current_theme().text_primary), LV_PART_MAIN);
    lv_obj_set_style_text_align(ui.empty_lbl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    if (ctx->label_font) lv_obj_set_style_text_font(ui.empty_lbl, ctx->label_font, LV_PART_MAIN);
  }

  if (!option_select_modal_lifetime().widgets_ready(ui.overlay)) option_select_hide_modal();
}

inline void option_select_open_modal(OptionSelectCtx *ctx) {
  if (!option_select_can_open_modal(ctx)) return;
  ControlModalShell shell = control_modal_open_shell(
    ControlModalKind::OPTION_SELECT, ctx->btn, ctx->width_compensation_percent,
    ctx->icon_font, option_select_hide_modal);
  OptionSelectModalUi &ui = option_select_modal_ui();
  ui.active = ctx;
  ui.overlay = shell.overlay;
  ui.panel = shell.panel;
  ui.close_btn = shell.close_btn;

  ControlModalLayout &layout = shell.layout;
  lv_coord_t content_w = shell.content_w;
  lv_coord_t gap = control_modal_scaled_px(12, layout.short_side);
  if (gap < 8) gap = 8;
  lv_coord_t row_h = control_modal_scaled_px(48, layout.short_side);
  if (row_h < 34) row_h = 34;
  lv_coord_t row_radius = row_h / 3;
  lv_coord_t title_y = layout.inset + layout.back_size / 2;
  lv_coord_t list_y = layout.inset + layout.back_size + gap;
  lv_coord_t list_h = layout.panel_h - list_y - layout.inset;
  if (list_h < row_h) list_h = row_h;

  std::string title = option_select_label(ctx);
  ui.title_lbl = control_modal_create_title(
    ui.panel, title, content_w - layout.back_size - gap,
    ctx->label_font, ctx->width_compensation_percent);
  lv_obj_align(ui.title_lbl, LV_ALIGN_TOP_MID, 0, title_y - layout.back_size / 2);

  ui.list = control_modal_create_scroll_list(ui.panel, content_w, list_h, gap);
  lv_obj_align(ui.list, LV_ALIGN_TOP_LEFT, layout.inset, list_y);

  option_select_build_modal_rows(ctx, row_h, row_radius);
  if (!option_select_context_current(ctx) || ui.active != ctx) return;
  lv_obj_move_foreground(ui.overlay);
  if (!option_select_modal_lifetime().widgets_ready(ui.overlay)) option_select_hide_modal();
}

inline OptionSelectCtx* create_option_select_context(BtnSlot& s, const ParsedCfg& p, uint32_t accent_color,
                                                     uint32_t secondary_color, uint32_t tertiary_color,
                                                     int width_compensation_percent,
                                                     OptionSelectCtx* storage = nullptr) {
  OptionSelectCtx* ctx = storage ? storage : new OptionSelectCtx();
  ctx->entity_id = p.entity;
  ctx->configured_label = p.label;
  ctx->btn = s.btn;
  ctx->icon_lbl = s.icon_lbl;
  ctx->value_lbl = s.sensor_lbl;
  ctx->unit_lbl = s.unit_lbl;
  ctx->label_lbl = s.text_lbl;
  ctx->accent_color = accent_color;
  ctx->secondary_color = secondary_color;
  ctx->tertiary_color = tertiary_color;
  ctx->width_compensation_percent = width_compensation_percent;
  ctx->value_font = s.sensor_lbl ? lv_obj_get_style_text_font(s.sensor_lbl, LV_PART_MAIN) : nullptr;
  ctx->label_font = s.text_lbl ? lv_obj_get_style_text_font(s.text_lbl, LV_PART_MAIN) : nullptr;
  ctx->icon_font = s.icon_lbl ? lv_obj_get_style_text_font(s.icon_lbl, LV_PART_MAIN) : nullptr;
  if (s.btn) lv_obj_set_user_data(s.btn, ctx);
  option_select_apply_card_text(ctx);
  return ctx;
}

inline void subscribe_option_select_state(OptionSelectCtx *ctx) {
  if (!ctx || ctx->entity_id.empty()) return;
  ha_subscribe_state(ctx->entity_id, std::function<void(esphome::StringRef)>([ctx](esphome::StringRef state) {
                       if (!option_select_context_current(ctx)) return;
                       std::string state_text = string_ref_limited(state, HA_STATE_TEXT_MAX_LEN);
                       bool unavailable = ha_entity_state_unavailable_ref(ctx->entity_id, state);
                       bool no_current_option = normalized_state_text(state) == "unknown";
                       ctx->available = !unavailable;
                       ctx->current_option = unavailable || no_current_option ? "" : state_text;
                       option_select_apply_card_text(ctx);
                       option_select_refresh_modal_rows(ctx);
                       OptionSelectModalUi& ui = option_select_modal_ui();
                       if (ui.active == ctx && !ctx->available) option_select_hide_modal();
                     }));
  ha_subscribe_attribute(ctx->entity_id, std::string("options"),
                         std::function<void(esphome::StringRef)>([ctx](esphome::StringRef options) {
                           if (!option_select_context_current(ctx)) return;
                           auto next_options = option_select_parse_options(
                               string_ref_limited(options, OPTION_SELECT_OPTIONS_TEXT_MAX_LEN));
                           if (next_options == ctx->options) return;
                           ctx->options = std::move(next_options);
                           // Rows capture their wire values at creation. Retire that snapshot before
                           // another tap can send a value from an obsolete list revision.
                           if (option_select_modal_ui().active == ctx) option_select_hide_modal();
                         }));
}

inline void subscribe_option_select_friendly_name(OptionSelectCtx *ctx) {
  if (!ctx || ctx->entity_id.empty() || !ctx->configured_label.empty()) return;
  ha_subscribe_attribute(ctx->entity_id, std::string("friendly_name"),
                         std::function<void(esphome::StringRef)>([ctx](esphome::StringRef name) {
                           if (!option_select_context_current(ctx)) return;
                           ctx->friendly_name = string_ref_limited(name, HA_FRIENDLY_NAME_MAX_LEN);
                           option_select_apply_card_text(ctx);
                         }));
}
