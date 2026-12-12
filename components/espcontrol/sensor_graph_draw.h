#pragma once

#include "lvgl.h"
#include "sensor_graph.h"
#include <cstdio>

namespace espcontrol::pages {

// Draw in the measured gap so translated titles, wrapped labels and large digits
// always win. Submit line segments directly to LVGL, with no bitmap per graph.
inline void draw_sensor_graph(lv_layer_t* layer, const SensorGraph& graph, lv_area_t box,
                              unsigned precision, const lv_font_t* font, lv_color_t text,
                              lv_color_t ink) {
  double low, high;
  if (!graph.range(low, high, precision)) return;
  const int height = lv_area_get_height(&box);
  const int width = lv_area_get_width(&box);
  if (height < 14 || width < 36) return;
  const int stroke = height > 80 ? 3 : 2;
  box.x1 += stroke;
  box.x2 -= stroke;
  box.y1 += stroke + 1;
  box.y2 -= stroke + 1;
  const int fh = font ? font->line_height : 0;
  const bool axes = fh && height >= 5 * fh && width >= 10 * fh;
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  const auto segment = [&](int x, int y, int x2, int y2) {
    line.p1.x = x;
    line.p1.y = y;
    line.p2.x = x2;
    line.p2.y = y2;
    lv_draw_line(layer, &line);
  };
  if (axes) {
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = font;
    label.color = text;
    label.opa = LV_OPA_80;
    label.text_local = 1;
    const auto caption = [&](int x, int y, int w, const char* str, lv_text_align_t align) {
      label.align = align;
      label.text = str;
      lv_area_t area{x, y, x + w - 1, y + fh - 1};
      lv_draw_label(layer, &label, &area);
    };
    const int margin = 4 * fh;
    const int start = box.x1;
    box.x1 += margin;
    box.y1 += fh / 2;
    box.y2 -= fh * 3 / 2;
    line.color = text;
    line.width = 1;
    line.opa = LV_OPA_20;
    char buffer[32];
    for (int i = 0; i <= 2; ++i) {
      const int y = box.y2 - (box.y2 - box.y1) * i / 2;
      const double value = low + (high - low) * i / 2;
      const int length = std::snprintf(buffer, sizeof(buffer), "%.*f", static_cast<int>(precision), value);
      if (length > 0 && length <= 7)
        caption(start, y - fh / 2, margin - 6, buffer, LV_TEXT_ALIGN_RIGHT);
      segment(box.x1, y, box.x2, y);
    }
    const auto minutes = graph.visible_minutes();
    const bool whole_hours = minutes % 60 == 0;
    std::snprintf(buffer, sizeof(buffer), whole_hours ? "-%uh" : "-%um", whole_hours ? minutes / 60 : minutes);
    caption(box.x1, box.y2 + 4, margin, buffer, LV_TEXT_ALIGN_LEFT);
    caption(box.x2 - margin, box.y2 + 4, margin, whole_hours ? "0h" : "0m", LV_TEXT_ALIGN_RIGHT);
  }
  const auto y_at = [&](double v) {
    const double ratio = std::clamp((v - low) / (high - low), 0., 1.);
    return box.y2 - static_cast<int>(std::lround(ratio * (box.y2 - box.y1)));
  };
  const int baseline = y_at(0);
  const int intervals = static_cast<int>(graph.visible_intervals());
  line.color = ink;
  line.opa = LV_OPA_COVER;
  line.width = stroke;
  if (graph.settings.bars) {
    line.width = std::max<int>(1, lv_area_get_width(&box) / (intervals + 1) - 2);
    box.x1 += line.width / 2;
    box.x2 -= line.width / 2;
  }
  const int span = box.x2 - box.x1;
  line.round_start = line.round_end = !graph.settings.bars;
  int last_x = 0, last_y = 0;
  bool connected = false;
  for (unsigned age = 0; age <= graph.used; ++age) {
    const float v = graph.point(age);
    if (!std::isfinite(v)) {
      connected = false;
      continue;
    }
    const int x = box.x2 - static_cast<int>(age) * span / intervals;
    const int y = y_at(v);
    if (graph.settings.bars) {
      segment(x, y, x, y == baseline ? y + 1 : baseline);
    } else {
      if (connected) segment(last_x, last_y, x, y);
      if (!age || (!connected && !std::isfinite(graph.point(age + 1)))) {
        line.width = stroke * 2;
        segment(x - 1, y, x, y);
        line.width = stroke;
      }
    }
    connected = true;
    last_x = x;
    last_y = y;
  }
}
}  // namespace espcontrol::pages
