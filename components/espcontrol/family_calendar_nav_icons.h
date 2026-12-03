#pragma once

#include "lvgl.h"

namespace espcontrol::family_calendar::nav_icons {

// Material Symbols Outlined, opsz 24. Draw on a 24-unit grid so each device
// can use its modal icon size without allocating or resizing a bitmap.
// Source: https://fonts.google.com/icons, common/assets/fonts/material-symbols-LICENSE.txt
enum class Icon { BACK, LEFT, RIGHT, TODAY, DAY, MULTI_DAY, MONTH };

inline void draw(lv_layer_t *layer, const lv_area_t &box, int size, Icon icon, lv_color_t color) {
  const int left = box.x1 + (lv_area_get_width(&box) - size) / 2;
  const int top = box.y1 + (lv_area_get_height(&box) - size) / 2;
  const auto px = [size](int n) { return (n * size + 12) / 24; };
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.color = color;
  line.width = px(2);
  const auto stroke = [&](int x1, int y1, int x2, int y2) {
    line.p1 = {left + px(x1), top + px(y1)};
    line.p2 = {left + px(x2), top + px(y2)};
    lv_draw_line(layer, &line);
  };
  if (icon == Icon::BACK || icon == Icon::LEFT || icon == Icon::RIGHT) {
    const bool back = icon == Icon::BACK;
    const int tip = back ? 9 : icon == Icon::LEFT ? 5 : 19;
    const int tail = tip + (icon == Icon::RIGHT ? -6 : 6);
    line.round_start = line.round_end = true;
    stroke(tail, 6, tip, 12);
    stroke(tip, 12, tail, 18);
    if (!back) stroke(tip, 12, icon == Icon::LEFT ? 19 : 5, 12);
    return;
  }

  const bool day = icon == Icon::DAY;
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.bg_opa = LV_OPA_TRANSP;
  rect.border_color = color;
  rect.border_width = px(2);
  rect.radius = px(2);
  if (icon == Icon::TODAY) {
    const lv_area_t calendar{left + px(3), top + px(4), left + px(21) - 1, top + px(22) - 1};
    lv_draw_rect(layer, &rect, &calendar);
    stroke(7, 2, 7, 5);
    stroke(17, 2, 17, 5);
    stroke(4, 9, 20, 9);
    return;
  }
  const lv_area_t outline{left + px(day ? 3 : 2), top + px(day ? 7 : 4),
                          left + px(day ? 21 : 22) - 1, top + px(day ? 17 : 20) - 1};
  lv_draw_rect(layer, &rect, &outline);
  if (day) {
    stroke(3, 4, 21, 4);
    stroke(3, 20, 21, 20);
  } else if (icon == Icon::MONTH) {
    stroke(3, 12, 21, 12);
    stroke(9, 5, 9, 19);
    stroke(15, 5, 15, 19);
  } else {
    stroke(7, 5, 7, 19);
    stroke(12, 5, 12, 19);
    stroke(17, 5, 17, 19);
  }
}

}  // namespace espcontrol::family_calendar::nav_icons
