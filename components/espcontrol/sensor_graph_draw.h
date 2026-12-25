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
  // Partial refreshes replay this callback for each strip of the display.
  // Cull before LVGL allocates a draw task and copies any local label text.
  const auto& clip = layer->_clip_area;
  const auto visible = [&](int x1, int y1, int x2, int y2) {
    return x1 <= clip.x2 && x2 >= clip.x1 && y1 <= clip.y2 && y2 >= clip.y1;
  };
  const int height = lv_area_get_height(&box);
  const int width = lv_area_get_width(&box);
  if (height < 14 || width < 36 || !visible(box.x1, box.y1, box.x2, box.y2)) return;
  double low, high;
  if (!graph.range(low, high, precision)) return;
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
    const int radius = line.width / 2;
    if (!visible(std::min(x, x2) - radius, std::min(y, y2) - radius,
                 std::max(x, x2) + radius, std::max(y, y2) + radius)) return;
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
    const auto caption = [&](int x, int y, int w, lv_text_align_t align, const char* format, auto... args) {
      const lv_area_t area{x, y, x + w - 1, y + fh - 1};
      if (!visible(area.x1, area.y1, area.x2, area.y2)) return;
      char buffer[32];
      const int length = std::snprintf(buffer, sizeof(buffer), format, args...);
      if (length <= 0 || length > 7) return;
      label.align = align;
      label.text = buffer;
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
    for (int i = 0; i <= 2; ++i) {
      const int y = box.y2 - (box.y2 - box.y1) * i / 2;
      const double value = low + (high - low) * i / 2;
      caption(start, y - fh / 2, margin - 6, LV_TEXT_ALIGN_RIGHT, "%.*f", static_cast<int>(precision), value);
      segment(box.x1, y, box.x2, y);
    }
    const auto minutes = graph.visible_minutes();
    const bool whole_hours = minutes % 60 == 0;
    caption(box.x1, box.y2 + 4, margin, LV_TEXT_ALIGN_LEFT, whole_hours ? "-%uh" : "-%um",
            whole_hours ? minutes / 60 : minutes);
    caption(box.x2 - margin, box.y2 + 4, margin, LV_TEXT_ALIGN_RIGHT, "%s", whole_hours ? "0h" : "0m");
  }
  const double scale = (box.y2 - box.y1) / (high - low);
  const auto y_at = [&](double v) {
    return box.y2 - static_cast<int>(std::lround((std::clamp(v, low, high) - low) * scale));
  };
  const int baseline = graph.settings.bars ? y_at(0) : 0;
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
  const auto x_at = [&](unsigned age) { return box.x2 - static_cast<int>(age) * span / intervals; };
  line.round_start = line.round_end = !graph.settings.bars;
  int last_x = 0, last_y = 0;
  bool connected = false;
  for (unsigned age = 0; age <= graph.used; ++age) {
    const float v = graph.point(age);
    if (!std::isfinite(v)) {
      connected = false;
      continue;
    }
    const int x = x_at(age);
    const int y = y_at(v);
    if (graph.settings.bars) {
      segment(x, y, x, y == baseline ? y + 1 : baseline);
      continue;
    }
    if (connected) segment(last_x, last_y, x, y);
    if (!age || (!connected && !std::isfinite(graph.point(age + 1)))) {
      line.width = stroke * 2;
      segment(x - 1, y, x, y);
      line.width = stroke;
    }
    // A steady reading is one horizontal line. Stop at every change or gap.
    const unsigned first = age;
    while (age < graph.used && graph.point(age + 1) == v) ++age;
    last_x = age == first ? x : x_at(age);
    if (last_x != x) segment(x, y, last_x, y);
    connected = true;
    last_y = y;
  }
}
}  // namespace espcontrol::pages
