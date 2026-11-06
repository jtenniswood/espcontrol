#pragma once

#include "lvgl_object_flags.h"

#include <cstdint>
#include "button_grid_card_sublabel.h"
#include "rainfall_display.h"

// Forecast widgets exist only on configured forecast cards. The modal allocates
// only visible forecast columns and a stale-status label, sharing the owner's source.
enum class WeatherForecastView : uint8_t { DAILY, TODAY, TOMORROW, RAINFALL };
struct WeatherDailyColumn {
  lv_obj_t *icon, *day, *high;
  lv_obj_t *day_shadow = nullptr, *high_shadow = nullptr;
};
struct WeatherDailyCard {
  lv_obj_t *owner = nullptr, *root = nullptr, *caption = nullptr, *placeholder_icon = nullptr;
  WeatherDailySource *source = nullptr;
  WeatherForecastView view = WeatherForecastView::DAILY;
  const lv_font_t *font = nullptr, *icon_font = nullptr, *summary_font = nullptr, *detail_font = nullptr, *temperature_font = nullptr;
  std::vector<WeatherDailyColumn> columns;
  int width = 0, height = 0;
  bool image_background = false;
  espcontrol::weather::CardLayout layout;
};
inline std::vector<WeatherDailyCard *> &weather_daily_cards() {
  static std::vector<WeatherDailyCard *> cards;
  return cards;
}
inline std::string weather_daily_temperature(float value, const char *unit) {
  if (!std::isfinite(value)) return "--";
  char text[16];
  std::snprintf(text, sizeof(text), "%d", static_cast<int>(std::round(
    convert_temperature_value_for_display_float(value, unit))));
  return text;
}
inline std::string weather_daily_temperature_range(const espcontrol::weather::Day &day, const char *unit) {
  const auto high = weather_daily_temperature(day.high, unit) + "\u00B0";
  const auto low = weather_daily_temperature(day.low, unit) + "\u00B0";
  return display_forecast_low_first() ? low + "/" + high : high + "/" + low;
}
inline std::string weather_daily_weekday_label(const espcontrol::weather::Day &day) {
  static const char *const weekdays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  const int index = espcontrol::weather::weekday(day.date);
  if (index < 0 || index >= 7) return "";
  return espcontrol_i18n(std::string(weekdays[index]));
}
inline std::string weather_daily_date_label(const espcontrol::weather::Day &day,
                                           const espcontrol::weather::Forecast &forecast) {
  return std::strcmp(day.date, forecast.today) == 0 ? espcontrol_i18n(std::string("Today")) : weather_daily_weekday_label(day);
}
// Select by Home Assistant's local date, rather than assuming the first entry is today.
// A provider may omit either requested day. Do not substitute a different date.
inline size_t weather_daily_selected_day(const WeatherDailyCard &card) {
  const auto &forecast = card.source->forecast;
  if (card.view == WeatherForecastView::DAILY) return 0;
  const char *date = (card.view == WeatherForecastView::TODAY || card.view == WeatherForecastView::RAINFALL) ? forecast.today : forecast.tomorrow;
  for (size_t i = 0; i < forecast.count; ++i)
    if (std::strcmp(forecast.days[i].date, date) == 0) return i;
  return forecast.count;
}
inline lv_obj_t *weather_daily_label(lv_obj_t *parent, const lv_font_t *font) {
  auto *label = lv_label_create(parent);
  if (font) lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
  lv_obj_set_style_text_color(label, lv_color_hex(current_theme().text_primary), LV_PART_MAIN);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(label, false);
  apply_text_width_compensation(label);
  return label;
}
inline int weather_daily_minimum_width(const lv_font_t *font, const lv_font_t *icon_font, int padding, bool include_today = true) {
  lv_point_t measured;
  lv_text_get_size(&measured, "-188\u00B0", font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  int width = std::max(static_cast<int>(measured.x), static_cast<int>(lv_font_get_line_height(icon_font)));
  static const char *const labels[] = {"Today", "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  for (const char *key : labels) {
    if (!include_today && std::strcmp(key, "Today") == 0) continue;
    const auto text = espcontrol_i18n(std::string(key));
    lv_text_get_size(&measured, text.c_str(), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    width = std::max(width, static_cast<int>(measured.x));
  }
  return width + padding;
}
inline int weather_daily_day_gap(const lv_font_t *font) {
  return std::max(8, static_cast<int>(lv_font_get_line_height(font)));
}
inline int weather_daily_forecast_minimum_width(const lv_font_t *font, const lv_font_t *icon_font,
    const lv_font_t *temperature_font, const espcontrol::weather::Forecast &forecast,
    size_t first, size_t count, int padding = 24, bool include_today = true) {
  int minimum = weather_daily_minimum_width(font, icon_font, padding, include_today);
  for (size_t i = first; i < std::min(first + count, forecast.count); ++i) {
    const auto temperature = weather_daily_temperature_range(forecast.days[i], forecast.temperature_unit);
    lv_point_t measured;
    lv_text_get_size(&measured, temperature.c_str(), temperature_font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    minimum = std::max(minimum, static_cast<int>(measured.x) + padding);
  }
  return minimum;
}
#include "button_grid_weather_modal.h"

inline void weather_daily_set_caption(WeatherDailyCard *card, const std::string &text) {
  lv_label_set_display_text(card->caption, text.c_str());
  // The image background's normal caption shadow must also leave Loading behind
  // when the forecast switches to its separately owned day/temperature labels.
  if (button_label_text_sync_hook()) button_label_text_sync_hook()(card->caption, text);
}

inline void weather_daily_sync_text_shadow(lv_obj_t *target, lv_obj_t *&shadow, bool enabled) {
  if (!enabled) {
    if (shadow) lv_obj_del(shadow);
    shadow = nullptr;
    return;
  }
  if (!shadow) shadow = weather_daily_label(lv_obj_get_parent(target), nullptr);
  theme_set_content_foreground(shadow);
  lv_obj_set_style_text_font(shadow, lv_obj_get_style_text_font(target, LV_PART_MAIN), LV_PART_MAIN);
  lv_obj_set_style_text_color(shadow, lv_color_hex(0x000000), LV_PART_MAIN);
  lv_obj_set_style_text_opa(shadow, LV_OPA_80, LV_PART_MAIN);
  lv_obj_set_style_text_align(shadow, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
  // Copy the rendered text: display conversion has already happened on target.
  lv_label_set_text(shadow, lv_label_get_text(target));
  lv_obj_update_layout(target);
  lv_obj_set_size(shadow, lv_obj_get_width(target), lv_obj_get_height(target));
  lv_obj_set_pos(shadow, lv_obj_get_x(target) + 1, lv_obj_get_y(target) + 1);
  lv_obj_move_background(shadow);
}

inline void weather_daily_render_card(WeatherDailyCard *card) {
  if (!card || !card->source || !card->root) return;
  auto &forecast = card->source->forecast;
  const int width = lv_obj_get_content_width(card->owner);
  const int height = lv_obj_get_content_height(card->owner);
  if (width <= 0 || height <= 0) return;
  const size_t first = weather_daily_selected_day(*card);
  if (!forecast.count || first >= forecast.count) {
    // Reuse the normal card icon until real days arrive; no placeholder columns.
    if (!card->columns.empty()) {
      lv_obj_clean(card->root);
      card->columns.clear();
    }
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(card->root, true);
    lv_label_set_display_text(card->placeholder_icon, card->source->loading
      ? find_icon("Weather Cloudy Clock") : weather_icon_for_state("unavailable"));
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(card->placeholder_icon, false);
    const char *status_key = card->source->loading ? "Loading" : "Forecast unavailable";
    weather_daily_set_caption(card, espcontrol_i18n(std::string(status_key)));
    return;
  }
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(card->placeholder_icon, true);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(card->root, false);
  const int font_height = lv_font_get_line_height(card->font);
  const int temperature_height = lv_font_get_line_height(card->temperature_font);
  const int icon_height = lv_font_get_line_height(card->icon_font);
  const size_t available_days = card->view == WeatherForecastView::DAILY ? forecast.count : 1;
  const int minimum_day_width = weather_daily_forecast_minimum_width(card->font, card->icon_font,
    card->temperature_font, forecast, first, available_days);
  // Stale status belongs in the details modal; it must not change card geometry.
  const int content_height = height;
  const int day_gap = weather_daily_day_gap(card->font);
  const int row_gap = std::max(8, font_height / 2);
  const int minimum_height = icon_height + font_height + temperature_height + 4;
  const auto layout = espcontrol::weather::card_layout(width, content_height, minimum_day_width,
    minimum_height, day_gap, row_gap, available_days);
  const bool grid = layout.rows > 1;
  const int icon_gap = grid ? std::min(std::max(6, font_height / 3),
    (content_height - row_gap * static_cast<int>(layout.rows - 1)) / static_cast<int>(layout.rows)
      - icon_height - font_height - temperature_height - 2) : 2;
  const int group_height = icon_height + icon_gap + font_height + temperature_height + 2;
  // Group each icon with its text; use spare height to separate whole rows.
  const int grid_row_gap = grid ? std::min(std::max(row_gap, font_height),
    (content_height - group_height * static_cast<int>(layout.rows)) / static_cast<int>(layout.rows - 1)) : row_gap;
  // Keep widgets stable on refresh; rebuild only when the geometry or layout changes.
  if (card->width != width || card->height != height || card->columns.size() != layout.count ||
      card->layout.columns != layout.columns || card->layout.rows != layout.rows) {
    lv_obj_clean(card->root); card->columns.clear();
    card->width = width; card->height = height;
    card->layout = layout;
    lv_obj_set_size(card->root, width, height);
    lv_obj_align(card->root, LV_ALIGN_TOP_LEFT, 0, 0);
    for (size_t i = 0; i < layout.count; ++i) {
      auto make = [&](const lv_font_t *font) {
        auto *label = weather_daily_label(card->root, font);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
        return label;
      };
      WeatherDailyColumn col{make(card->icon_font), make(card->font), make(card->temperature_font)};
      theme_set_content_foreground(col.high);
      card->columns.push_back(col);
    }
  }
  weather_daily_set_caption(card, "");
  for (size_t i = 0; i < card->columns.size(); ++i) {
    auto &col = card->columns[i];
    const auto &day = forecast.days[first + i];
    const int column = static_cast<int>(i % layout.columns), row = static_cast<int>(i / layout.columns);
    const int usable_width = width - day_gap * static_cast<int>(layout.columns - 1);
    const int usable_height = content_height - grid_row_gap * static_cast<int>(layout.rows - 1);
    const int base_width = usable_width / static_cast<int>(layout.columns), remainder_width = usable_width % layout.columns;
    const int base_height = usable_height / static_cast<int>(layout.rows), remainder_height = usable_height % layout.rows;
    const int cell_width = base_width + (column < remainder_width ? 1 : 0);
    const int cell_height = base_height + (row < remainder_height ? 1 : 0);
    const int x = column * (base_width + day_gap) + std::min(column, remainder_width);
    const int y = row * (base_height + grid_row_gap) + std::min(row, remainder_height);
    const int icon_y = y + (grid ? (cell_height - group_height) / 2 : 0);
    const int text_top = grid ? icon_y + icon_height + icon_gap
      : y + std::max(icon_height + 2, cell_height - temperature_height - font_height - 2);
    lv_obj_set_width(col.icon, cell_width);
    lv_obj_set_pos(col.icon, x, icon_y);
    lv_obj_set_width(col.day, cell_width); lv_obj_set_width(col.high, cell_width);
    // Forecast columns budget one line per label. Ellipsize within the row
    // when a localized label or a reading is wider than the available column.
    lv_obj_set_height(col.day, font_height);
    lv_obj_set_height(col.high, temperature_height);
    lv_obj_set_pos(col.day, x, text_top);
    lv_obj_set_pos(col.high, x, text_top + font_height + CARD_SUBLABEL_GAP);
    std::string date = card->view == WeatherForecastView::TOMORROW
      ? espcontrol_i18n(std::string("Tomorrow")) : weather_daily_date_label(day, forecast);
    // Columns may be created after the card foreground was synchronized.
    const auto foreground = lv_obj_get_style_text_color(card->owner, LV_PART_MAIN);
    lv_obj_set_style_text_color(col.day, foreground, LV_PART_MAIN);
    lv_obj_set_style_text_color(col.icon, foreground, LV_PART_MAIN);
    if (card->view == WeatherForecastView::RAINFALL) date = espcontrol_i18n("Rainfall");
    lv_label_set_display_text(col.day, date.c_str());
    lv_label_set_display_text(col.icon, card->view == WeatherForecastView::RAINFALL ? find_icon("Weather Rainy") : weather_icon_for_state(day.condition));
    const auto high = card->view == WeatherForecastView::RAINFALL
      ? espcontrol::rainfall::amount(day.precipitation, forecast.precipitation_unit)
      : weather_daily_temperature_range(day, forecast.temperature_unit);
    apply_card_sublabel_style(col.high, card->owner, card->temperature_font);
    if (card->image_background) {
      lv_obj_set_style_text_color(col.high, foreground, LV_PART_MAIN);
      lv_obj_set_style_text_opa(col.high, LV_OPA_COVER, LV_PART_MAIN);
    }
    lv_label_set_display_text(col.high, high.c_str());
    weather_daily_sync_text_shadow(col.day, col.day_shadow, card->image_background);
    weather_daily_sync_text_shadow(col.high, col.high_shadow, card->image_background);
  }
}
inline void weather_daily_card_clicked(lv_event_t *event);
inline void weather_daily_card_resized(lv_event_t *event);
inline void weather_daily_refresh_visuals() {
  for (auto *card : weather_daily_cards()) weather_daily_render_card(card);
  weather_daily_refresh_modal();
  if (!weather_daily_cards().empty()) notify_dashboard_content_changed();
}
inline WeatherDailyCard *weather_daily_card_for(lv_obj_t *owner) {
  for (auto *card : weather_daily_cards()) if (card->owner == owner) return card;
  return nullptr;
}
inline void weather_daily_set_image_background(lv_obj_t *owner, bool enabled) {
  if (auto *card = weather_daily_card_for(owner)) {
    card->image_background = enabled;
    weather_daily_render_card(card);
    if (enabled) lv_obj_move_foreground(card->root);
  }
}
inline void weather_daily_card_clicked(lv_event_t *event) {
  weather_daily_open_modal(weather_daily_card_for(static_cast<lv_obj_t *>(lv_event_get_target(event))));
}
inline void weather_daily_card_resized(lv_event_t *event) {
  const auto code = lv_event_get_code(event);
  if (code != LV_EVENT_SIZE_CHANGED && code != LV_EVENT_STYLE_CHANGED) return;
  weather_daily_render_card(weather_daily_card_for(static_cast<lv_obj_t *>(lv_event_get_target(event))));
}
inline void weather_daily_cleanup(lv_obj_t *owner) {
  if (auto *card = weather_daily_card_for(owner)) lv_obj_del(card->root);
}
inline void weather_daily_reset_cards() {
  // Delete old home and subpage roots before any replacement source is allocated.
  // Their delete callbacks release sources, modal ownership and resize handlers.
  while (!weather_daily_cards().empty()) lv_obj_del(weather_daily_cards().back()->root);
}
inline void weather_daily_unavailable_slot(BtnSlot &slot) {
  lv_label_set_display_text(slot.text_lbl, espcontrol_i18n(std::string("Forecast unavailable")).c_str());
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.text_lbl, false);
  lv_label_set_display_text(slot.icon_lbl, weather_icon_for_state("unavailable"));
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(slot.icon_lbl, false);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(slot.btn, false);
}
inline void weather_daily_setup(BtnSlot &slot, const ParsedCfg &config,
                                const DisplayProfile &display) {
  if (!espcontrol::weather::entity_id_safe(config.entity) || weather_daily_cards().size() >= espcontrol::weather::MAX_CARDS) {
    weather_daily_unavailable_slot(slot); return;
  }
  auto *source = weather_daily_acquire_source(config.entity);
  if (!source) {
    weather_daily_unavailable_slot(slot);
    ESP_LOGW("weather_forecast", "Daily forecast source limit reached (8)"); return;
  }
  auto *card = new (std::nothrow) WeatherDailyCard;
  if (!card) { weather_daily_release_source(source); weather_daily_unavailable_slot(slot); return; }
  card->owner = slot.btn; card->source = source; card->caption = slot.text_lbl;
  card->view = config.precision == "rainfall" ? WeatherForecastView::RAINFALL
    : config.precision == "today" ? WeatherForecastView::TODAY
    : config.precision == "tomorrow" || config.type == "weather_forecast"
      ? WeatherForecastView::TOMORROW : WeatherForecastView::DAILY;
  card->placeholder_icon = slot.icon_lbl;
  card->font = lv_obj_get_style_text_font(slot.text_lbl, LV_PART_MAIN);
  if (!card->font) card->font = LV_FONT_DEFAULT;
  card->temperature_font = display_small_text_font(display, card->font);
  card->icon_font = display_icon_font(display);
  if (!card->icon_font) card->icon_font = card->font;
  card->summary_font = display_media_title_font(display);
  if (!card->summary_font) card->summary_font = card->font;
  card->detail_font = card->font; // Match card labels; volume-label fonts are larger on some panels.
  card->root = lv_obj_create(slot.btn);
  if (!card->root) { weather_daily_release_source(source); delete card; weather_daily_unavailable_slot(slot); return; }
  lv_obj_set_style_bg_opa(card->root, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(card->root, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(card->root, 0, LV_PART_MAIN);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(card->root, false);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(card->root, false);
  weather_daily_cards().push_back(card);
  lv_obj_add_event_cb(card->root, [](lv_event_t *event) {
    auto *card = static_cast<WeatherDailyCard *>(lv_event_get_user_data(event));
    if (weather_daily_modal().owner == card->owner) control_modal_force_close_active();
    auto &cards = weather_daily_cards(); cards.erase(std::remove(cards.begin(), cards.end(), card), cards.end());
    lv_obj_remove_event_cb(card->owner, weather_daily_card_clicked);
    lv_obj_remove_event_cb(card->owner, weather_daily_card_resized);
    weather_daily_release_source(card->source); delete card;
    if (cards.empty()) std::vector<WeatherDailyCard *>().swap(cards);
  }, LV_EVENT_DELETE, card);
  // Register once per owner; subsequent configuration changes reuse this callback.
  lv_obj_add_event_cb(slot.btn, weather_daily_card_resized, LV_EVENT_ALL, nullptr);
  weather_daily_render_card(card);
}
