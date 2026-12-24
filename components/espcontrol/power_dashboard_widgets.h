#pragma once

// Included after PowerFlowUi. Draw rings on the existing nodes so they do not
// introduce a canvas, an extra object tree or a mask around the text.
inline void power_ring_draw(lv_event_t *event) {
  auto &ui = power_flow_ui();
  auto *node = static_cast<lv_obj_t *>(lv_event_get_target(event));
  size_t i = 0;
  while (i < 4 && ui.nodes[i] != node) ++i;
  if (!ui.card || i == 4) return;
  lv_area_t box;
  lv_obj_get_coords(node, &box);
  lv_draw_arc_dsc_t ring;
  lv_draw_arc_dsc_init(&ring);
  ring.center = {(box.x1+box.x2+1)/2, (box.y1+box.y2+1)/2};
  ring.radius = lv_obj_get_width(node)/2;
  ring.width = std::max<int>(3, ring.radius/19);
  ring.color = lv_obj_get_style_text_color(ui.icons[i], LV_PART_MAIN);
  ring.start_angle = 0;
  ring.end_angle = 360;
  const bool level = i == 3 && ui.card->has_soc && ui.card->battery_soc.valid();
  ring.opa = level || !ui.card->calculation.nodes[i].valid() ? 70 : LV_OPA_COVER;
  lv_draw_arc(lv_event_get_layer(event), &ring);
  if (level && ui.card->battery_soc.value > 0) {
    ring.opa = LV_OPA_COVER;
    ring.start_angle = 270;
    ring.end_angle = 270 + std::lround(ui.card->battery_soc.value * 3.6);
    ring.rounded = 1;
    lv_draw_arc(lv_event_get_layer(event), &ring);
  }
}

// Grid is on the left of Home, so imports point right. Battery is below
// Home, so charging points down. Draw these even without a charge sensor.
inline void power_node_direction(lv_event_t *event) {
  using espcontrol::power::Status;
  auto &ui = power_flow_ui();
  if (!ui.card) return;
  auto *object = static_cast<lv_obj_t *>(lv_event_get_target(event));
  const bool grid = object == ui.grid_arrow;
  const auto status = grid ? ui.grid_status : ui.battery_status;
  if (status == Status::IDLE || status == Status::UNAVAILABLE) return;
  lv_area_t box;
  lv_obj_get_coords(object, &box);
  const int x = (box.x1 + box.x2)/2, y = (box.y1 + box.y2)/2;
  const int r = (box.y2-box.y1)/3;
  const int d = status == Status::CHARGING || status == Status::IMPORTING ? r : -r;
  lv_draw_line_dsc_t arrow;
  lv_draw_line_dsc_init(&arrow);
  arrow.color = lv_obj_get_style_text_color(ui.icons[grid ? 2 : 3], LV_PART_MAIN);
  if (status == Status::CHARGING) arrow.opa = ui.charge_opacity;
  arrow.round_start = arrow.round_end = 1;
  arrow.width = std::max(2,r/4);
  arrow.p1 = {grid ? x+d : x, grid ? y : y+d};
  for (int side=-1; side<=1; ++side) {
    const int wing = side*r*3/4, shaft = side ? d/4 : -d;
    arrow.p2 = {x+(grid ? shaft : wing), y+(grid ? wing : shaft)};
    lv_draw_line(lv_event_get_layer(event),&arrow);
  }
}

// Use the existing modal loop. Only the small moving dots and charging
// arrow need repainting, with no timers or callbacks surviving dismissal.
inline void power_flow_animate(uint32_t now, bool layout = false) {
  auto &ui = power_flow_ui();
  if (!ui.card || ui.tab || !ui.flowing) return;
  const uint32_t elapsed = now - ui.tick;
  if (!layout && elapsed < 33) return;
  ui.tick = now;
  if (!lv_obj_is_visible(ui.area)) return;
  // Never jump across a route after waking or returning from a report.
  const uint32_t step = layout ? 0 : std::min<uint32_t>(elapsed, 100);
  for (size_t i = 0; i < 7; ++i) {
    if (!ui.card->calculation.edge_active(static_cast<espcontrol::power::Edge>(i))) continue;
    auto &path = ui.paths[i];
    auto &motion = path.motion;
    if (motion.length < 1) continue;
    // Keep the arrowhead readable even when a pulse reaches its destination.
    const float travel = motion.length - std::min(ui.arrow_clearance, motion.length * .35f);
    motion.distance += step * ui.pixels_per_ms;
    if (motion.distance >= travel) motion.distance = std::fmod(motion.distance, travel);
    const auto p = motion.position(path.points, path.arc);
    lv_obj_set_pos(ui.dots[i], std::lround(p.x) - 5, std::lround(p.y) - 5);
    // Fade into each node instead of jumping visibly from end to start.
    const float end = std::min(motion.distance, travel - motion.distance);
    const auto opacity = uint8_t(255 * std::min(1.f, end / std::min(14.f, travel * .25f)));
    if (opacity != path.opacity) {
      path.opacity = opacity;
      lv_obj_set_style_bg_opa(ui.dots[i], opacity, LV_PART_MAIN);
    }
  }
  if (ui.battery_arrow && ui.battery_status == espcontrol::power::Status::CHARGING) {
    ui.charge_ms = (ui.charge_ms + step) % 2600;
    const float t = std::abs(int(ui.charge_ms) - 1300) / 1300.f;
    const auto opacity = uint8_t(160 + 95 * t * t * (3 - 2 * t));
    if (opacity != ui.charge_opacity) {
      ui.charge_opacity = opacity;
      lv_obj_invalidate(ui.battery_arrow);
    }
  }
}

