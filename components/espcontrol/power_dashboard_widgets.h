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
  arrow.round_start = arrow.round_end = 1;
  arrow.width = std::max(2,r/4);
  arrow.p1 = {x,y+dy};
  for (int side=-1; side<=1; ++side) {
    arrow.p2 = {x+side*r*3/4, side ? y+dy/4 : y-dy};
    lv_draw_line(lv_event_get_layer(event),&arrow);
  }
}

// Only move the ten-pixel objects on active links. Modal teardown stops this
// without having to cancel a timer or release a pending animation callback.
inline void power_flow_animate(uint32_t now) {
  auto &ui = power_flow_ui();
  if (!ui.card || ui.tab || now - ui.tick < 80) return;
  ui.tick = now;
  if (!lv_obj_is_visible(ui.area)) return;
  for (size_t i=0; i<7; ++i) {
    if (!ui.card->calculation.edge_active(static_cast<espcontrol::power::Edge>(i))) continue;
    const auto &p = ui.paths[i].points;
    const float phase = (now % 2000)/2000.f;
    const bool straight = i == 1 || i == 5;
    // Tangent entry and exit delimit a quarter turn. The intersection of the
    // two tangents is the control point, including the reversed grid path.
    const float t = straight ? phase : std::clamp((phase-.34f)/.32f,0.f,1.f);
    const auto coord = [&](bool y) {
      const auto axis = [&](int n) { return float(y ? p[n].y : p[n].x); };
      if (straight) return axis(0)+(axis(3)-axis(0))*t;
      if (phase < .34f) return axis(0)+(axis(1)-axis(0))*(phase/.34f);
      if (phase > .66f) return axis(2)+(axis(3)-axis(2))*((phase-.66f)/.34f);
      const float control = axis((i == 6) == y ? 1 : 2);
      return (1-t)*(1-t)*axis(1)+2*t*(1-t)*control+t*t*axis(2);
    };
    lv_obj_set_pos(ui.dots[i], std::lround(coord(false))-5, std::lround(coord(true))-5);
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

inline void power_report_refresh(bool restyle) {
  auto &ui = power_flow_ui();
  if (!ui.report || !ui.card) return;
  const auto &theme = current_theme();
  const auto *font = display_small_text_font(ui.card->display, ui.card->label_font);
  if (!font) font = ui.card->label_font;
  const int h = font->line_height;
  if (restyle) {
    for (int i=0; i<4; ++i) {
      auto *tab = ui.tabs[i];
      lv_obj_set_style_bg_color(tab,lv_color_hex(theme.surface_primary),LV_PART_MAIN);
      lv_obj_set_style_bg_opa(tab,ui.tab == i ? LV_OPA_COVER : LV_OPA_TRANSP,LV_PART_MAIN);
      lv_obj_set_style_text_color(tab,lv_color_hex(ui.tab == i ? theme.text_primary : theme.text_muted),LV_PART_MAIN);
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
  const char *names[] = {"Live","Today","History","Costs"};
  const auto *font = display_small_text_font(ui.card->display,ui.card->label_font);
  if (!font) font = ui.card->label_font;
  for (int i=0; i<4; ++i) {
    auto *tab = power_flow_label(ui.shell.panel,font);
    if (!tab) return false;
    ui.tabs[i] = tab;
    power_set_text(tab,espcontrol_i18n(names[i]));
    lv_obj_set_style_radius(tab,12,LV_PART_MAIN);
    lv_obj_set_style_pad_top(tab,(std::max<int>(46,font->line_height+24)-10-font->line_height)/2,LV_PART_MAIN);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(tab,true);
    lv_obj_add_event_cb(tab,[](lv_event_t *event) {
      auto &live = power_flow_ui();
      for (int j=0; j<4; ++j) if (live.tabs[j] == lv_event_get_target(event) && live.tab != j) {
        live.tab = j;
        lv_obj_update_layout(live.report);
        power_report_refresh(true);
        power_flow_update(live.card);
      }
    },LV_EVENT_CLICKED,nullptr);
  }
  ui.report = lv_obj_create(ui.shell.panel);
  if (!ui.report) return false;
  lv_obj_remove_style_all(ui.report);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE>(ui.report,false);
  lv_obj_add_event_cb(ui.report,power_report_draw,LV_EVENT_DRAW_MAIN,nullptr);
  return true;
}
