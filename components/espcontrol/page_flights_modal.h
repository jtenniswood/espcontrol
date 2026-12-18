#pragma once

#include "button_grid_card_sublabel.h"
#include "lvgl_object_flags.h"

// Include after common config, HA and control-modal shell helpers.
//
// Flight list for the Flights card's Radar view: every aircraft from the radar
// attribute, nearest first, with the same colour it has on the radar.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <new>
#include <string>

#include "flights_radar_data.h"
#include "page_lvgl_dispatch.h"
#include "page_modal_admission.h"
#include "page_modal_gestures.h"

namespace espcontrol::pages {
struct PageFlightsModalEnvironment {
  const lv_font_t *label_font{nullptr}, *sublabel_font{nullptr}, *heading_font{nullptr}, *icon_font{nullptr};
  int width_compensation_percent{100};
};
struct PageFlightsModalStyle {
  void* owner{nullptr};
  bool (*resolve)(void*, PageModalToken, const ParsedCfg&, PageFlightsModalEnvironment&){nullptr};
  const flights_radar::Report* (*report)(void*, ConfigurationHandle){nullptr};
};

// "London › Madrid"; empty when the template sends no route.
inline std::string flights_modal_route(const flights_radar::Plane& plane) {
  if (plane.origin.empty() && plane.destination.empty()) return {};
  std::string route = plane.origin.empty() ? "?" : plane.origin;
  route += " \xE2\x80\xBA ";
  route += plane.destination.empty() ? "?" : plane.destination;
  return route;
}

// "4.2 km · 35,000 ft · 450 kt"
inline std::string flights_modal_details(const flights_radar::Plane& plane) {
  const float km = flights_radar::distance_km(plane);
  char distance[16];
  if (km < 10.0f)
    std::snprintf(distance, sizeof(distance), "%.1f km", static_cast<double>(km));
  else
    std::snprintf(distance, sizeof(distance), "%d km", static_cast<int>(std::lround(km)));
  const long feet = std::max(0L, std::lround(plane.altitude_ft));
  char altitude[24];
  if (feet >= 1000)
    std::snprintf(altitude, sizeof(altitude), "%ld,%03ld ft", feet / 1000, feet % 1000);
  else
    std::snprintf(altitude, sizeof(altitude), "%ld ft", feet);
  char speed[16];
  std::snprintf(speed, sizeof(speed), "%ld kt", std::max(0L, std::lround(plane.speed_kt)));
  return std::string(distance) + " \xC2\xB7 " + altitude + " \xC2\xB7 " + speed;
}

class PageFlightsModalPort final : public PageModalPort {
 public:
  using OriginValid = bool (*)(void*, PageBindingToken);
  PageFlightsModalPort(PageArenaAllocator& allocator, PageEntityStateRuntime& graph, PageFlightsModalStyle style,
                       void* owner, OriginValid valid)
      : allocator_(allocator), graph_(graph), style_(style), owner_(owner), valid_(valid) {}
  ~PageFlightsModalPort() override {
    assert(!record_);
    if (installed_ == this) installed_ = nullptr;
  }
  PageFlightsModalPort(const PageFlightsModalPort&) = delete;
  PageFlightsModalPort& operator=(const PageFlightsModalPort&) = delete;
  bool install(PageModalRuntime& runtime) {
    if (!lv_is_initialized() || record_ || (installed_ && installed_ != this)) return false;
    runtime_ = &runtime;
    installed_ = this;
    return true;
  }
  bool valid_origin(PageBindingToken token) const override {
    return valid_ && valid_(owner_, token);
  }
  ControlModalKind kind(const PageStore& store, ConfigurationHandle card) const override {
    const auto* row = store.card(card);
    if (!runtime_ || installed_ != this || !style_.resolve || !row) return ControlModalKind::NONE;
    if (store.field(*row, CardField::TYPE) != "flights" ||
        admission::encoded_option(store.field(*row, CardField::OPTIONS), "area") != "radar_view")
      return ControlModalKind::NONE;
    return ControlModalKind::FLIGHTS;
  }
  bool ready() const override {
    return lv_is_initialized() && !modal_callback_dispatching() && !ha_read_coordinator().dispatching() &&
           !page_lvgl_dispatching();
  }
  // A read-only view of cached state; it stays usable while disconnected.
  bool connected() const override {
    return true;
  }
  uint32_t connection_generation() const override {
    return 0;
  }
  void* create(const PageStore& store, ConfigurationHandle card, PageModalToken token) override {
    if (record_ || kind(store, card) != ControlModalKind::FLIGHTS || !ha_internal_heap_available("flight list"))
      return nullptr;
    void* memory = allocator_.allocate(sizeof(Record));
    if (!memory) return nullptr;
    auto* r = new (memory) Record(*this, token);
    if (!r->gestures.available()) {
      release(r);
      return nullptr;
    }
    const auto* row = store.card(card);
    r->config.entity = std::string(store.field(*row, CardField::ENTITY));
    r->config.label = std::string(store.field(*row, CardField::LABEL));
    r->config.type = std::string(store.field(*row, CardField::TYPE));
    if (!style_.resolve(style_.owner, token, r->config, r->environment) || !fonts(r->environment)) {
      release(r);
      return nullptr;
    }
    record_ = r;
    return r;
  }
  bool initialize(void* pointer, PageModalToken token) override {
    auto& r = *static_cast<Record*>(pointer);
    if (control_modal_active().kind != ControlModalKind::NONE) return false;
    auto shell = control_modal_open_shell(ControlModalKind::FLIGHTS, nullptr,
                                          r.environment.width_compensation_percent, r.environment.icon_font, close);
    r.overlay = shell.overlay;
    r.panel = shell.panel;
    r.close = shell.close_btn;
    if (!r.overlay || !r.panel || !r.close) return false;
    control_modal_block_close_for(350);
    r.list = lv_obj_create(r.panel);
    if (!r.list) return false;
    lv_obj_remove_style_all(r.list);
    lv_obj_set_flex_flow(r.list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(r.list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(r.list, LV_SCROLLBAR_MODE_OFF);
    const char* title = r.config.label.empty() ? espcontrol_i18n_key("flights_radar") : r.config.label.c_str();
    set_clock_bar_modal_label(title);
    if (!r.gestures.attach(r.overlay) || r.retired || !runtime_->valid(token)) return false;
    update(&r, token);
    return visible(&r);
  }
  bool visible(void* pointer) const override {
    const auto& r = *static_cast<Record*>(pointer);
    return !r.retired && r.overlay && r.panel && control_modal_active().overlay == r.overlay;
  }
  void update(void* pointer, PageModalToken token) override {
    auto& r = *static_cast<Record*>(pointer);
    if (r.retired || !runtime_->valid(token)) return;
    const auto data = graph_.read_attribute({token.configuration, token.card}, r.config.entity, "radar");
    const auto layout = control_modal_calc_layout(r.environment.width_compensation_percent);
    const bool layout_changed = !r.seeded || r.palette != &current_theme() || r.layout_w != layout.panel_w ||
                                r.layout_h != layout.panel_h;
    if (!layout_changed && r.data_revision == data.revision) return;
    r.seeded = true;
    r.palette = &current_theme();
    r.layout_w = layout.panel_w;
    r.layout_h = layout.panel_h;
    r.data_revision = data.revision;
    if (layout_changed) {
      const lv_coord_t radius = control_modal_card_radius(nullptr);
      control_modal_apply_panel_layout(r.overlay, r.panel, layout, radius);
      control_modal_apply_back_button_layout(r.close, layout);
      lv_obj_set_style_bg_color(r.panel, lv_color_hex(theme_display_color(current_theme().surface_secondary)),
                                LV_PART_MAIN);
      const lv_coord_t top = layout.back_inset_y + layout.back_size + layout.inset;
      lv_obj_set_size(r.list, layout.panel_w - layout.inset * 2, std::max<lv_coord_t>(40, layout.panel_h - top - layout.inset));
      lv_obj_align(r.list, LV_ALIGN_TOP_MID, 0, top);
      lv_obj_set_style_pad_row(r.list, std::max<lv_coord_t>(8, layout.title_gap), LV_PART_MAIN);
      lv_obj_move_foreground(r.close);
    }
    const auto* report = style_.report ? style_.report(style_.owner, {token.configuration, token.card}) : nullptr;
    // The modal can run before the grid sees a new revision, or be opened
    // remotely without a bound card. Match the same colours in either case.
    const auto scroll = lv_obj_get_scroll_y(r.list);
    if (report && report->loaded && report->revision == data.revision) {
      rebuild(r, data.status, report->planes);
    } else {
      auto fresh = flights_radar::parse(data.status == PageEntityStatus::AVAILABLE ? data.value : std::string_view{});
      if (report) flights_radar::carry_tracks(report->planes, fresh);
      else flights_radar::carry_tracks({}, fresh);
      rebuild(r, data.status, fresh);
    }
    if (scroll > 0) {
      lv_obj_update_layout(r.list);
      lv_obj_scroll_to_y(r.list, scroll, LV_ANIM_OFF);
    }
  }
  ControlModalDismissPolicy dismiss_policy(void*) const override {
    return ControlModalDismissPolicy::DISMISS;
  }
  void retire(void* pointer, PageModalClose) override {
    auto& r = *static_cast<Record*>(pointer);
    r.retired = true;
    r.gestures.invalidate();
    if (r.overlay && ready()) espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(r.overlay, true);
    if (control_modal_active().overlay == r.overlay) control_modal_service().reset_active();
  }
  void destroy(void* pointer) override {
    auto* r = static_cast<Record*>(pointer);
    assert(r == record_ && r->retired);
    if (r->overlay) lv_obj_delete(r->overlay);
    assert(r->gestures.live() == 0);
    record_ = nullptr;
    set_clock_bar_modal_label("");
    release(r);
  }

 private:
  struct Record {
    Record(PageFlightsModalPort& p, PageModalToken t)
        : token(t), gestures(p.allocator_, 8, t, &p, gesture_valid) {}
    PageModalToken token;
    ParsedCfg config;
    PageFlightsModalEnvironment environment;
    PageModalGestures gestures;
    lv_obj_t *overlay{nullptr}, *panel{nullptr}, *close{nullptr}, *list{nullptr};
    const void* palette{nullptr};
    lv_coord_t layout_w{0}, layout_h{0};
    uint32_t data_revision{0};
    bool seeded{false}, retired{false};
  };
  static bool fonts(const PageFlightsModalEnvironment& e) {
    return e.label_font && e.sublabel_font && e.heading_font && e.icon_font;
  }
  static bool gesture_valid(void* owner, PageModalToken token) {
    auto& port = *static_cast<PageFlightsModalPort*>(owner);
    return port.record_ && !port.record_->retired && port.runtime_->interactive(token);
  }
  static void close() {
    auto* p = installed_;
    if (p && p->record_ && p->runtime_->interactive(p->record_->token)) p->runtime_->notify_closed(p->record_->token);
  }
  static lv_obj_t* text(lv_obj_t* parent, const char* value) {
    auto* label = lv_label_create(parent);
    if (!label) return nullptr;
    lv_label_set_display_text(label, value);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(label, lv_pct(100));
    return label;
  }
  static lv_obj_t* label(lv_obj_t* parent, const char* value, const lv_font_t* font, uint32_t color) {
    auto* line = text(parent, value);
    if (line) {
      lv_obj_set_style_text_font(line, font, LV_PART_MAIN);
      lv_obj_set_style_text_color(line, lv_color_hex(color), LV_PART_MAIN);
    }
    return line;
  }
  void rebuild(Record& r, PageEntityStatus status, const std::vector<flights_radar::Plane>& planes) {
    lv_obj_clean(r.list);
    const auto& theme = current_theme();
    if (planes.empty()) {
      // Shared translations: "No flights" / "Flight data unavailable".
      const char* message = espcontrol_i18n_key(status == PageEntityStatus::AVAILABLE ? "flights_none"
                                                                                       : "flights_unavailable");
      auto* empty = label(r.list, message, r.environment.heading_font, theme.text_muted);
      if (empty) lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
      return;
    }
    const lv_coord_t dot = std::max<lv_coord_t>(10, lv_font_get_line_height(r.environment.heading_font) / 2);
    for (const auto& plane : planes) {
      auto* row = lv_obj_create(r.list);
      if (!row) return;
      lv_obj_remove_style_all(row);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(row, false);
      lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
      lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
      lv_obj_set_style_flex_cross_place(row, LV_FLEX_ALIGN_CENTER, LV_PART_MAIN);
      lv_obj_set_style_pad_column(row, dot, LV_PART_MAIN);
      auto* swatch = lv_obj_create(row);
      if (!swatch) return;
      lv_obj_remove_style_all(swatch);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(swatch, false);
      lv_obj_set_size(swatch, dot, dot);
      lv_obj_set_style_radius(swatch, LV_RADIUS_CIRCLE, LV_PART_MAIN);
      lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, LV_PART_MAIN);
      lv_obj_set_style_bg_color(
          swatch, lv_color_hex(theme_display_color(flights_radar::PLANE_COLORS[plane.color])),
          LV_PART_MAIN);
      auto* column = lv_obj_create(row);
      if (!column) return;
      lv_obj_remove_style_all(column);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(column, false);
      lv_obj_set_height(column, LV_SIZE_CONTENT);
      lv_obj_set_flex_grow(column, 1);
      lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
      lv_obj_set_style_pad_row(column, CARD_SUBLABEL_GAP, LV_PART_MAIN);
      // The route leads; the callsign joins the small details line. Without a
      // route the callsign stays the main line.
      const auto route = flights_modal_route(plane);
      const std::string id = plane.id.empty() ? "?" : plane.id;
      auto* title = label(column, (route.empty() ? id : route).c_str(), r.environment.label_font, theme.text_primary);
      if (!title) return;
      const auto details = flights_modal_details(plane);
      auto* subtitle = text(column, (route.empty() ? details : id + " \xC2\xB7 " + details).c_str());
      if (!subtitle) return;
      apply_card_sublabel_style(subtitle, title, r.environment.sublabel_font);
      // Climbing / descending arrow on the right; nothing for level flight.
      if (const int climb = flights_radar::climb_direction(plane)) {
        auto* arrow = lv_label_create(row);
        if (!arrow) return;
        lv_label_set_text(arrow, climb > 0 ? "\U000F005C" : "\U000F0043");  // mdi arrow-top/bottom-right
        lv_obj_set_style_text_font(arrow, r.environment.icon_font, LV_PART_MAIN);
        lv_obj_set_style_text_color(arrow, lv_color_hex(theme.text_muted), LV_PART_MAIN);
      }
    }
  }
  void release(Record* r) {
    r->~Record();
    allocator_.release(r, sizeof(Record));
  }
  PageArenaAllocator& allocator_;
  PageEntityStateRuntime& graph_;
  PageFlightsModalStyle style_;
  void* owner_;
  OriginValid valid_;
  PageModalRuntime* runtime_{nullptr};
  Record* record_{nullptr};
  inline static PageFlightsModalPort* installed_{nullptr};
};
}  // namespace espcontrol::pages