inline lv_color_t power_report_color(uint8_t id) {
  const auto &ui = power_flow_ui();
  const auto &theme = current_theme();
  const auto color = espcontrol::power::accent(ui.card->palette.colors[id], theme.surface_card, theme.text_primary);
  return lv_color_hex(display_correct_color(color, ui.card->display));
}

// Up to four daily totals share the space. A lone reading fills its row.
struct PowerReportLayout {
  struct Panel { int x, y, w, h; };
  int w, h, gap, count;
  explicit PowerReportLayout(const PowerFlowUi &ui)
      : w(lv_obj_get_width(ui.report)), h(lv_obj_get_height(ui.report)),
        gap(std::clamp(std::min(w,h)/34, 6, 16)), count(std::max(1, int(ui.card->report.count))) {}
  Panel panel(int i) const {
    if (count == 1) return {0,0,w,h};
    if (h > w) {
      const int height = (h-(count-1)*gap)/count;
      return {0, i*(height+gap), w, height};
    }
    const int width = count == 3 && i == 2 ? w : (w-gap)/2;
    const int height = count == 2 ? h : (h-gap)/2;
    return {i%2 ? w-width : 0, i >= 2 ? h-height : 0, width, height};
  }
};

inline void power_report_draw(lv_event_t *event) {
  const auto &ui = power_flow_ui();
  if (!ui.card || !ui.tab) return;
  const PowerReportLayout g(ui);
  lv_area_t box;
  lv_obj_get_coords(ui.report, &box);
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.bg_color = lv_color_hex(theme_display_color(current_theme().surface_card));
  rect.bg_opa = LV_OPA_COVER;
  rect.radius = std::min(ui.card->radius, g.h/8);
  for (int i = 0; i < g.count; ++i) {
    const auto p = g.panel(i);
    lv_area_t bounds{box.x1+p.x, box.y1+p.y, box.x1+p.x+p.w-1, box.y1+p.y+p.h-1};
    lv_draw_rect(lv_event_get_layer(event), &rect, &bounds);
  }
}

inline int power_report_layout_tabs(ControlModalLayout layout, bool large) {
  auto &ui = power_flow_ui();
  // On five-column displays only the diagram changes tabs. Keep the native
  // Back card and the live sidebar outside the tab row.
  layout.panel_w = lv_obj_get_content_width(ui.diagram);
  auto tabs = control_modal_calc_tab_layout(layout, 2, true, !large);
  if (large) {
    lv_area_t diagram, panel;
    lv_obj_get_content_coords(ui.diagram, &diagram);
    lv_obj_get_content_coords(ui.shell.panel, &panel);
    tabs.row_left += diagram.x1 - panel.x1;
  }
  control_modal_apply_tab_row(ui.tab_row, layout, tabs, display_main_width_percent(ui.card->display));
  for (int i = 0; i < 2; ++i)
    control_modal_layout_tab_button(ui.tabs[i], layout, tabs, i, ui.tab == i);
  const int top = control_modal_calc_content_layout(layout, tabs, true).top;
  return large ? std::max(0, top - ui.card->card_pad) : top;
}

