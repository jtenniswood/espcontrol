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
  return lv_color_hex(display_correct_color(espcontrol::power::accent(id, current_theme().background == 0),
                                             ui.card->display));
}

// All reports share two headline panels. Draw the passive backgrounds on
// the report itself so switching views can reuse one shallow pool of labels.
struct PowerReportLayout {
  int w, h, gap, pad, col, top, body_y, body_h;
  explicit PowerReportLayout(lv_obj_t *report) {
    w = lv_obj_get_width(report);
    h = lv_obj_get_height(report);
    gap = std::clamp(std::min(w,h)/34, 6, 16);
    pad = gap + gap/2;
    col = (w-gap)/2;
    top = (h-2*gap)/3;
    body_y = top + gap;
    body_h = h - body_y;
  }
  int left(int i) const { return i%2 ? w-col : 0; }
  int day_y(int i) const { return body_y + gap + (2*i+1)*(body_h-2*gap)/14; }
};

inline void power_report_draw(lv_event_t *event) {
  auto &ui = power_flow_ui();
  if (!ui.card || !ui.tab) return;
  const PowerReportLayout g(ui.report);
  if (g.top <= 0) return;
  lv_area_t box;
  lv_obj_get_coords(ui.report, &box);
  auto *layer = lv_event_get_layer(event);
  const auto &theme = current_theme();
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.bg_color = lv_color_hex(theme_display_color(theme.surface_card));
  rect.bg_opa = LV_OPA_COVER;
  rect.radius = std::min(ui.card->radius, g.top/4);
  const auto panel = [&](int x, int y, int w, int h) {
    lv_area_t bounds{box.x1+x, box.y1+y, box.x1+x+w-1, box.y1+y+h-1};
    lv_draw_rect(layer, &rect, &bounds);
  };
  for (int i=0; i<2; ++i) panel(g.left(i), 0, g.col, g.top);
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  const auto rule = [&](int x, int y, int width, lv_color_t color, int weight) {
    if (width <= 0) return;
    line.p1 = {box.x1+x, box.y1+y};
    line.p2 = {box.x1+x+width, box.y1+y};
    line.color = color;
    line.width = weight;
    lv_draw_line(layer, &line);
  };
  const auto divider = lv_color_hex(theme_display_color(theme.surface_sensor));
  const auto &report = ui.card->report;
  if (ui.tab == 1) {
    for (int i=0; i<4; ++i) {
      const int x = g.left(i), y = (1+i/2)*g.body_y;
      panel(x, y, g.col, g.top);
      rule(x+g.pad, y+g.top/2, g.col-2*g.pad, divider, 1);
    }
    if (report.today[6].valid()) {
      const int width = g.col-2*g.pad, y = 2*g.body_y+g.top/2;
      const int split = std::lround(width*report.today[6].value/100);
      rule(g.pad, y, split, power_report_color(5), 4);
      rule(g.pad+split, y, width-split, power_report_color(2), 4);
    }
    return;
  }
  panel(0, g.body_y, g.w, g.body_h);
  if (ui.tab == 3) {
    for (int i=1; i<3; ++i) rule(g.pad, g.body_y+i*g.body_h/3, g.w-2*g.pad, divider, 1);
    return;
  }
  double peak = 0.1;
  for (const auto &value : report.week) if (value.valid()) peak = std::max(peak,value.value);
  const int row = (g.body_h-2*g.gap)/7;
  line.round_start = line.round_end = 1;
  for (int i=0; i<14; ++i) {
    const auto &value = report.week[i];
    if (!value.valid() || value.value == 0) continue;
    const int chart_width = g.w*3/5-ui.history_left;
    rule(ui.history_left, g.day_y(i/2)+(i%2 ? 1 : -1)*row/7,
         std::max(1, int(chart_width*value.value/peak)), power_report_color(1-i%2), std::max(2,row/7));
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
  const PowerReportLayout g(ui.report);
  if (g.top <= 0) return;
  lv_obj_invalidate(ui.report);
  int count = 0;
  auto label = [&](const std::string &s, int x, int y, int width, lv_color_t color,
                   lv_text_align_t align, const lv_font_t *face = nullptr) {
    if (!face || power_flow_text_width(s.c_str(),face) > width) face = font;
    auto *object = count < int(lv_obj_get_child_count(ui.report)) ? lv_obj_get_child(ui.report,count) :
        power_flow_label(ui.report,face);
    if (!object) return;
    ++count;
    power_flow_set_visible(object,true);
    lv_obj_set_style_text_font(object,face,LV_PART_MAIN);
    lv_obj_set_style_text_color(object,color,LV_PART_MAIN);
    lv_obj_set_style_text_align(object,align,LV_PART_MAIN);
    lv_obj_set_size(object,width,face->line_height);
    lv_obj_set_pos(object,x,y-face->line_height/2);
    lv_label_set_long_mode(object,LV_LABEL_LONG_DOT);
    power_set_text(object,s);
  };
  const auto muted = lv_color_hex(theme.text_muted);
  const auto primary = lv_color_hex(theme.text_primary);
  const auto *body = display_volume_label_font(ui.card->display, font);
  const auto number = [](espcontrol::power::Reading r, const char *format) {
    char text[24];
    if (!r.valid()) return std::string("—");
    std::snprintf(text,sizeof(text),format,r.value);
    return std::string(text);
  };
  const auto money = [&](espcontrol::power::Reading amount) {
    return amount.valid() ? number(amount, "%.2f") + " " + report.currency : std::string("—");
  };
  const auto headline = [&](int i, const std::string &name, const std::string &value, lv_color_t color) {
    const auto *face = display_media_title_font_or(ui.card->display,body);
    const int width = g.col-g.pad, x = g.left(i)+g.pad/2;
    if (!face || face->line_height+h+g.pad > g.top || power_flow_text_width(value.c_str(),face)>width)
      face = body;
    const int value_h = face ? face->line_height : h;
    label(name, x, (g.top-value_h-4)/2, width, muted, LV_TEXT_ALIGN_CENTER);
    label(value, x, (g.top+h+4)/2, width, color, LV_TEXT_ALIGN_CENTER, face);
  };
  using namespace espcontrol::power;
  if (ui.tab == 3) {
    const auto &cost = report.cost;
    Reading net{};
    if (cost[0].valid() && cost[1].valid())
      net = {cost[0].value-cost[1].value, ReadingValidity::VALID};
    headline(0, espcontrol_i18n("Net today"), money(net), power_report_color(COST));
    headline(1, espcontrol_i18n("Yesterday"), money(cost[3]), primary);
    const char *names[] = {"Import cost", "Export credit", "Est. savings"};
    for (int i=0; i<3; ++i) {
      const int y = g.body_y + (2*i+1)*g.body_h/6;
      const int half = g.w/2-g.pad;
      label(espcontrol_i18n(names[i]), g.pad, y, half, muted, LV_TEXT_ALIGN_LEFT, body);
      label(money(cost[i]), g.w/2, y, half, primary, LV_TEXT_ALIGN_RIGHT, body);
    }
  } else if (ui.tab == 2) {
    // Partial days have values, but a missing day must not lower a total.
    for (int i=0; i<2; ++i) {
      Reading total{0,ReadingValidity::VALID};
      for (int day=0; day<7; ++day) {
        const auto &r = report.week[2*day+i];
        if (!r.valid()) { total = {}; break; }
        total.value += r.value;
      }
      const std::string name = espcontrol_i18n(i ? "Solar" : "Home");
      headline(i, name+" · 7d", number(total,"%.1f kWh"), power_report_color(1-i));
    }
    const int col = (g.w*2/5-g.pad)/2;
    const char *today = espcontrol_i18n("Today");
    ui.history_left = std::clamp(power_flow_text_width(today,font)+g.pad+g.gap, g.w/4, g.w*2/5);
    for (int i=0; i<7; ++i) {
      const int y = g.day_y(i);
      label(i == 6 ? today : std::to_string(i-6)+"d", g.pad, y,
            ui.history_left-g.pad-g.gap, i==6 ? primary : muted, LV_TEXT_ALIGN_LEFT);
      for (int j=0; j<2; ++j)
        label(number(report.week[i*2+j],"%.1f"), g.w-g.pad-(2-j)*col, y, col,
              power_report_color(1-j), LV_TEXT_ALIGN_RIGHT);
    }
  } else {
    headline(0, espcontrol_i18n("Home"), number(report.today[0],"%.2f kWh"), power_report_color(HOME));
    headline(1, espcontrol_i18n("Solar"), number(report.today[1],"%.2f kWh"), power_report_color(SOLAR));
    const char *names[] = {"Imported","Exported","Charged","Discharged","Self-supply","Low-carbon","Water","Gas"};
    // Keep the same alignment throughout the panel group. Use two lines
    // where a translation or a larger reading needs more horizontal space.
    const int width = g.col-2*g.pad;
    std::array<std::string,8> values;
    std::array<int,8> widths;
    bool stack = false;
    for (int i=0; i<8; ++i) {
      names[i] = espcontrol_i18n(names[i]);
      values[i] = number(report.today[i+2], i == 4 ? "%.0f%%" :
          i == 6 ? "%.0f L" : i == 7 ? "%.2f m³" : "%.2f kWh");
      widths[i] = std::min(width, power_flow_text_width(values[i].c_str(),font)+1);
      stack |= power_flow_text_width(names[i],font)+widths[i]+4 > width;
    }
    stack &= g.top >= 4*h+8;
    for (int i=0; i<8; ++i) {
      const int x = g.left(i/2)+g.pad;
      const int y = (1+i/4)*g.body_y + (i%2 ? 3 : 1)*g.top/4;
      const auto &value = values[i];
      const int value_width = widths[i];
      const auto *name = names[i];
      if (stack) {
        label(name, x, y-h/2, width, muted, LV_TEXT_ALIGN_CENTER);
        label(value, x, y+h/2, width, primary, LV_TEXT_ALIGN_CENTER);
      } else {
        label(name, x, y, std::max(1,width-value_width-4), muted, LV_TEXT_ALIGN_LEFT);
        label(value, x+width-value_width, y, value_width, primary, LV_TEXT_ALIGN_RIGHT);
      }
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
