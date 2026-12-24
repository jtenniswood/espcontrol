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

inline void power_battery_direction(lv_event_t *event) {
  auto &ui = power_flow_ui();
  if (!ui.card || !ui.battery_arrow) return;
  auto *object = ui.details[3];
  lv_area_t box;
  lv_obj_get_coords(object, &box);
  const int x = (box.x1 + box.x2)/2, y = (box.y1 + box.y2)/2;
  const int r = (box.y2-box.y1)/3;
  const int dy = ui.battery_status == espcontrol::power::Status::CHARGING ? r : -r;
  lv_draw_line_dsc_t arrow;
  lv_draw_line_dsc_init(&arrow);
  arrow.color = lv_obj_get_style_text_color(object,LV_PART_MAIN);
  if (ui.battery_status == espcontrol::power::Status::CHARGING) arrow.opa = ui.charge_opacity;
  arrow.round_start = arrow.round_end = 1;
  arrow.width = std::max(2,r/4);
  arrow.p1 = {x,y+dy};
  for (int side=-1; side<=1; ++side) {
    arrow.p2 = {x+side*r*3/4, side ? y+dy/4 : y-dy};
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
      lv_obj_invalidate(ui.details[3]);
    }
  }
}

inline lv_color_t power_report_color(uint8_t id) {
  const auto &ui = power_flow_ui();
  return lv_color_hex(display_correct_color(espcontrol::power::accent(id, current_theme().background == 0),
                                             ui.card->display));
}

inline void power_report_draw(lv_event_t *event) {
  auto &ui = power_flow_ui();
  if (!ui.card || !ui.tab || ui.tab == 3) return;
  if (ui.tab == 1) {
    // A single share bar links self-sufficiency with its grid complement.
    const auto share = ui.card->report.today[6];
    if (!share.valid()) return;
    lv_area_t bounds;
    lv_obj_get_coords(ui.report,&bounds);
    const int left = bounds.x1+16, right = bounds.x2-16;
    const int split = left + std::lround((right-left)*share.value/100);
    for (int i=0; i<2; ++i) {
      lv_draw_line_dsc_t part;
      lv_draw_line_dsc_init(&part);
      part.width = 6;
      part.color = power_report_color(i ? 2 : 5);
      part.p1 = {i ? split : left, bounds.y2-10};
      part.p2 = {i ? right : split, bounds.y2-10};
      if (part.p2.x > part.p1.x) lv_draw_line(lv_event_get_layer(event),&part);
    }
    return;
  }
  const auto &week = ui.card->report.week;
  lv_area_t box;
  lv_obj_get_coords(ui.report,&box);
  double max = 0.1;
  for (const auto &r : week) if (r.valid()) max = std::max(max,r.value);
  const int width = box.x2-box.x1+1, row = (box.y2-box.y1+1)/8;
  for (int i=0; i<14; ++i) {
    if (!week[i].valid()) continue;
    lv_draw_line_dsc_t bar;
    lv_draw_line_dsc_init(&bar);
    bar.color = power_report_color(i%2 ? 0 : 1);
    bar.width = std::max(2,row/6);
    bar.round_start = bar.round_end = 1;
    bar.p1 = {box.x1+width/5,box.y1+(i/2+1)*row+row*(i%2 ? 5 : 3)/8};
    bar.p2 = {bar.p1.x + 1 + static_cast<int>(width*.39*week[i].value/max),bar.p1.y};
    lv_draw_line(lv_event_get_layer(event),&bar);
  }
}

