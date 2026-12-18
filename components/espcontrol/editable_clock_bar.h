#pragma once

#include "battery_status.h"
#include "clock_bar.h"
#include "clock_bar_layout.h"
#include "clock_bar_configuration.h"
#include "lvgl_object_flags.h"
#include "weather_condition.h"

// Included after button_grid.h: uses its shared HA binding and numeric parsing helpers.
namespace espcontrol::clockbar {
constexpr uint32_t SUBSCRIPTION_SCOPE = 1u << 5;
struct Widget {
  Element config;
  lv_obj_t *box = nullptr, *label = nullptr, *sensor_icon = nullptr;
  int sensor_icon_width = 0;
  float value = NAN;
  uint8_t weather_condition = weather::condition_index({});
};
struct Runtime {
  std::string serialized;
  std::vector<Widget> widgets;
  std::vector<PreviewReading> readings;
  lv_obj_t *title = nullptr;
  lv_obj_t *temperature = nullptr, *clock = nullptr, *network = nullptr, *night = nullptr, *settings = nullptr, *battery = nullptr;
  int height = 40;
  int rendered_width = -1;
  std::string rendered_title;
  std::string date_text = "--";
  bool night_active = false;
  bool rebuilding = false, raising_settings = false;
  lv_obj_t *settings_layer = nullptr;
  uint32_t generation = 0;
  std::vector<std::string> subscribed_entities;
};
inline Runtime &runtime() { static Runtime value; return value; }
inline void set_date(int day, int month) { runtime().date_text = format_date(day, month); }
inline void hide() {
  auto &state = runtime();
  state.rendered_width = -1;
  for (auto &widget : state.widgets) clock_bar_set_widget_hidden(widget.box, true);
  clock_bar_set_widget_hidden(state.title, true);
}
// One coordinator owns all editable settings shortcuts. Moving a child emits another
// CHILD_CHANGED event, so suppress re-entry while restoring their shared foreground order.
inline void raise_settings() {
  auto &state = runtime();
  if (!clock_bar_editable_layout_active() || state.rebuilding || state.raising_settings) return;
  state.raising_settings = true;
  for (auto &widget : state.widgets) {
    if (widget.config.type == "network") clock_bar_raise_settings_button(widget.box);
  }
  state.raising_settings = false;
}
inline void register_settings_access(lv_obj_t *layer) {
  auto &state = runtime();
  if (!layer || state.settings_layer == layer) return;
  state.settings_layer = layer;
  lv_obj_add_event_cb(layer, [](lv_event_t *event) {
    if (lv_event_get_target(event) == runtime().settings_layer) raise_settings();
  }, LV_EVENT_CHILD_CHANGED, nullptr);
}
inline bool uses_ha_entity(const Element &item) {
  return (sensor_type(item.type) || item.type == "weather") && item.source == "ha" && !item.entity.empty();
}
inline void bind() {
  auto &state = runtime();
  std::vector<std::string> entities;
  for (const auto &widget : state.widgets)
    if (uses_ha_entity(widget.config)) entities.push_back(widget.config.entity);
  std::sort(entities.begin(), entities.end());
  entities.erase(std::unique(entities.begin(), entities.end()), entities.end());
  const auto generation = ha_subscription_generation();
  if (state.generation == generation && state.subscribed_entities == entities) return;
  ha_reset_subscription_callbacks(SUBSCRIPTION_SCOPE);
  state.generation = generation;
  state.subscribed_entities = std::move(entities);
  bool subscribed = false;
  for (const auto &entity : state.subscribed_entities) {
    subscribed = ha_subscribe_state(entity, [entity](esphome::StringRef value) {
      float number = NAN;
      if (!parse_float_ref(value, number) || !std::isfinite(number)) number = NAN;
      for (auto &widget : runtime().widgets) {
        if (!uses_ha_entity(widget.config) || widget.config.entity != entity) continue;
        if (widget.config.type == "weather")
          widget.weather_condition = weather::condition_index({value.c_str(), value.size()});
        else
          widget.value = number;
      }
    }, SUBSCRIPTION_SCOPE, true) || subscribed;
  }
  if (subscribed) ha_reannounce_state_subscriptions();
}
inline void rebuild(const std::string &serialized, const std::vector<Element> &items) {
  auto &state = runtime();
  state.rebuilding = true;
  auto previous = std::move(state.widgets);
  state.widgets.clear();
  for (const auto &widget : previous) if (widget.box) lv_obj_del(widget.box);
  state.readings.assign(items.size(), {});
  state.serialized = serialized;
  clock_bar_editable_layout_active() = !serialized.empty();
  if (!clock_bar_editable_layout_active()) { bind(); hide(); state.rebuilding = false; return; }
  lv_obj_t *layer = lv_obj_get_parent(state.settings);
  if (!state.title) {
    state.title = lv_label_create(layer);
    lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(state.title, false);
    lv_label_set_long_mode(state.title, LV_LABEL_LONG_DOT);
  }
  state.widgets.reserve(items.size());
  for (const auto &item : items) {
    Widget widget; widget.config = item;
    if (uses_ha_entity(item)) {
      const auto retained = std::find_if(previous.begin(), previous.end(), [&](const Widget &old) {
        return uses_ha_entity(old.config) && old.config.entity == item.entity;
      });
      if (retained != previous.end()) {
        widget.value = retained->value;
        widget.weather_condition = retained->weather_condition;
      }
    }
    widget.box = lv_obj_create(layer);
    lv_obj_remove_style_all(widget.box);
    lv_obj_set_style_bg_opa(widget.box, LV_OPA_TRANSP, 0);
    lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(widget.box, false);
    lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(widget.box, false);
    widget.label = lv_label_create(widget.box);
    if (item.subtle) lv_obj_set_style_text_opa(widget.label, LV_OPA_60, LV_PART_MAIN);
    lv_label_set_long_mode(widget.label, LV_LABEL_LONG_DOT);
    lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(widget.label, false);
    lv_obj_set_width(widget.label, lv_pct(100));
    lv_obj_align(widget.label, LV_ALIGN_CENTER, 0, 0);
    if (sensor_type(item.type) && item.type != "battery" && !item.icon.empty()) {
      widget.sensor_icon = lv_label_create(widget.box);
      if (item.subtle) lv_obj_set_style_text_opa(widget.sensor_icon, LV_OPA_60, LV_PART_MAIN);
      lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(widget.sensor_icon, false);
      lv_label_set_display_text(widget.sensor_icon, find_icon(item.icon.c_str()));
    }
    if (item.type == "network") {
      lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(widget.box, true);
      lv_obj_add_event_cb(widget.box, [](lv_event_t *) {
        // Preserve the established Settings navigation, including modal dismissal.
        lv_obj_send_event(runtime().settings, LV_EVENT_PRESSED, nullptr);
      }, LV_EVENT_PRESSED, nullptr);
    }
    clock_bar_set_widget_hidden(widget.box, true);
    state.widgets.push_back(std::move(widget));
  }
  state.rebuilding = false;
  bind();
}
inline int text_width(lv_obj_t *label, const std::string &text) {
  lv_point_t size;
  lv_text_get_size(&size, text.c_str(), lv_obj_get_style_text_font(label, LV_PART_MAIN),
                  lv_obj_get_style_text_letter_space(label, LV_PART_MAIN), 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  return size.x;
}
inline int sensor_icon_prefix(Widget &widget, lv_obj_t *prototype, int height) {
  if (!widget.sensor_icon) return 0;
  const lv_font_t *font = lv_obj_get_style_text_font(prototype, LV_PART_MAIN);
  lv_obj_set_style_text_font(widget.sensor_icon, font, LV_PART_MAIN);
  lv_obj_set_style_text_color(widget.sensor_icon, lv_obj_get_style_text_color(widget.label, LV_PART_MAIN), LV_PART_MAIN);
  widget.sensor_icon_width = text_width(widget.sensor_icon, lv_label_get_text(widget.sensor_icon));
  lv_obj_set_size(widget.sensor_icon, widget.sensor_icon_width, std::min(height, static_cast<int>(lv_font_get_line_height(font))));
  return widget.sensor_icon_width + 4;
}
inline void size_content(Widget &widget, int width, int inset) {
  const int prefix = widget.sensor_icon ? widget.sensor_icon_width + 4 : 0;
  if (widget.sensor_icon) lv_obj_align(widget.sensor_icon, LV_ALIGN_LEFT_MID, inset, 0);
  lv_obj_set_width(widget.label, std::max(0, width - prefix - 2 * inset));
  lv_obj_align(widget.label, LV_ALIGN_LEFT_MID, prefix + inset, 0);
}
inline void refresh(bool visible) {
  auto &state = runtime();
  if (!clock_bar_editable_layout_active()) return;
  // The existing widgets remain data/theme sources; only the configurable widgets are shown.
  for (lv_obj_t *legacy : {state.temperature, state.clock, state.settings, state.night ? lv_obj_get_parent(state.night) : nullptr, state.battery ? lv_obj_get_parent(state.battery) : nullptr})
    clock_bar_set_widget_hidden(legacy, true);
  if (!visible) { hide(); return; }
  if (state.generation != ha_subscription_generation()) bind();
  const int margin = 6;
  const int screen_width = clock_bar_current_screen_width(480);
  const int width = std::max(0, screen_width - 2 * margin);
  const int gap = std::max(4, width * 6 / 1000);
  // Match the preview's 4 px horizontal padding and 2 px selection border.
  constexpr int item_inset = 6;
  const int max_item_width = width * 35 / 100;
  // Keep sampling live sources, but leave LVGL alone when nothing visible
  // changed. Compare the original text, since DOT labels can be truncated.
  const bool refresh_all = state.rendered_width != screen_width;
  const auto &title = clock_bar_left_title();
  auto same_style = [](lv_obj_t *label, lv_obj_t *font_source, lv_obj_t *color_source) {
    return lv_obj_get_style_text_font(label, LV_PART_MAIN) == lv_obj_get_style_text_font(font_source, LV_PART_MAIN) &&
           lv_color_eq(lv_obj_get_style_text_color(label, LV_PART_MAIN),
                       lv_obj_get_style_text_color(color_source, LV_PART_MAIN));
  };
  bool changed = refresh_all || title != state.rendered_title || !same_style(state.title, state.clock, state.clock);
  for (size_t index = 0; index < state.widgets.size(); index++) {
    auto &widget = state.widgets[index];
    const auto &item = widget.config;
    auto &reading = state.readings[index];
    if ((item.type == "night" && !state.night_active) || (item.type == "device_battery" && !state.battery)) {
      changed |= reading.width != 0;
      reading.width = 0;
      continue;
    }
    lv_obj_t *prototype = state.clock;
    std::string text;
    bool icon = false;
    if (sensor_type(item.type)) {
      if (item.source == "local") {
        widget.value = NAN;
#ifdef USE_SENSOR
        for (auto *sensor : esphome::App.get_sensors()) {
          char object_id[128];
          if (item.entity == sensor->get_object_id_to(object_id).c_str()) { widget.value = sensor->state; break; }
        }
#endif
      }
      if (item.type == "battery") {
        prototype = state.network;
        text = battery_status_icon(widget.value);
        icon = true;
      } else {
        char number[32];
        if (std::isfinite(widget.value)) snprintf(number, sizeof(number), "%.*f", item.precision, widget.value);
        else snprintf(number, sizeof(number), "--");
        text = (item.label.empty() ? "" : item.label + " ") + number + item.unit;
      }
    } else if (item.type == "weather") {
      prototype = state.network;
      text = find_icon(weather::CONDITION_ROWS[widget.weather_condition].icon);
      icon = true;
    } else if (item.type == "time") text = lv_label_get_text(state.clock);
    else if (item.type == "date") text = state.date_text;
    else if (item.type == "network") { prototype = state.network; text = lv_label_get_text(prototype); icon = true; }
    else if (item.type == "night") {
      prototype = state.night; text = lv_label_get_text(prototype); icon = true;
    } else if (item.type == "device_battery") {
      prototype = state.battery; text = lv_label_get_text(prototype); icon = true;
    }
    if (!refresh_all && reading.width && reading.text == text &&
        same_style(widget.label, prototype, prototype) &&
        (!widget.sensor_icon || same_style(widget.sensor_icon, state.network, prototype)))
      continue;
    changed = true;
    const lv_font_t *font = lv_obj_get_style_text_font(prototype, LV_PART_MAIN);
    lv_obj_set_style_text_font(widget.label, font, LV_PART_MAIN);
    // DOT mode needs a bounded height; content height would wrap long readings into the card area.
    lv_obj_set_height(widget.label, std::min(state.height, static_cast<int>(lv_font_get_line_height(font))));
    lv_obj_set_style_text_color(widget.label, lv_obj_get_style_text_color(prototype, LV_PART_MAIN), LV_PART_MAIN);
    const bool centre = item.group == "middle";
    lv_obj_set_style_text_align(widget.label, (icon || (centre && !widget.sensor_icon)) ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_label_set_display_text(widget.label, text.c_str());
    const int prefix = sensor_icon_prefix(widget, state.network, state.height);
    const int content_width = text_width(widget.label, text) + prefix;
    const int desired = std::min(max_item_width, std::max(icon ? 44 : 28, content_width + 2 * item_inset));
    const int inset = centre && widget.sensor_icon ? std::max(item_inset, (desired - content_width) / 2) : item_inset;
    size_content(widget, desired, inset);
    reading = {desired, std::move(text)};
  }
  if (!changed) return;
  state.rendered_width = screen_width;
  state.rendered_title = title;
  std::vector<MeasuredItem> measured;
  measured.reserve(state.widgets.size());
  for (size_t index = 0; index < state.widgets.size(); ++index)
    if (state.readings[index].width)
      measured.push_back({index, state.widgets[index].config.group, state.readings[index].width});
  configuration().publish_preview(state.serialized, screen_width, state.readings);
  const lv_font_t *title_font = lv_obj_get_style_text_font(state.clock, LV_PART_MAIN);
  const int title_height = std::min(state.height, static_cast<int>(lv_font_get_line_height(title_font)));
  lv_obj_set_style_text_font(state.title, title_font, LV_PART_MAIN);
  lv_obj_set_height(state.title, title_height);
  lv_obj_set_style_text_color(state.title, lv_obj_get_style_text_color(state.clock, LV_PART_MAIN), LV_PART_MAIN);
  lv_label_set_display_text(state.title, title.c_str());
  const auto layout = place(measured, width, gap, title.empty() ? 0 : std::min(width, text_width(state.title, title)));
  clock_bar_set_widget_hidden(state.title, layout.title_width == 0);
  for (size_t index = 0; index < state.widgets.size(); index++) {
    const bool shown = std::any_of(layout.items.begin(), layout.items.end(), [index](const Placement &item) { return item.index == index; });
    clock_bar_set_widget_hidden(state.widgets[index].box, !shown);
  }
  if (layout.title_width > 0) {
    lv_obj_set_width(state.title, layout.title_width);
    lv_obj_align(state.title, LV_ALIGN_TOP_LEFT, margin, (state.height - title_height) / 2);
    clock_bar_set_widget_hidden(state.title, false);
  }
  for (const auto &placement : layout.items) {
    auto &widget = state.widgets[placement.index];
    lv_obj_set_size(widget.box, placement.width, state.height);
    lv_obj_align(widget.box, LV_ALIGN_TOP_LEFT, margin + placement.x, 0);
    clock_bar_set_widget_hidden(widget.box, false);
  }
  raise_settings();
}
inline bool apply(const std::string &serialized, bool visible, int height, lv_obj_t *temperature, lv_obj_t *clock,
                  lv_obj_t *network, lv_obj_t *night, lv_obj_t *settings, bool night_active, lv_obj_t *battery = nullptr) {
  auto &state = runtime();
  state.rendered_width = -1;  // Reapply after configuration, theme or visibility changes.
  state.temperature = temperature; state.clock = clock; state.network = network; state.night = night;
  state.settings = settings; state.height = height; state.night_active = night_active; state.battery = battery;
  if (!serialized.empty()) register_settings_access(lv_obj_get_parent(settings));
  if (state.serialized != serialized) {
    std::vector<Element> items;
    if (!parse(serialized, items)) return clock_bar_editable_layout_active();
    rebuild(serialized, items);
  }
  refresh(visible);
  return clock_bar_editable_layout_active();
}
}  // namespace espcontrol::clockbar
