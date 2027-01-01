#pragma once

#include "lvgl_object_flags.h"
#include "weather_forecast_graph.h"

// The scroll strip shares the card's bounded forecast snapshot.
// Each panel reuses one evenly spaced two-line label for wind and rain data.
struct WeatherDailyModalColumn { lv_obj_t *button, *day, *icon, *high, *low, *conditions, *symbols, *divider; };
struct WeatherDailyModal {
  lv_obj_t *overlay = nullptr, *owner = nullptr, *body = nullptr;
  lv_obj_t *placeholder_icon = nullptr, *message = nullptr;
  lv_obj_t *days = nullptr, *status = nullptr;
  WeatherDailySource *source = nullptr;
  const lv_font_t *font = nullptr, *icon_font = nullptr, *temperature_font = nullptr, *status_icon = nullptr, *day_font = nullptr;
  espcontrol::weather::ForecastGraphImage *graph = nullptr;
  std::vector<WeatherDailyModalColumn> columns;
  size_t day_limit = espcontrol::weather::MAX_DAYS;
  bool grid = false;
  int row_width = 0, forecast_height = 0;
  int gap = 6, day_gap = 0, day_padding = 8, text_gap = 2;
};
inline WeatherDailyModal &weather_daily_modal() { static WeatherDailyModal ui; return ui; }
inline void weather_daily_hide_modal() {
  auto &ui = weather_daily_modal();
  auto *source = ui.source;auto *overlay = ui.overlay;
  ui = WeatherDailyModal{};
  control_modal_delete_overlay(ControlModalKind::WEATHER_FORECAST, overlay);
  if (weather_modal_managed(source)) { if (source && source->users) --source->users; }
  else weather_daily_release_source(source);
  weather_modal_notify_closed(source);
}
inline lv_obj_t *weather_daily_modal_container(lv_obj_t *parent, int width, int height) {
  auto *container = lv_obj_create(parent);
  lv_obj_set_size(container, width, height);
  lv_obj_set_style_bg_opa(container, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(container, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(container, 0, LV_PART_MAIN);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(container, false);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(container, false);
  return container;
}
inline bool &weather_daily_grid_layout() {
  static bool grid = false;
  return grid;
}
inline void weather_daily_refresh_modal();
inline std::string weather_daily_modal_number(float value, bool percent = false) {
  char text[24];
  if (percent) std::snprintf(text, sizeof(text), "%.0f%%", std::round(value));
  else {
    std::snprintf(text, sizeof(text), "%.1f", value);
    const size_t length = std::strlen(text);
    if (length >= 2 && std::strcmp(text + length - 2, ".0") == 0) text[length - 2] = '\0';
  }
  return text;
}
inline void weather_daily_modal_conditions(const WeatherDailyModal &ui,
    const WeatherDailyModalColumn &col, const espcontrol::weather::Day &day,
    int width, int top, int row_height) {
  const auto &forecast = ui.source->forecast;
  std::string text, symbols;
  auto append = [&](const char *icon, const std::string &value) {
    if (!text.empty()) { text += "\n"; symbols += "\n"; }
    text += value;
    symbols += find_icon(icon);
  };
  if (std::isfinite(day.wind)) {
    auto value = weather_daily_modal_number(day.wind);
    if (forecast.wind_unit[0]) value += " " + std::string(forecast.wind_unit);
    append("Weather Windy", value);
  }
  std::string rain;
  if (std::isfinite(day.rain_probability)) rain = weather_daily_modal_number(day.rain_probability, true);
  if (std::isfinite(day.precipitation)) {
    if (!rain.empty()) rain += " · ";
    rain += weather_daily_modal_number(day.precipitation);
    if (forecast.precipitation_unit[0]) rain += " " + std::string(forecast.precipitation_unit);
  }
  if (!rain.empty()) append("Water", rain);

  const int symbol = lv_font_get_line_height(ui.status_icon);
  const int available = width - 4;
  auto measure = [&](const lv_font_t *font) {
    lv_point_t size;
    lv_text_get_size(&size, text.c_str(), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return static_cast<int>(size.x);
  };
  // Keep both readings aligned and retain their icons for long provider units.
  const auto *font = ui.font;
  int measured = measure(font);
  if (measured + symbol + 4 > available) {
    font = ui.temperature_font;
    measured = measure(font);
  }
  lv_obj_set_style_text_font(col.conditions, font, LV_PART_MAIN);
  const int prefix = measured + symbol + 4 <= available ? symbol + 4 : 0;
  const int value_width = std::min(available - prefix, measured + 2);
  const int left = (width - value_width - prefix) / 2;
  auto set = [&](lv_obj_t *label, int x, int w, int h, const std::string &content) {
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(label, content.empty() || w <= 0);
    if (content.empty() || w <= 0) return;
    lv_obj_set_style_text_line_space(label, row_height + ui.text_gap - h, LV_PART_MAIN);
    lv_obj_set_size(label, w, row_height + ui.text_gap + h);
    lv_obj_set_pos(label, x, top + (row_height - h) / 2);
    lv_label_set_display_text(label, content.c_str());
  };
  set(col.conditions, left + prefix, value_width, lv_font_get_line_height(font), text);
  set(col.symbols, left, prefix ? symbol : 0, symbol, symbols);
}
inline std::string weather_daily_modal_labeled_value(const char *label, const std::string &value,
    const lv_font_t *font, int width) {
  auto text = espcontrol_i18n(std::string(label)) + " " + value;
  lv_point_t measured;
  lv_text_get_size(&measured, text.c_str(), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  // Keep the value and provider units intact when the translated label is too wide.
  return measured.x > width ? value : text;
}
inline std::string weather_daily_grid_conditions(const WeatherDailyModal &ui,
    const espcontrol::weather::Day &day, int width) {
  const auto &forecast = ui.source->forecast;
  std::string result;
  auto append = [&](const char *label, const std::string &value) {
    if (!result.empty()) result += "\n";
    result += weather_daily_modal_labeled_value(label, value, ui.temperature_font, width);
  };
  std::string precipitation;
  if (std::isfinite(day.rain_probability)) precipitation = weather_daily_modal_number(day.rain_probability, true);
  if (std::isfinite(day.precipitation)) {
    auto amount = weather_daily_modal_number(day.precipitation);
    if (forecast.precipitation_unit[0]) amount += " " + std::string(forecast.precipitation_unit);
    if (precipitation.empty()) {
      precipitation = std::move(amount);
    } else {
      precipitation += " " + amount;
      lv_point_t measured;
      lv_text_get_size(&measured, precipitation.c_str(), ui.temperature_font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
      if (measured.x > width) precipitation = std::move(amount);
    }
  }
  if (std::isfinite(day.wind)) {
    auto value = weather_daily_modal_number(day.wind);
    if (forecast.wind_unit[0]) value += " " + std::string(forecast.wind_unit);
    append("Wind", value);
  }
  if (!precipitation.empty()) append("Precipitation", precipitation);
  return result;
}
inline void weather_daily_grid_create_columns(WeatherDailyModal &ui, size_t count) {
  const int available = ui.row_width - ui.day_gap * 2;
  const int width = available / 3, remainder = available % 3;
  const int icon_height = lv_font_get_line_height(ui.icon_font);
  const int text_height = lv_font_get_line_height(ui.font);
  const int small_height = lv_font_get_line_height(ui.temperature_font);
  const int row_height = (ui.forecast_height - ui.gap) / 2;
  const int vertical_text_height = icon_height + text_height + small_height * 3;
  const bool side_header = vertical_text_height + 16 > row_height;
  const int available_height = row_height - 8;
  const int maximum_gap = side_header
    ? std::min((available_height - icon_height - small_height * 2) / 2,
               (available_height - text_height - small_height * 3) / 3)
    : (available_height - vertical_text_height) / 4;
  ui.text_gap = std::clamp(maximum_gap, 2, std::max(6, text_height / 4));
  const int content_height = side_header
    ? std::max(icon_height, text_height + ui.text_gap + small_height) + ui.text_gap * 2 + small_height * 2
    : vertical_text_height + ui.text_gap * 4;
  const int icon_y = std::clamp((row_height - content_height) / 2, 4, 8);
  const int day_y = side_header ? icon_y : icon_y + icon_height + ui.text_gap;
  const int temperature_y = day_y + text_height + ui.text_gap;
  const int info_y = side_header
                         ? std::max(icon_y + icon_height, temperature_y + small_height) + ui.text_gap
                         : temperature_y + small_height + ui.text_gap;
  for (size_t i = 0; i < count; ++i) {
    const int column = static_cast<int>(i % 3), row = static_cast<int>(i / 3);
    const int column_width = width + (column < remainder ? 1 : 0);
    auto* button = weather_daily_modal_container(ui.days, column_width, row_height);
    lv_obj_set_pos(button, column * (width + ui.day_gap) + std::min(column, remainder),
                   row * (row_height + ui.gap));
    auto make = [&](const lv_font_t* font, int y, int x) {
      auto* label = weather_daily_label(button, font);
      lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
      lv_obj_set_width(label, column_width - ui.day_padding - x);
      lv_obj_set_pos(label, x, y);
      return label;
    };
    const int header_x = ui.day_padding + (side_header ? icon_height + 4 : 0);
    WeatherDailyModalColumn col{button, make(ui.font, day_y, header_x),
                                make(ui.icon_font, icon_y, ui.day_padding),
                                make(ui.temperature_font, temperature_y, header_x), nullptr,
                                make(ui.temperature_font, info_y, ui.day_padding), nullptr, nullptr};
    lv_obj_set_width(col.icon, icon_height);
    lv_obj_set_style_text_line_space(col.conditions, ui.text_gap, LV_PART_MAIN);
    lv_obj_set_height(col.conditions, small_height * 2 + ui.text_gap);
    theme_set_content_foreground(col.day);
    theme_set_content_foreground(col.icon);
    ui.columns.push_back(col);
  }
}
inline void weather_daily_grid_refresh(WeatherDailyModal &ui, size_t count) {
  const auto &forecast = ui.source->forecast;
  lv_obj_update_layout(ui.days);
  const auto primary = lv_color_hex(current_theme().text_primary);
  const auto muted = lv_color_hex(current_theme().text_muted);
  for (size_t i = 0; i < ui.columns.size(); ++i) {
    const auto &col = ui.columns[i];
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(col.button, i >= count);
    if (i >= count) continue;
    const auto &day = forecast.days[i];
    const int header_width = lv_obj_get_width(col.day);
    auto date = weather_daily_date_label(day, forecast);
    lv_point_t measured;
    lv_text_get_size(&measured, date.c_str(), ui.font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (measured.x > header_width) date = weather_daily_weekday_label(day);
    lv_label_set_display_text(col.day, date.c_str());
    lv_label_set_display_text(col.icon, weather_icon_for_state(day.condition));
    lv_obj_set_style_text_color(col.day, primary, LV_PART_MAIN);
    lv_obj_set_style_text_color(col.icon, primary, LV_PART_MAIN);
    lv_obj_set_style_text_color(col.high, muted, LV_PART_MAIN);
    lv_obj_set_style_text_color(col.conditions, muted, LV_PART_MAIN);
    const auto temperature = weather_daily_modal_labeled_value("Temp.",
      weather_daily_temperature_range(day, forecast.temperature_unit), ui.temperature_font, header_width);
    lv_label_set_display_text(col.high, temperature.c_str());
    const auto info = weather_daily_grid_conditions(ui, day, lv_obj_get_width(col.conditions));
    lv_label_set_display_text(col.conditions, info.c_str());
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(col.conditions, info.empty());
  }
}
inline void weather_daily_modal_refresh_status(WeatherDailyModal &ui) {
  if (ui.source->stale) {
    const auto text = espcontrol_i18n(std::string("Last forecast"));
    lv_label_set_display_text(ui.status, text.c_str());
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.status, false);
  } else espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.status, true);
}
inline void weather_daily_modal_reserve_columns(WeatherDailyModal &ui, size_t count) {
  if (ui.columns.size() == count) return;
  lv_obj_clean(ui.days);
  ui.columns.clear();
  ui.columns.reserve(count);
  if (ui.grid) {
    weather_daily_grid_create_columns(ui, count);
    return;
  }
  for (size_t i = 0; i < count; ++i) {
    auto *button = weather_daily_modal_container(ui.days, 1, 1);
    auto make = [&](const lv_font_t *font) { return weather_daily_label(button, font); };
    WeatherDailyModalColumn col{button, make(ui.font), make(ui.icon_font),
                                make(ui.temperature_font), make(ui.temperature_font),
                                make(ui.temperature_font), make(ui.status_icon),
                                i ? weather_daily_modal_container(ui.days, 1, 1) : nullptr};
    if (col.divider) lv_obj_set_style_bg_opa(col.divider, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_text_align(col.conditions, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    theme_set_content_foreground(col.day);
    theme_set_content_foreground(col.icon);
    theme_set_content_foreground(col.high);
    ui.columns.push_back(col);
  }
  // Draw the curves over the dividers so the temperature lines stay continuous.
  ui.graph = espcontrol::weather::ForecastGraphImage::create(ui.days);
}
inline void weather_daily_strip_refresh(WeatherDailyModal &ui, size_t count);
inline void weather_daily_refresh_modal() {
  auto &ui = weather_daily_modal();
  if (!ui.overlay || !weather_modal_context_current(ui.source)) return;
  lv_obj_set_style_text_color(ui.placeholder_icon, lv_color_hex(current_theme().text_primary), LV_PART_MAIN);
  lv_obj_set_style_text_color(ui.message, lv_color_hex(current_theme().text_muted), LV_PART_MAIN);
  const auto &forecast = ui.source->forecast;
  if (!forecast.count) {
    const char *status_key = ui.source->loading ? "Loading" : "Forecast unavailable";
    lv_label_set_display_text(ui.message, espcontrol_i18n(std::string(status_key)).c_str());
    lv_label_set_display_text(ui.placeholder_icon, ui.source->loading
      ? find_icon("Weather Cloudy Clock") : weather_icon_for_state("unavailable"));
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.message, false);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.placeholder_icon, false);
    if (!weather_modal_managed(ui.source) && !ui.columns.empty()) {
      lv_obj_clean(ui.days);
      ui.columns.clear();
      ui.graph = nullptr;
    }
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.days, true);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.status, true);
    return;
  }
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.message, true);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.placeholder_icon, true);
  const size_t count = std::min(ui.day_limit, forecast.count);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.days, false);
  weather_daily_modal_reserve_columns(ui, weather_modal_managed(ui.source) ? ui.day_limit : count);
  if (ui.grid) weather_daily_grid_refresh(ui, count);
  else weather_daily_strip_refresh(ui, count);
  lv_obj_set_style_text_color(ui.status, lv_color_hex(current_theme().text_muted), LV_PART_MAIN);
  weather_daily_modal_refresh_status(ui);
  if (!weather_modal_widgets_ready(ui.overlay)) weather_daily_hide_modal();
}
inline void weather_daily_strip_refresh(WeatherDailyModal &ui, size_t count) {
  const auto &forecast = ui.source->forecast;
  const int line = lv_font_get_line_height(ui.font);
  const int small = lv_font_get_line_height(ui.temperature_font);
  const int icon = lv_font_get_line_height(ui.icon_font);
  const int padding = ui.day_padding;
  // Fit whole cards across the strip, leaving room for wind and rainfall values.
  const int min_width = small * 7 + padding * 2;
  const int visible = std::max(1, (ui.row_width + ui.day_gap) / (min_width + ui.day_gap));
  const int tile_width = (ui.row_width + ui.day_gap) / visible - ui.day_gap;
  const int content_width = tile_width - padding * 2;
  const int row_height = std::max(line, static_cast<int>(lv_font_get_line_height(ui.status_icon)));
  const int details = 2 * row_height + ui.text_gap;
  const int title = lv_font_get_line_height(ui.day_font);
  const int fixed = title + icon + 2 * small + details + 20;
  // Fill the strip. On tall panels distribute excess height between rows
  // instead of growing the cached graph beyond its image height limit.
  const int height = ui.forecast_height;
  const int free_height = std::max(0, height - fixed);
  constexpr int max_graph_span = 360;
  const int gap = std::max(std::min(free_height / 10, line / 2), (free_height - max_graph_span + 4) / 5);
  const int graph_top = title + icon + small + 3 * gap + 10;
  const int span = free_height - 5 * gap;
  const int pitch = tile_width + ui.day_gap;
  const int strip_width = static_cast<int>(count) * pitch - ui.day_gap;
  int x = std::max(0, (ui.row_width - strip_width) / 2);
  const espcontrol::weather::ForecastGraph graph(forecast, pitch, span);
  const auto primary = lv_color_hex(current_theme().text_primary);
  const auto muted = lv_color_hex(current_theme().text_muted);
  // Keep readable high/low pairs even when the panel cannot allocate the mask.
  const bool plotted = ui.graph && span >= 12 &&
      ui.graph->update(graph, x + tile_width / 2, graph_top, primary);
  if (ui.graph) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(ui.graph->widget, !plotted);
  for (size_t i = 0; i < ui.columns.size(); ++i) {
    const auto &col = ui.columns[i];
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(col.button, i >= count);
    if (col.divider) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(col.divider, i >= count);
    if (i >= count) continue;
    if (col.divider) {
      lv_obj_set_style_bg_color(col.divider, muted, LV_PART_MAIN);
      lv_obj_set_size(col.divider, 1, height - 2 * gap);
      lv_obj_set_pos(col.divider, x - ui.day_gap / 2, gap);
    }
    const auto &day = forecast.days[i];
    lv_obj_set_size(col.button, tile_width, height);
    lv_obj_set_pos(col.button, x, 0);
    x += pitch;
    auto place = [&](lv_obj_t *label, int y, int h, const std::string &value) {
      lv_obj_set_size(label, content_width, h);
      lv_obj_set_pos(label, padding, y);
      lv_label_set_display_text(label, value.c_str());
    };
    // Keep the icon row aligned when a longer translation needs the body font.
    const auto date = weather_daily_date_label(day, forecast);
    lv_point_t measured;
    lv_text_get_size(&measured, date.c_str(), ui.day_font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const auto *heading = measured.x <= content_width ? ui.day_font : ui.font;
    const int heading_height = lv_font_get_line_height(heading);
    lv_obj_set_style_text_font(col.day, heading, LV_PART_MAIN);
    place(col.day, gap + (title - heading_height) / 2, heading_height, date);
    place(col.icon, title + 2 * gap, icon, weather_icon_for_state(day.condition));
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(col.low, !plotted);
    if (plotted) {
      auto degree = [&](float value) {
        return weather_daily_temperature(value, forecast.temperature_unit) + "°";
      };
      const int upper = graph.high[i] < 0 ? 0 : graph.high[i];
      const int lower = graph.low[i] < 0 ? span : graph.low[i];
      const bool reversed = day.low > day.high;
      place(col.high, graph_top + upper - small - 10, small, degree(reversed ? day.low : day.high));
      place(col.low, graph_top + lower + 10, small, degree(reversed ? day.high : day.low));
    } else {
      place(col.high, graph_top + (span - small) / 2, small,
            weather_daily_temperature_range(day, forecast.temperature_unit));
    }
    for (auto *label : {col.day, col.icon, col.high})
      lv_obj_set_style_text_color(label, primary, LV_PART_MAIN);
    lv_obj_set_style_text_color(col.low, muted, LV_PART_MAIN);
    lv_obj_set_style_text_color(col.symbols, muted, LV_PART_MAIN);
    lv_obj_set_style_text_color(col.conditions, primary, LV_PART_MAIN);
    weather_daily_modal_conditions(ui, col, day, tile_width, height - gap - details, row_height);
  }
}
inline void weather_daily_open_modal(WeatherDailyCard *card) {
  if (!card || !card->source || !card->owner) return;
  const size_t selected = weather_daily_selected_day(*card);
  if (card->view != WeatherForecastView::DAILY && selected >= card->source->forecast.count) return;
  auto shell = control_modal_open_shell(ControlModalKind::WEATHER_FORECAST,
    card->owner, 100, card->icon_font, weather_daily_hide_modal);
  if (!shell.overlay || !shell.panel) return;
  auto &ui = weather_daily_modal();
  ui.overlay = shell.overlay; ui.owner = card->owner; ui.source = card->source;
  ui.grid = weather_daily_grid_layout();
  if (ui.grid) ui.day_limit = 6;
  ui.day_font = card->day_font ? card->day_font : card->font;
  ui.font = card->font; ui.icon_font = card->icon_font; ui.temperature_font = card->temperature_font;
  ui.status_icon = card->status_icon ? card->status_icon : ui.icon_font;
  ++ui.source->users;
  set_clock_bar_modal_label(espcontrol_i18n(std::string("Weather")));
  const int top = shell.layout.back_size + shell.layout.inset;
  const int height = std::max(60, static_cast<int>(shell.layout.panel_h - shell.layout.inset) - top);
  const int icon_height = lv_font_get_line_height(ui.icon_font);
  const int text_height = lv_font_get_line_height(ui.font);
  const int small_height = lv_font_get_line_height(ui.temperature_font);
  ui.row_width = shell.content_w;
  ui.day_gap = weather_daily_day_gap(ui.font);
  if (!ui.grid) ui.day_gap /= 2;
  ui.forecast_height = height;
  ui.text_gap = std::max(4, text_height / 2);
  ui.body = weather_daily_modal_container(shell.panel, ui.row_width, height);
  lv_obj_align(ui.body, LV_ALIGN_TOP_MID, 0, top);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(shell.panel, false);
  ui.days = weather_daily_modal_container(ui.body, ui.row_width, ui.forecast_height);
  lv_obj_set_pos(ui.days, 0, 0);
  if (!ui.grid) {
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(ui.days, true);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(ui.days, true);
    lv_obj_set_scroll_dir(ui.days, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(ui.days, LV_SCROLLBAR_MODE_OFF);
  }
  // The stale notice shares the close-button row, so refreshing never shifts the graph.
  ui.status = weather_daily_label(shell.panel, ui.temperature_font);
  lv_obj_set_size(ui.status, ui.row_width - shell.layout.back_size - ui.gap, small_height);
  lv_obj_set_pos(ui.status, shell.layout.inset,
                 shell.layout.inset + (shell.layout.back_size - small_height) / 2);
  lv_obj_set_style_text_align(ui.status, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
  lv_obj_set_style_text_color(ui.status, lv_color_hex(current_theme().text_muted), LV_PART_MAIN);
  ui.placeholder_icon = weather_daily_label(ui.body, ui.icon_font);
  lv_obj_set_size(ui.placeholder_icon, icon_height, icon_height);
  lv_obj_set_pos(ui.placeholder_icon, 0, 0);
  lv_obj_set_style_text_align(ui.placeholder_icon, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
  ui.message = weather_daily_label(ui.body, ui.font);
  lv_obj_set_size(ui.message, ui.row_width, text_height);
  lv_obj_set_pos(ui.message, 0, icon_height + ui.gap);
  lv_obj_set_style_text_align(ui.message, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
  if (weather_modal_managed(ui.source)) weather_daily_modal_reserve_columns(ui, ui.day_limit);
  weather_daily_refresh_modal();
  if (ui.overlay && !weather_modal_widgets_ready(ui.overlay)) weather_daily_hide_modal();
}