inline int power_report_layout_tabs(ControlModalLayout layout, bool large) {
  auto &ui = power_flow_ui();
  // On five-column displays only the diagram changes tabs. Keep the native
  // Back card and the live sidebar outside the tab row.
  layout.panel_w = lv_obj_get_content_width(ui.diagram);
  auto tabs = control_modal_calc_tab_layout(layout, 4, true, !large);
  if (large) {
    lv_area_t diagram, panel;
    lv_obj_get_content_coords(ui.diagram, &diagram);
    lv_obj_get_content_coords(ui.shell.panel, &panel);
    tabs.row_left += diagram.x1 - panel.x1;
  }
  control_modal_apply_tab_row(ui.tab_row, layout, tabs, display_main_width_percent(ui.card->display));
  for (int i = 0; i < 4; ++i)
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
    for (int i = 0; i < 4; ++i) {
      lv_obj_set_style_bg_opa(ui.tabs[i], ui.tab == i ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);
      theme_restyle_tab(ui.tabs[i], theme);
    }
    power_flow_set_visible(ui.report,ui.tab != 0);
  }
  if (!ui.tab) return;
  const auto &report = ui.card->report;
  const int w = lv_obj_get_width(ui.report), height = lv_obj_get_height(ui.report);
  if (w <= 0 || height <= 0) return;
  int count = 0;
  auto label = [&](const std::string &s, int x, int y, int width, lv_color_t color, bool emphasis = false) {
    const auto *face = emphasis ? display_volume_label_font(ui.card->display, font) : font;
    if (!face || power_flow_text_width(s.c_str(),face) > width) face = font;
    auto *object = count < int(lv_obj_get_child_count(ui.report)) ? lv_obj_get_child(ui.report,count) :
        power_flow_label(ui.report,face);
    if (!object) return;
    ++count;
    power_flow_set_visible(object,true);
    lv_obj_set_style_text_font(object,face,LV_PART_MAIN);
    lv_obj_set_style_text_color(object,color,LV_PART_MAIN);
    lv_obj_set_size(object,width,face->line_height);
    lv_obj_set_pos(object,x,y-face->line_height/2);
    lv_label_set_long_mode(object,LV_LABEL_LONG_DOT);
    power_set_text(object,s);
  };
  const auto muted = lv_color_hex(theme.text_muted);
  const auto number = [](espcontrol::power::Reading r, const char *format) {
    char text[24];
    if (!r.valid()) return std::string("—");
    std::snprintf(text,sizeof(text),format,r.value);
    return std::string(text);
  };
  if (ui.tab == 2) {
    const int row = height/8;
    label("kWh",0,row/2,w/5,muted);
    label(espcontrol_i18n("Home"),w*3/5,row/2,w/5,power_report_color(1));
    label(espcontrol_i18n("Solar"),w*4/5,row/2,w/5,power_report_color(0));
    for (int i=0; i<7; ++i) {
      const int y = (i+1)*row+row/2;
      label(i == 6 ? espcontrol_i18n("Today") : std::to_string(i-6)+"d",0,y,w/5,muted);
      for (int j=0; j<2; ++j)
        label(number(report.week[i*2+j],"%.1f"),w*(3+j)/5,y,w/5,power_report_color(1-j));
    }
    lv_obj_invalidate(ui.report);
  } else {
    const bool costs = ui.tab == 3;
    const char *names[] = {"Home","Solar","Imported","Exported","Charged","Discharged","Self-sufficiency","Low-carbon","Water","Gas"};
    const char *prices[] = {"Import cost","Export credit","Est. savings","Yesterday","Net today"};
    const uint8_t colors[] = {1,0,2,2,3,3,5,6,7,8};
    const int row = (height-(!costs && report.today[6].valid() ? 18 : 0))/(costs ? 3 : 5);
    lv_obj_invalidate(ui.report);
    for (int i=0; i<(costs ? 5 : 10); ++i) {
      const int cell = costs && i == 4 ? w : w/2;
      const int x = (i%2)*cell, y = (i/2)*row+row/2;
      const auto accent = power_report_color(costs ? 4 : colors[i]);
      auto reading = report.today[i];
      if (costs) {
        reading = i < 4 ? report.cost[i] : espcontrol::power::Reading{};
        if (i == 4 && report.cost[0].valid() && report.cost[1].valid())
          reading = {report.cost[0].value-report.cost[1].value, espcontrol::power::ReadingValidity::VALID};
      }
      const auto value = number(reading, costs ? "%.2f" : i == 6 ? "%.0f%%" :
          i == 8 ? "%.0f L" : i == 9 ? "%.2f m³" : "%.2f kWh");
      label(espcontrol_i18n(costs ? prices[i] : names[i]),x,y-h/2-2,cell,muted);
      label(costs && reading.valid() ? value+" "+report.currency : value,x,y+h/2+2,cell,accent,row > 2*h+10);
    }
  }
  for (; count < int(lv_obj_get_child_count(ui.report)); ++count)
    power_flow_set_visible(lv_obj_get_child(ui.report,count),false);
}
inline bool power_report_create() {
  auto &ui = power_flow_ui();
  ui.tab_row = control_modal_create_tab_row(ui.shell.panel);
  if (!ui.tab_row) return false;
  const char *icons[] = {"Flash", "Power Today Tab", "Power History Tab", "Power Costs Tab"};
  const auto *font = display_icon_font(ui.card->display);
  for (int i = 0; i < 4; ++i) {
    auto *tab = control_modal_create_flat_icon_button(ui.tab_row, find_icon(icons[i]), font,
      theme_display_color(current_theme().surface_primary), LV_OPA_TRANSP);
    if (!tab || !control_modal_icon_label(tab)) return false;
    ui.tabs[i] = tab;
    lv_obj_add_event_cb(tab, [](lv_event_t *event) {
      auto &live = power_flow_ui();
      if (!live.card) return;
      for (int j = 0; j < 4; ++j) {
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