inline void power_report_refresh(bool restyle) {
  auto &ui = power_flow_ui();
  if (!ui.report || !ui.card) return;
  const auto &theme = current_theme();
  const auto *font = display_small_text_font(ui.card->display, ui.card->label_font);
  if (!font) font = ui.card->label_font;
  const int h = font->line_height;
  if (restyle) {
    lv_obj_set_style_bg_color(ui.tab_row, lv_color_hex(theme_display_color(theme.surface_primary)), LV_PART_MAIN);
    for (int i = 0; i < 2; ++i) {
      lv_obj_set_style_bg_opa(ui.tabs[i], ui.tab == i ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);
      theme_restyle_tab(ui.tabs[i], theme);
    }
    power_flow_set_visible(ui.report,ui.tab != 0);
  }
  if (!ui.tab) return;
  const auto &report = ui.card->report;
  const PowerReportLayout g(ui);
  if (g.h <= g.gap || g.w <= g.gap) return;
  lv_obj_invalidate(ui.report);
  int count = 0;
  const auto label = [&](const char *text, int x, int y, int width, lv_color_t color, const lv_font_t *face) {
    auto *object = count < int(lv_obj_get_child_count(ui.report)) ? lv_obj_get_child(ui.report,count) :
        power_flow_label(ui.report,face);
    if (!object) return;
    ++count;
    power_flow_set_visible(object,true);
    lv_obj_set_style_text_font(object,face,LV_PART_MAIN);
    lv_obj_set_style_text_color(object,color,LV_PART_MAIN);
    lv_obj_set_style_text_align(object,LV_TEXT_ALIGN_CENTER,LV_PART_MAIN);
    lv_obj_set_size(object,width,face->line_height);
    lv_obj_set_pos(object,x,y);
    lv_label_set_long_mode(object,LV_LABEL_LONG_DOT);
    power_set_text(object,text);
  };
  using namespace espcontrol::power;
  const auto muted = lv_color_hex(theme.text_muted);
  const auto *body = display_volume_label_font(ui.card->display, font);
  const auto *title = display_media_title_font_or(ui.card->display,body);
  if (!report.count)
    label(espcontrol_i18n("Unavailable"), 0, (g.h-h)/2, g.w, muted, font);
  for (size_t i = 0; i < report.count; ++i) {
    const auto p = g.panel(i);
    const auto &item = report.items[i];
    char value[32];
    if (item.summary == COST) {
      std::snprintf(value,sizeof(value),"%.2f %s",item.value,report.currency);
    } else if (item.summary == SELF || item.summary == WATER) {
      std::snprintf(value,sizeof(value),"%.0f%s",item.value,item.summary == SELF ? "%" : " L");
    } else {
      // Keep small totals legible without adding trailing zeroes to every tile.
      std::snprintf(value,sizeof(value),item.value < 1 ? "%.2f" : "%.1f",item.value);
      size_t n = std::strlen(value);
      while (n && value[n-1] == '0') --n;
      if (n && value[n-1] == '.') --n;
      std::snprintf(value+n,sizeof(value)-n," %s",item.summary == GAS ? "m³" : "kWh");
    }
    const int width = p.w - g.gap*2, x = p.x + g.gap;
    const auto fits = [&](const lv_font_t *face) {
      return face && face->line_height+h+g.gap <= p.h && power_flow_text_width(value,face) <= width;
    };
    const auto *face = fits(title) ? title : fits(body) ? body : font;
    const int y = p.y + (p.h-h-g.gap-face->line_height)/2;
    label(espcontrol_i18n(item.name), x, y, width, muted, font);
    label(value, x, y+h+g.gap, width, power_report_color(item.summary), face);
  }
  for (; count < int(lv_obj_get_child_count(ui.report)); ++count)
    power_flow_set_visible(lv_obj_get_child(ui.report,count),false);
}
inline bool power_report_create() {
  auto &ui = power_flow_ui();
  ui.tab_row = control_modal_create_tab_row(ui.shell.panel);
  if (!ui.tab_row) return false;
  const char *icons[] = {"Flash", "Power Today Tab"};
  const auto *font = display_icon_font(ui.card->display);
  for (int i = 0; i < 2; ++i) {
    auto *tab = control_modal_create_flat_icon_button(ui.tab_row, find_icon(icons[i]), font,
      theme_display_color(current_theme().surface_primary), LV_OPA_TRANSP);
    if (!tab || !control_modal_icon_label(tab)) return false;
    ui.tabs[i] = tab;
    lv_obj_add_event_cb(tab, [](lv_event_t *event) {
      auto &live = power_flow_ui();
      if (!live.card) return;
      for (int j = 0; j < 2; ++j) {
        if (live.tabs[j] != lv_event_get_target(event) || live.tab == j) continue;
        live.tab = j;
        power_report_layout_tabs(control_modal_calc_layout(display_main_width_percent(live.card->display)),
                                 live.grid.large && live.back_area);
        lv_obj_update_layout(live.report);
        power_report_refresh(true);
        power_flow_update(live.card);
        break;
      }
    }, LV_EVENT_PRESSED, nullptr);
  }
  ui.report = lv_obj_create(ui.shell.panel);
  if (!ui.report) return false;
  lv_obj_remove_style_all(ui.report);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE>(ui.report,false);
  lv_obj_add_event_cb(ui.report,power_report_draw,LV_EVENT_DRAW_MAIN,nullptr);
  return true;
}
