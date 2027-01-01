#pragma once

#include "lvgl.h"
#include "fan_speed_step.h"
#include "lvgl_object_flags.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cassert>
#include <cstring>
#include <limits>
#include <new>


#include "../artwork_image/image_pipeline_policy.h"
#include "basic_number_layout.h"
#include "bounded_display_text.h"
#include "button_grid_order_parser.h"
#include "button_grid_slider_contrast.h"
#include "button_grid_slider_geometry.h"
#include "button_grid_string.h"
#include "calendar_card_text.h"
#include "cover_art.h"
#include "display_color.h"
#include "display_utf8_case.h"
#include "light_temperature_color.h"
#include "light_slider_feedback.h"
#include "button_grid_card_sublabel.h"
#include "sensor_graph_draw.h"
#include "page_basic_card.h"
#include "page_cover_art_frame.h"
#include "page_cover_art_view.h"
#include "page_forecast_frame.h"
#include "page_image_tile_view.h"
#include "page_lvgl_dispatch.h"
#include "page_media_group.h"
#include "page_media_label.h"
#include "page_qr_tile_view.h"
#include "weather_condition_maps_generated.h"
#include "wind_direction.h"

namespace espcontrol::pages {
// The selected firmware supplies exactly one existing bank of grid widgets.
// The bank and fonts outlive this port; no widgets are created by navigation.
struct PageBasicWidgets {
  lv_obj_t *button{nullptr},*icon{nullptr},*label{nullptr},*sensor_container{nullptr},*value{nullptr},*unit{nullptr},*fill{nullptr},*forecast{nullptr},*slider{nullptr};
  lv_obj_t *subpage_chevron{nullptr};
};
struct PageBasicTheme {
  uint64_t revision{0};
  uint32_t surface{0x212121},sensor_surface{0x212121},active{0xFF8C00},text{0xFFFFFF};
  int red_percent{100},green_percent{100},blue_percent{100};
  const lv_font_t *sensor_font{nullptr},*large_sensor_font{nullptr};
  std::string_view back_label{"Back"},empty_label{"Configure"},folder_label{"Subpage"};
  std::string_view temperature_unit{"°C"};
  PageCardTranslate translate{nullptr};
  const lv_font_t *forecast_small_font{nullptr},*forecast_icon_font{nullptr};
  int32_t forecast_scale_x{256},forecast_scale_y{256};
  float (*forecast_temperature)(float,const char *){nullptr};
  bool (*forecast_low_first)(){nullptr};
  uint32_t media_surface{0x212121};
  const lv_font_t *media_title_font{nullptr},*icon_font{nullptr},*label_font{nullptr};
  int32_t media_text_scale_x{256},media_text_scale_y{256};
  const lv_font_t *cover_title_font{nullptr}, *cover_artist_font{nullptr};
  const lv_font_t *media_control_title_font{nullptr}, *media_control_artist_font{nullptr};
  const lv_font_t* option_select_font{nullptr};
  bool compact_portrait{false};
  int media_artwork_width_percent{100};
  uint32_t disabled_text{0x707070};
  int large_sensor_unit_offset_percent{0};
  uint32_t alarm_surface{0x212121};
  uint32_t image_loading_surface{0x212121};
  bool device_width_profile{false};
  int32_t icon_scale_x{256}, icon_scale_y{256}, label_scale_x{256},
      label_scale_y{256};
  int label_lines{0}, label_lines_tall{0};
  bool subpage_chevrons_enabled{false};
  const lv_font_t *child_label_font{nullptr}, *child_unit_font{nullptr};
};
struct PageBasicActions {
  void *owner{nullptr};
  // Resolver runs during prepare, and must return a firmware-lifetime glyph.
  const char *(*icon)(void *,std::string_view name,std::string_view domain){nullptr};
  bool (*valid)(void *,PageBindingToken){nullptr};
  // These run only after validating the token captured on PRESSED. The caller
  // handles native service dispatch and navigation with its existing policies.
  void (*toggle)(void *,PageBindingToken,std::string_view entity){nullptr};
  void (*open)(void *,PageBindingToken,PageId){nullptr};
  void (*back)(void *,PageBindingToken){nullptr};
  void (*climate)(void *,PageBindingToken){nullptr};
  void (*action)(void *,PageBindingToken){nullptr};
  void (*control)(void *,PageBindingToken){nullptr};
  void (*forecast)(void *,PageBindingToken){nullptr};
  void (*media)(void*, PageBindingToken, uint32_t pressed_connection){nullptr};
  void (*seek)(void*, PageBindingToken, PageMediaSeekProof, uint8_t percent, float duration){nullptr};
  void (*media_control)(void*, PageBindingToken){nullptr};
  void (*media_volume)(void*, PageBindingToken){nullptr};
  void (*percent_slider)(void*, PageBindingToken, int percent){nullptr};
  void (*number_slider)(void*, PageBindingToken, double, const number_slider::Metadata&){nullptr};
  void (*light_temperature)(void*, PageBindingToken, int kelvin){nullptr};
  // Queue admission only. The command owner records cancellation after sending.
  void (*timer)(void*, PageBindingToken, PageTimerAction, PageTimerCommandProof){nullptr};
  void (*cover_command)(void*, PageBindingToken, PageCoverCommandSnapshot){nullptr};
  void (*access)(void*, PageBindingToken, PageAccessActionSnapshot){nullptr};
  void (*cleaning)(void*, PageBindingToken, const char* service){nullptr};
  void (*alarm)(void*, PageBindingToken){nullptr};
  // Read-only full identity remains valid during bind/paint. Never use this for input.
  bool (*bound)(void*, PageBindingToken){nullptr};
  void (*image)(void*, PageBindingToken){nullptr};
  void (*wifi_qr)(void*, PageBindingToken){nullptr};
  // Allocation-free admission into the demanded confirmation owner. The epoch
  // belongs to PRESSED and the selected direction is captured before opening.
  void (*confirmation)(void*, PageBindingToken, uint32_t pressed_connection, bool currently_on){nullptr};
  // Shared PIN state is read without registering a per-card observer.
  bool (*screen_locked)(void*){nullptr};
  // Admit a deferred local intent; the scene rechecks PIN/mode in maintenance.
  void (*screen_lock)(void*, PageBindingToken, bool screensaver_on_lock){nullptr};
  // Optional pooled device route. Admission only; never send from this callback.
  void (*device)(void*, PageBindingToken, uint32_t pressed_connection){nullptr};
  void (*slider_toggle)(void*, PageBindingToken, uint32_t pressed_connection){nullptr};
};
inline const lv_style_transition_dsc_t *page_basic_push_transition() {
  static const lv_style_prop_t properties[]={LV_STYLE_BG_COLOR,LV_STYLE_PROP_INV};
  static lv_style_transition_dsc_t transition{};static bool initialized=false;
  if(!initialized){lv_style_transition_dsc_init(&transition,properties,lv_anim_path_ease_out,400,0,nullptr);initialized=true;}
  return &transition;
}
inline const lv_style_transition_dsc_t *page_basic_no_transition() {
  // LVGL 9.5 dereferences an explicitly stored null transition pointer after
  // the widget has been drawn. Keep a valid descriptor with no properties.
  static const lv_style_prop_t properties[]={LV_STYLE_PROP_INV};
  static lv_style_transition_dsc_t transition{};static bool initialized=false;
  if(!initialized){lv_style_transition_dsc_init(&transition,properties,lv_anim_path_linear,0,0,nullptr);initialized=true;}
  return &transition;
}
struct PageBasicMemory {size_t fixed_bytes{0},borrowed_widgets{0},active_bytes{0},staged_bytes{0},peak_bytes{0},text_truncations{0},invalid_text{0},forecast_frames{0};};

template<size_t Slots>
class PageBasicLvglPort final:public PageRendererPort {
 public:
  PageBasicLvglPort(PageArenaAllocator& allocator, PageEntityStateRuntime& state,
                    std::array<PageBasicWidgets, Slots> widgets, PageViewGeometry geometry,
                    const PageBasicTheme& theme, PageBasicActions actions,
                    PageForecastRuntime* forecasts = nullptr, PageMediaStateRuntime* media = nullptr,
                    PageCoverArtView* artwork = nullptr, PageLocalSensorRuntime* local = nullptr,
                    PageLocalRelayRuntime* relay = nullptr, PageFanStatusRuntime* fan_status = nullptr,
                    PagePercentSliderRuntime* percent_slider = nullptr,
                    PageNumberSliderRuntime* number_slider = nullptr,
                    PageLightTemperatureRuntime* temperature = nullptr, PageTimerRuntime* timer = nullptr,
                    PageCoverToggleRuntime* cover_toggle = nullptr, PageAccessStateRuntime* access = nullptr,
                    PageCalendarRuntime* calendar = nullptr, PageTimezoneRuntime* timezone = nullptr,
                    PageAlarmStateRuntime* alarm = nullptr, PageImageTileView* image_tiles = nullptr,
                    PageQrTileView* qr_tiles = nullptr)
      : allocator_(allocator),
        state_(state),
        widgets_(widgets),
        geometry_(geometry),
        theme_(theme),
        actions_(actions),
        forecasts_(forecasts),
        media_(media),
        artwork_(artwork),
        local_(local),
        relay_(relay),
        fan_status_(fan_status),
        percent_slider_(percent_slider),
        number_slider_(number_slider),
        temperature_(temperature),
        timer_(timer),
        cover_toggle_(cover_toggle),
        access_(access),
        calendar_(calendar),
        timezone_(timezone),
        alarm_(alarm),
        image_tiles_(image_tiles),
        qr_tiles_(qr_tiles) {
    for(size_t i=0;i<Slots;++i){shells_[i].port=this;shells_[i].index=i;}
  }
  ~PageBasicLvglPort()override {
    retire_active();discard_prepared();
    for(size_t i=0;i<callbacks_;++i)
      lv_obj_remove_event_cb_with_user_data(widgets_[i].button,event,&shells_[i]);
    for(size_t slot=0;slot<Slots;++slot) {
      const auto &w=widgets_[slot];
      if(shells_[slot].forecast_callback)lv_obj_remove_event_cb_with_user_data(w.forecast,forecast_event,&shells_[slot]);
      if(shells_[slot].slider_guard_callback)lv_obj_remove_event_cb_with_user_data(w.slider,slider_guard,&shells_[slot]);
      if(shells_[slot].slider_callback)lv_obj_remove_event_cb_with_user_data(w.slider,slider_event,&shells_[slot]);
      const std::array<lv_obj_t *,4>labels={w.icon,w.label,w.value,w.unit};
      for(size_t i=0;i<shells_[slot].contrast_callbacks;++i)
        lv_obj_remove_event_cb_with_user_data(labels[i],contrast_event,&shells_[slot]);
    }
  }
  PageBasicLvglPort(const PageBasicLvglPort &)=delete;
  PageBasicLvglPort &operator=(const PageBasicLvglPort &)=delete;
  PageViewGeometry geometry(const PageStore &)const override{return geometry_;}
  // Scene-owned, safe preparation only. The active renderer keeps its compiled
  // layout until activation; callers restore this value if preparation fails.
  void geometry(PageViewGeometry value) { geometry_ = value; }
  // One main-loop layout pass after a complete bank bind. Image/QR target
  // sizes must be available before the first frame polls its source owners.
  void settle_layout() { lv_obj_update_layout(widgets_[0].button); }
  // Call once on the LVGL/main loop before the first configuration transaction.
  // Preinstall every style/event property used by this port, including both
  // state selectors; subsequent page switches update existing properties.
  bool initialize() {
    if(initialized_)return true;
    if(callbacks_!=0)return false;
    for (const auto& shell : shells_)
      if (shell.contrast_callbacks || shell.forecast_callback || shell.slider_guard_callback ||
          shell.slider_callback)
        return false;
    if(actions_.icon==nullptr)return false;
    page_basic_push_transition();
    page_basic_no_transition();
    std::array<lv_obj_t *,Slots*10> unique{};size_t used=0;
    for(const auto &w:widgets_) {
      for(auto *object:{w.button,w.icon,w.label,w.sensor_container,w.value,w.unit}) {
        if(!object)return false;
        for(size_t index=0;index<used;++index)if(unique[index]==object)return false;
        unique[used++]=object;
      }
      for(auto *optional:{w.fill,w.forecast,w.slider,w.subpage_chevron})if(optional) {
        for(size_t index=0;index<used;++index)if(unique[index]==optional)return false;
        unique[used++]=optional;if(lv_obj_get_parent(optional)!=w.button)return false;
      }
      if(lv_obj_get_parent(w.icon)!=w.button||lv_obj_get_parent(w.label)!=w.button||
         lv_obj_get_parent(w.sensor_container)!=w.button||lv_obj_get_parent(w.value)!=w.sensor_container||
         lv_obj_get_parent(w.unit)!=w.sensor_container)return false;
    }
    for(size_t i=0;i<Slots;++i) {
      const auto &w=widgets_[i];
      shells_[i].sensor_align = lv_obj_get_style_align(w.sensor_container, LV_PART_MAIN);
      shells_[i].sensor_x = lv_obj_get_style_x(w.sensor_container, LV_PART_MAIN);
      shells_[i].sensor_y = lv_obj_get_style_y(w.sensor_container, LV_PART_MAIN);
      shells_[i].sensor_width = lv_obj_get_style_width(w.sensor_container, LV_PART_MAIN);
      shells_[i].sensor_column_gap = lv_obj_get_style_pad_column(w.sensor_container, LV_PART_MAIN);
      lv_obj_set_style_pad_column(w.sensor_container, shells_[i].sensor_column_gap, LV_PART_MAIN);
      shells_[i].value_width = lv_obj_get_style_width(w.value, LV_PART_MAIN);
      shells_[i].value_mode = lv_label_get_long_mode(w.value);
      shells_[i].value_max_height = lv_obj_get_style_max_height(w.value, LV_PART_MAIN);
      lv_obj_set_style_max_height(w.value, shells_[i].value_max_height, LV_PART_MAIN);
      lv_obj_set_style_translate_y(w.unit, 0, LV_PART_MAIN);
      shells_[i].value_font =
          theme_.sensor_font ? theme_.sensor_font : lv_obj_get_style_text_font(w.value, LV_PART_MAIN);
      shells_[i].unit_font = lv_obj_get_style_text_font(w.unit, LV_PART_MAIN);
      lv_obj_set_style_text_font(w.unit, shells_[i].unit_font, LV_PART_MAIN);
      shells_[i].unit_bottom_padding = lv_obj_get_style_pad_bottom(w.unit, LV_PART_MAIN);
      lv_obj_set_style_pad_bottom(w.unit, shells_[i].unit_bottom_padding, LV_PART_MAIN);
      for (auto* reading : {w.icon, w.value, w.unit})
        lv_obj_set_style_text_opa(reading, LV_OPA_COVER, LV_PART_MAIN);
      lv_obj_set_style_transform_scale_x(
          w.sensor_container,
          lv_obj_get_style_transform_scale_x(w.sensor_container, LV_PART_MAIN),
          LV_PART_MAIN);
      lv_obj_set_style_transform_scale_y(
          w.sensor_container,
          lv_obj_get_style_transform_scale_y(w.sensor_container, LV_PART_MAIN),
          LV_PART_MAIN);
      // Reserve these style properties before any visible-page binding.
      lv_obj_set_width(w.sensor_container, shells_[i].sensor_width);
      lv_obj_set_width(w.value, shells_[i].value_width);
      lv_obj_set_align(w.sensor_container, shells_[i].sensor_align);
      lv_obj_set_pos(w.sensor_container, shells_[i].sensor_x, shells_[i].sensor_y);
      shells_[i].icon_layout=label_layout(w.icon);shells_[i].label_layout=label_layout(w.label);
      restore_label(w.icon,shells_[i].icon_layout);restore_label(w.label,shells_[i].label_layout);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.button, true);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE>(w.sensor_container, false);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CHECKABLE>(w.button, false);lv_obj_clear_state(w.button,LV_STATE_CHECKED);
      for(const auto selector:{static_cast<lv_style_selector_t>(LV_PART_MAIN),
           (static_cast<lv_style_selector_t>(LV_PART_MAIN)|static_cast<lv_style_selector_t>(LV_STATE_CHECKED))}) {
        lv_obj_set_style_bg_color(w.button,lv_color_hex(theme_.surface),selector);
        lv_obj_set_style_text_color(w.button,lv_color_hex(theme_.text),selector);
        lv_obj_set_style_transition(w.button,page_basic_no_transition(),selector);
      }
      for (const auto state : {LV_STATE_CHECKED, LV_STATE_PRESSED}) {
        const auto selector = static_cast<lv_style_selector_t>(LV_PART_MAIN) | state;
        lv_obj_set_style_bg_grad_dir(w.button, LV_GRAD_DIR_NONE, selector);
        lv_obj_set_style_bg_grad_color(w.button, lv_color_hex(theme_.surface), selector);
      }
      lv_obj_set_style_bg_color(
          w.button, lv_color_hex(theme_.surface),
          static_cast<lv_style_selector_t>(LV_PART_MAIN) | LV_STATE_PRESSED | LV_STATE_USER_1);
      lv_obj_set_style_text_color(
          w.button, lv_color_hex(theme_.text),
          static_cast<lv_style_selector_t>(LV_PART_MAIN) | LV_STATE_PRESSED | LV_STATE_USER_1);
      for (const auto selector :
           {static_cast<lv_style_selector_t>(LV_PART_MAIN) | LV_STATE_PRESSED | LV_STATE_USER_2,
            static_cast<lv_style_selector_t>(LV_PART_MAIN) | LV_STATE_PRESSED | LV_STATE_CHECKED |
                LV_STATE_USER_2})
        lv_obj_set_style_bg_color(w.button, lv_color_white(), selector);
      lv_obj_set_style_recolor_opa(w.button, LV_OPA_TRANSP,
                                   static_cast<lv_style_selector_t>(LV_PART_MAIN) | LV_STATE_DISABLED);
      lv_obj_set_style_opa(w.button, LV_OPA_COVER, LV_PART_MAIN);
      lv_obj_set_grid_cell(w.button,LV_GRID_ALIGN_STRETCH,0,1,LV_GRID_ALIGN_STRETCH,0,1);
      lv_obj_set_style_grid_cell_row_pos(w.button,0,LV_PART_MAIN);
      lv_obj_set_style_grid_cell_column_span(w.button,1,LV_PART_MAIN);
      lv_obj_set_style_grid_cell_row_span(w.button,1,LV_PART_MAIN);
      lv_label_set_long_mode(w.label,LV_LABEL_LONG_WRAP);
      for(auto *label:{w.icon,w.label,w.value,w.unit}){
        lv_label_set_text_static(label,"");
        lv_obj_set_style_text_color(label,lv_color_hex(theme_.text),LV_PART_MAIN);
        lv_obj_set_style_text_color(label, lv_color_hex(theme_.disabled_text),
                                    static_cast<lv_style_selector_t>(LV_PART_MAIN) | LV_STATE_DISABLED);
      }
      if(w.fill) {
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING>(w.fill, true);
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE>(w.fill, false);
        lv_obj_set_style_bg_opa(w.fill,LV_OPA_COVER,LV_PART_MAIN);
        lv_obj_set_style_border_width(w.fill,0,LV_PART_MAIN);lv_obj_set_style_shadow_width(w.fill,0,LV_PART_MAIN);
        lv_obj_set_style_pad_all(w.fill,0,LV_PART_MAIN);
        lv_obj_set_style_radius(w.fill,0,LV_PART_MAIN);lv_obj_set_style_bg_color(w.fill,lv_color_hex(theme_.active),LV_PART_MAIN);
        lv_obj_set_pos(w.fill,0,0);lv_obj_set_size(w.fill,0,0);lv_obj_move_background(w.fill);
        lv_obj_set_style_clip_corner(w.button,true,LV_PART_MAIN);
        for(auto *label:{w.icon,w.label,w.value,w.unit}) {
          espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS>(label, true);
          if(!lv_obj_add_event_cb(label,contrast_event,LV_EVENT_DRAW_TASK_ADDED,&shells_[i]))return false;
          ++shells_[i].contrast_callbacks;
        }
      }
      if(w.slider) {
        // Let a moving dimmer use native rounded corners. A bitmap mask forces
        // LVGL to render every strip to an intermediate ARGB layer first.
        lv_obj_set_style_bitmap_mask_src(w.button, nullptr, LV_STATE_USER_3);
        lv_slider_set_range(w.slider,0,100);lv_slider_set_value(w.slider,0,LV_ANIM_OFF);
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING>(w.slider, true);
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_EVENT_BUBBLE>(w.slider, false);
        for(const auto part:{LV_PART_MAIN,LV_PART_INDICATOR,LV_PART_KNOB}) {
          lv_obj_set_style_bg_opa(w.slider,LV_OPA_TRANSP,part);lv_obj_set_style_border_width(w.slider,0,part);
          lv_obj_set_style_shadow_width(w.slider,0,part);lv_obj_set_style_pad_all(w.slider,0,part);
          lv_obj_set_style_transition(w.slider,page_basic_no_transition(),part);
        }
        lv_obj_set_style_width(w.slider,0,LV_PART_KNOB);lv_obj_set_style_height(w.slider,0,LV_PART_KNOB);
        lv_obj_set_size(w.slider,0,0);lv_obj_move_to_index(w.slider,w.fill?1:0);
        if(!lv_obj_add_event_cb(w.slider,slider_guard,static_cast<lv_event_code_t>(LV_EVENT_ALL|LV_EVENT_PREPROCESS),&shells_[i]))return false;
        shells_[i].slider_guard_callback=true;
        if(!lv_obj_add_event_cb(w.slider,slider_event,LV_EVENT_ALL,&shells_[i]))return false;
        shells_[i].slider_callback=true;
      }
      if(w.forecast) {
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_IGNORE_LAYOUT>(w.forecast, true);
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE>(w.forecast, false);
        lv_obj_set_style_bg_color(w.forecast, lv_color_white(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(w.forecast,LV_OPA_TRANSP,LV_PART_MAIN);lv_obj_set_style_border_width(w.forecast,0,LV_PART_MAIN);
        lv_obj_set_style_pad_all(w.forecast,0,LV_PART_MAIN);lv_obj_set_style_shadow_width(w.forecast,0,LV_PART_MAIN);
        lv_obj_set_size(w.forecast,lv_pct(100),lv_pct(100));lv_obj_align(w.forecast,LV_ALIGN_TOP_LEFT,0,0);
        lv_obj_set_style_clip_corner(w.button,true,LV_PART_MAIN);
        lv_obj_set_style_bg_opa(w.forecast, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_radius(w.forecast, 0, LV_PART_MAIN);
        lv_obj_set_style_clip_corner(w.forecast, false, LV_PART_MAIN);
        if (!lv_obj_add_event_cb(w.forecast, forecast_event, LV_EVENT_ALL, &shells_[i])) return false;
        shells_[i].forecast_callback=true;
      }
      if (w.subpage_chevron) {
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_IGNORE_LAYOUT>(w.subpage_chevron, true);
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE>(w.subpage_chevron, false);
        lv_obj_set_style_text_opa(w.subpage_chevron, LV_OPA_70, LV_PART_MAIN);
        lv_obj_align(w.subpage_chevron, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
        lv_obj_move_foreground(w.subpage_chevron);
      }
      if(theme_.sensor_font)lv_obj_set_style_text_font(w.value,theme_.sensor_font,LV_PART_MAIN);
      if(lv_obj_add_event_cb(w.button,event,LV_EVENT_ALL,&shells_[i])==nullptr)return false;
      ++callbacks_;
    }
    initialized_=true;return true;
  }
  // Authenticated navigation activates the same typed press/click path as a
  // physical card, after the scene has selected and validated its live binding.
  // This dispatches no synthetic LVGL events and performs no direct service
  // send.
  bool activate(PageBindingToken token) {
    if (token.shell >= Slots || !same(token, shells_[token.shell].token) ||
        !input_enabled() || !actions_.valid ||
        !actions_.valid(actions_.owner, token))
      return false;
    auto &shell = shells_[token.shell];
    press(shell);
    if (!same(token, shell.token))
      return false;
    click(shell);
    return true;
  }
  // Scalar-only overlay notification: safe even during HA/LVGL dispatch.
  // Keep origin bindings/artwork alive. The scene also cancels queued commands
  // and includes input_enabled() in its shared input validator.
  void set_input_covered(bool covered) {
    if (covered && !input_covered_) {
      input_cancel_pending_ = true;
      for (auto& shell : shells_) shell.pressed = {};
    }
    input_covered_ = covered;
  }
  bool input_enabled() const { return !input_covered_ && !input_cancel_pending_ && !input_settling_; }
  // Call from safe scene maintenance before dispatching commands or reopening
  // grid input. A cover/uncover pair between ticks still cancels held gestures.
  bool settle_input() {
    if (page_lvgl_dispatching() || input_settling_) return false;
    if (!input_cancel_pending_) return true;
    input_settling_ = true;
    input_cancel_pending_ = false;
    for (auto& shell : shells_) {
      const auto token = shell.token;
      const bool dragging = shell.dragging;
      const bool kelvin_drag = dragging && temperature_card(shell) && temperature_;
      const auto temperature = kelvin_drag ? temperature_->read({token.configuration, token.card})
                                           : PageLightTemperatureSnapshot{};
      cancel_position_gesture(shell);
      if (!same(token, shell.token)) continue;
      if (kelvin_drag && temperature.dragging)
        temperature_->discard_finished({token.configuration, token.card}, temperature.fill_kelvin, state_);
      // Accepted seek/volume/group feedback survives an overlay. Only an
      // unfinished drag or timer's pending confirmation belongs to old input.
      if (dragging || timer_card(shell)) shell.pending_target = -1;
      lv_obj_clear_state(widgets_[shell.index].button, LV_STATE_PRESSED);
      if (token.binding) dirty_[shell.index] = true;
    }
    input_settling_ = false;
    return !input_cancel_pending_;
  }
  // Preview an accepted panel action in its originating card. This neither
  // mutates HA state nor dispatches a service call; pending display lasts 1.5s.
  bool preview_volume(PageBindingToken token, uint8_t percent) {
    if (token.shell >= Slots || !same(shells_[token.shell].token, token) || !feedback_current(token) ||
        !media_)
      return false;
    auto& shell = shells_[token.shell];
    if (!shell.definition || shell.definition->definition.kind != BasicCardKind::MEDIA_CONTROL ||
        !shell.definition->definition.media.volume_number)
      return false;
    const auto& definition = shell.definition->definition;
    const ConfigurationHandle card{token.configuration, token.card};
    PageMediaSourceSnapshot source;
    const auto volume = read_media_volume(state_, card, definition.entity, definition.media.volume_max);
    if (!media_->source_snapshot(card, definition.entity, source) || !source.available ||
        volume.mode != media::VolumeControlMode::ABSOLUTE)
      return false;
    shell.pending_target = std::min(percent, definition.media.volume_max);
    timed_feedback_ = true;
    shell.pending_ms = media_->now_ms();
    shell.gesture_connection = media_->connection_generation();
    dirty_[token.shell] = true;
    return true;
  }
  // Only the originating card holds the accepted value. HA keeps updating
  // the underlying snapshot, including any changes made by another controller.
  void preview_light_slider(PageBindingToken token, int target) {
    if (token.shell >= Slots || !same(shells_[token.shell].token, token) || !feedback_current(token)) return;
    auto& shell = shells_[token.shell];
    if (!light_slider_card(shell) || shell.dragging) return;
    shell.pending_target = target;
    shell.pending_ms = lv_tick_get();
    shell.gesture_connection = state_.connection_generation();
    timed_feedback_ = true;
    dirty_[token.shell] = true;
  }
  // Called only after a pooled device helper accepts a send. Keep existing
  // toggle feedback without treating queue admission as transport success.
  bool preview_device(PageBindingToken token, uint32_t connection, uint32_t revision) {
    if (token.shell >= Slots || !same(shells_[token.shell].token, token) || !feedback_current(token) ||
        connection != state_.connection_generation())
      return false;
    const auto* prepared = shells_[token.shell].definition;
    if (!prepared) return false;
    const auto& definition = prepared->definition;
    if (definition.kind != BasicCardKind::COVER_TOGGLE &&
        !(definition.kind == BasicCardKind::ACCESS && !definition.access.command &&
          definition.access.kind != BasicAccessKind::LOCK))
      return false;
    const auto primary = state_.read_attribute({token.configuration, token.card}, definition.entity, {});
    if (primary.status == PageEntityStatus::EXHAUSTED || primary.revision != revision) return false;
    lv_obj_add_state(widgets_[token.shell].button, LV_STATE_CHECKED);
    return true;
  }
  // Apply feedback only after a seek send was accepted in maintenance.
  bool preview_seek(PageBindingToken token, PageMediaSeekProof proof, uint8_t percent, float duration) {
    if (token.shell >= Slots || !same(shells_[token.shell].token, token) || !feedback_current(token) ||
        !media_ || proof.connection != media_->connection_generation())
      return false;
    auto& shell = shells_[token.shell];
    PageMediaPlaybackSnapshot snapshot;
    if (shell.dragging || !seek_card(shell) || !position_snapshot(shell, snapshot) ||
        !seek_available(snapshot) || snapshot.seek_revision != proof.revision ||
        snapshot.duration != duration || percent > 100)
      return false;
    shell.seek_revision = proof.revision;
    shell.pending_target = static_cast<float>(static_cast<double>(duration) * percent / 100);
    timed_feedback_ = true;
    shell.pending_ms = media_->now_ms();
    shell.gesture_connection = proof.connection;
    dirty_[token.shell] = true;
    return true;
  }
  bool preview_group(PageBindingToken token, bool grouped) {
    if (token.shell >= Slots || !same(shells_[token.shell].token, token) || !feedback_current(token) ||
        !media_)
      return false;
    auto& shell = shells_[token.shell];
    if (!group_card(shell)) return false;
    const auto& definition = shell.definition->definition;
    const ConfigurationHandle card{token.configuration, token.card};
    PageMediaSourceSnapshot source;
    const auto primary = state_.read_attribute(card, definition.entity, "");
    const auto members = state_.read_attribute(card, definition.entity, "group_members");
    if (!media_->source_snapshot(card, definition.entity, source) || !source.available ||
        primary.status != PageEntityStatus::AVAILABLE ||
        !media_group_source_available(primary.value.substr(0, HA_SHORT_STATE_MAX_LEN)) ||
        members.entity != definition.entity || members.status == PageEntityStatus::EXHAUSTED)
      return false;
    shell.pending_target = grouped ? 1 : 0;
    shell.membership_revision = media_->group_revision(card, definition.entity);
    shell.gesture_connection = media_->connection_generation();
    dirty_[token.shell] = true;
    return true;
  }
  bool prepare(const PageStore& store, size_t count) override {
    discard_prepared();
    if (!initialized_ || count != Slots) return false;
    TextCounter strings;
    size_t graph_count = 0;
    size_t summary_count = 0;
    bool has_weather = false, has_forecast = false, has_wind = false, has_cleaning = false, has_alarm = false;
    size_t forecast_frames = 0, numeric_sublabel_capacity = 0;
    size_t number_capacity=48,label_capacity=std::max<size_t>(65,std::max({theme_.back_label.size(),theme_.empty_label.size(),theme_.folder_label.size()})+1),unit_capacity=1;
    // Back labels are decoded by the layout compiler; their source order size
    // is a conservative, profile-bounded upper bound on decoded text bytes.
    for(PageId page=0;page<store.page_count();++page) {
      const auto *p=store.page(page);if(!p->navigable)continue;
      label_capacity=std::max(label_capacity,store.string(p->order).size()+1);
      for(CardId card=p->first_card;card<p->first_card+p->card_count;++card) {
        BasicCardDefinition view;
        GraphSettings graph;
        if (!prepare_basic_card(store, card, view, &strings, relay_, &graph)) return false;
        if (graph.hours) ++graph_count;
        if (view.confirmation && !actions_.confirmation) return false;
        if (view.kind == BasicCardKind::WIFI_QR) {
          if (!actions_.wifi_qr || !actions_.bound) return false;
          if (view.qr_tile) {
            if (!qr_tiles_ || !qr_tiles_->ready() || qr_tiles_->capacity() < Slots) return false;
            for (const auto& w : widgets_)
              if (!w.forecast) return false;
          }
        }
        if (view.kind == BasicCardKind::IMAGE) {
          if (!image_tiles_ || !image_tiles_->ready() || !actions_.image || !actions_.bound) return false;
          for (const auto& w : widgets_)
            if (!w.forecast) return false;
          label_capacity = std::max({label_capacity, view.entity.size() + 1, size_t{65}});
          for (const auto* key : {"Loading", "Unavailable", "Configure", "Too many"}) {
            const auto* caption = theme_.translate ? theme_.translate(key) : nullptr;
            label_capacity = std::max(label_capacity, std::strlen(caption ? caption : key) + 1);
          }
        }
        if (view.kind == BasicCardKind::COVER_COMMAND && !actions_.cover_command && !actions_.device)
          return false;
        has_alarm |= view.shows_alarm_subpage_icon();
        if (view.kind == BasicCardKind::ALARM) {
          if (!alarm_ || !actions_.alarm) return false;
          has_alarm |= view.alarm.panel && view.alarm.status_icon && !view.entity.empty();
          label_capacity = std::max<size_t>(label_capacity, 97);
          for (const auto* key :
               {"Alarm", "Unavailable", "Unknown", "Disarmed", "Armed Away", "Armed Home", "Armed Night",
                "Armed Vacation", "Armed Custom", "Arming", "Pending", "Triggered"}) {
            const auto* caption = theme_.translate ? theme_.translate(key) : nullptr;
            label_capacity = std::max(label_capacity, std::strlen(caption ? caption : key) + 1);
          }
        }
        if (view.kind == BasicCardKind::CLOCK) {
          if (!timezone_) return false;
          const auto* key = theme_.translate ? theme_.translate("World Clock") : nullptr;
          label_capacity = std::max({label_capacity, PageTimezoneRuntime::ACTIVE_OPTION_CAPACITY,
                                     view.entity.size() + 1, std::strlen(key ? key : "World Clock") + 1});
        }
        if (view.kind == BasicCardKind::CALENDAR) {
          if (!calendar_) return false;
          label_capacity = std::max<size_t>(label_capacity, 32);
          for (int month = 1; month <= 12; ++month) {
            const auto* key = calendar_month_key(month);
            const auto* caption = theme_.translate ? theme_.translate(key) : nullptr;
            label_capacity = std::max(label_capacity, std::strlen(caption ? caption : key) + 1);
          }
        }
        if (view.kind == BasicCardKind::CLEANING) {
          if (view.cleaning.mode != cleaning::Mode::STATUS && !actions_.cleaning && !actions_.device)
            return false;
          has_cleaning |=
              view.cleaning.automatic_icon && cleaning::needs_state(view.cleaning) && !view.entity.empty();
          if (view.cleaning.mode == cleaning::Mode::STATUS)
            for (const auto* key : {"Cleaning", "Mowing", "Docked", "Error", "Idle", "Paused", "Returning",
                                    "Unavailable", "Unknown"}) {
              const auto* caption = theme_.translate ? theme_.translate(key) : nullptr;
              label_capacity = std::max(label_capacity, std::strlen(caption ? caption : key) + 1);
            }
        }
        if (view.kind == BasicCardKind::ACCESS) {
          if (!access_ || (!actions_.access && !actions_.device)) return false;
          label_capacity = std::max<size_t>(label_capacity, 97);
        }
        if (view.kind == BasicCardKind::COVER_TOGGLE) {
          if (!cover_toggle_ || (!actions_.toggle && !actions_.device)) return false;
          label_capacity = std::max<size_t>(label_capacity, 97);
        }
        if (view.kind == BasicCardKind::TIMER) {
          if (!timer_ || !actions_.timer) return false;
          const auto* confirm = theme_.translate ? theme_.translate("Confirm") : nullptr;
          label_capacity = std::max(label_capacity, std::strlen(confirm ? confirm : "Confirm") + 1);
        }
        if (view.kind == BasicCardKind::LIGHT_TEMPERATURE) {
          if (!temperature_ || !actions_.light_temperature) return false;
          for (const auto& w : widgets_)
            if (!w.fill || !w.slider) return false;
          label_capacity = std::max<size_t>(label_capacity, HA_FRIENDLY_NAME_MAX_LEN + 1);
        }
        if (view.kind == BasicCardKind::NUMBER_SLIDER) {
          if (!number_slider_ || !actions_.number_slider) return false;
          for (const auto& w : widgets_)
            if (!w.fill || !w.slider) return false;
          label_capacity = std::max<size_t>(label_capacity, HA_FRIENDLY_NAME_MAX_LEN + 1);
          unit_capacity = std::max<size_t>(unit_capacity, HA_SHORT_STATE_MAX_LEN + 1);
        }
        if (view.kind == BasicCardKind::PERCENT_SLIDER) {
          if (!percent_slider_ || !actions_.percent_slider) return false;
          for (const auto& w : widgets_)
            if (!w.fill || !w.slider) return false;
          label_capacity = std::max<size_t>(label_capacity, HA_FRIENDLY_NAME_MAX_LEN + 1);
        }
        if (view.kind == BasicCardKind::LOCAL_RELAY && (!relay_ || !actions_.toggle)) return false;
        if (view.kind == BasicCardKind::SCREEN_LOCK) {
          if (!actions_.screen_locked || !actions_.screen_lock) return false;
          for (const auto* key : {"Screen Locked", "Screen Unlocked"}) {
            const auto* caption = theme_.translate ? theme_.translate(key) : nullptr;
            label_capacity = std::max(label_capacity, std::strlen(caption ? caption : key) + 1);
          }
        }

        if (view.kind == BasicCardKind::LOCAL_NUMBER || view.kind == BasicCardKind::LOCAL_TEXT) {
          if (!local_) return false;
          if (view.kind == BasicCardKind::LOCAL_TEXT) {
            if (local_->text_capacity() == SIZE_MAX) return false;
            label_capacity = std::max(label_capacity, local_->text_capacity() + 1);
          }
        }
        if (view.kind == BasicCardKind::WEATHER) {
          has_weather = true;
          if (view.weather.mode != BasicWeatherMode::CURRENT)
            unit_capacity = std::max<size_t>(unit_capacity, HA_SHORT_STATE_MAX_LEN + 1);
          if (view.weather.mode == BasicWeatherMode::WIND) has_wind = true;
        }
        if(view.kind==BasicCardKind::FORECAST) {
          has_weather=true;has_forecast=true;if(!forecasts_||!actions_.forecast)return false;
          for(const auto &w:widgets_)if(!w.forecast)return false;
        }
        if (view.kind == BasicCardKind::CLIMATE && !actions_.climate) return false;
        if (uses_numeric_sublabel(view)) numeric_sublabel_capacity = HA_STATE_TEXT_MAX_LEN + 1;
        if (view.supporting_information == BasicSupportingInformation::READING ||
            view.supporting_information == BasicSupportingInformation::MEDIA_PLAYER ||
            view.supporting_information == BasicSupportingInformation::MEDIA_SOURCE ||
            view.supporting_information == BasicSupportingInformation::MEDIA_TYPE)
          number_capacity = std::max(number_capacity, sizeof(BasicCardState::text));
        if(view.kind==BasicCardKind::ACTION&&actions_.action==nullptr)return false;
        if ((view.kind == BasicCardKind::FAN_SWITCH || view.kind == BasicCardKind::FAN_OSCILLATE)) {
          if (!fan_status_ || (!actions_.action && !actions_.device)) return false;
          label_capacity = std::max<size_t>(label_capacity, HA_FRIENDLY_NAME_MAX_LEN + 1);
          for (const auto status :
               {PageFanStatus::UNAVAILABLE, PageFanStatus::ON, PageFanStatus::OFF, PageFanStatus::UNSUPPORTED,
                PageFanStatus::OSCILLATING, PageFanStatus::STILL}) {
            const auto* key = PageFanStatusRuntime::text(status);
            const auto* translated = theme_.translate ? theme_.translate(key) : nullptr;
            label_capacity = std::max(label_capacity, std::strlen(translated ? translated : key) + 1);
          }
        }
        if (view.kind == BasicCardKind::FAN_DIRECTION && !actions_.action && !actions_.device) return false;
        if (view.kind == BasicCardKind::FAN_PRESET) {
          if (!actions_.control) return false;
          if (view.supporting_information != BasicSupportingInformation::HIDE)
            number_capacity = std::max(number_capacity, sizeof(BasicCardState::text));
        }
        if (view.kind == BasicCardKind::ACCESS || view.kind == BasicCardKind::ALARM)
          number_capacity = std::max<size_t>(number_capacity, 97);
        if (view.kind == BasicCardKind::OPTION_SELECT) {
          if (!actions_.control) return false;
          if (view.supporting_information != BasicSupportingInformation::HIDE)
            number_capacity = std::max(HA_STATE_TEXT_MAX_LEN + 1, number_capacity);
          label_capacity = std::max(label_capacity, view.entity.size() + 1);
        }
        if (view.kind == BasicCardKind::MEDIA_CONTROL &&
            (!media_ ||
             (view.media.kind == MediaActionKind::VOLUME ? !actions_.media_volume : !actions_.media_control)))
          return false;
        if (view.kind == BasicCardKind::MEDIA_COVER_ART) {
          if (!media_ || !artwork_ || !artwork_->ready() || !actions_.media_control || !actions_.bound ||
              !theme_.media_title_font || !theme_.media_title_font->line_height)
            return false;
          for (const auto& w : widgets_)
            if (!w.forecast) return false;
          const auto* idle = theme_.translate ? theme_.translate("Idle") : nullptr;
          label_capacity =
              std::max<size_t>(257, std::max(label_capacity, std::strlen(idle ? idle : "Idle") + 1));
          number_capacity = std::max<size_t>(number_capacity, 257);
        }
        if(view.kind==BasicCardKind::MEDIA_NOW_PLAYING) {
          if(!media_||!theme_.media_title_font||!theme_.media_title_font->line_height)return false;
          if(view.media.play_pause_background&&!actions_.media)return false;
          number_capacity=std::max<size_t>(number_capacity,257);label_capacity=std::max<size_t>(label_capacity,257);
        }
        if(view.kind==BasicCardKind::MEDIA_POSITION||(view.kind==BasicCardKind::MEDIA_NOW_PLAYING&&view.media.progress)) {
          if(!media_||!actions_.seek)return false;
          for(const auto &w:widgets_)if(!w.fill||!w.slider)return false;
        }
        if(view.kind==BasicCardKind::MEDIA_ACTION&&(actions_.media==nullptr||(view.media.kind==MediaActionKind::PLAYLIST&&!media_)))return false;
        if ((view.kind == BasicCardKind::LIGHT || view.kind == BasicCardKind::COVER ||
             view.kind == BasicCardKind::FAN_CONTROL) &&
            actions_.control == nullptr)
          return false;
        if(view.kind==BasicCardKind::COVER)for(const auto &w:widgets_)if(!w.fill)return false;
        if (((view.kind == BasicCardKind::MEDIA_ACTION || view.kind == BasicCardKind::MEDIA_POSITION ||
              view.kind == BasicCardKind::MEDIA_CONTROL) &&
             view.media.show_state) ||
            view.kind == BasicCardKind::TEXT || view.kind == BasicCardKind::CLIMATE ||
            view.kind == BasicCardKind::FAN_DIRECTION || view.kind == BasicCardKind::FAN_PRESET ||
            view.text_overlay || view.folder_mode == BasicFolderMode::TEXT ||
            view.folder_mode == BasicFolderMode::MOWER || view.folder_mode == BasicFolderMode::STATUS ||
            view.folder_mode == BasicFolderMode::ALARM ||
            view.action_display == BasicActionDisplay::TEXT)
          label_capacity = std::max<size_t>(label_capacity, 257);
        // Flights uses the supporting line for its configured or translated caption.
        const bool flights = view.kind == BasicCardKind::FLIGHTS;
        auto& caption_capacity = flights ? number_capacity : label_capacity;
        if (flights && view.label.empty() && !view.default_label_is_key)
          caption_capacity = std::max<size_t>(caption_capacity, HA_FRIENDLY_NAME_MAX_LEN + 1);
        if (view.default_label)
          caption_capacity = std::max(caption_capacity, std::strlen(basic_card_default_label(view, theme_.translate)) + 1);
        caption_capacity = std::max(caption_capacity, view.label.size() + 1);
        unit_capacity = std::max(unit_capacity, view.unit.size() + 1);
      }
    }
    if(has_forecast)for(PageId page=0;page<store.page_count();++page) {
      if(!store.page(page)->navigable)continue;
      std::array<PageCellLayout,Slots>cells{};PageBackAppearance back;
      if(!compile_page_layout(store,page,geometry_,cells.data(),Slots,&back))return false;
      size_t count=0;for(const auto &cell:cells)if(cell.visible&&!cell.back&&basic_card_is_forecast(store,cell.card))++count;
      forecast_frames=std::max(forecast_frames,count);
    }
    for(PageId page=1;page<store.page_count();++page) {
      size_t used=0;
      if(!collect_summary(store,page,nullptr,0,used)||used>SIZE_MAX-summary_count)return false;
      summary_count+=used;
    }
    if(has_weather) {
      for(const auto &row:espcontrol::weather::CONDITION_ROWS) {
        const auto *translated=theme_.translate?theme_.translate(row.label):nullptr;
        label_capacity=std::max(label_capacity,std::strlen(translated?translated:row.label)+1);
      }
      for(const auto *key:{"Unknown","Unavailable"}) {
        const auto *translated=theme_.translate?theme_.translate(key):nullptr;
        label_capacity=std::max(label_capacity,std::strlen(translated?translated:key)+1);
      }
      for (const auto* key : {"Rainfall", "Air Pressure", "Humidity", "Visibility", "Currently"}) {
        const auto* translated = theme_.translate ? theme_.translate(key) : nullptr;
        label_capacity = std::max(label_capacity, std::strlen(translated ? translated : key) + 1);
      }
      if (has_wind) {
        for (int direction = 0; direction < 8; ++direction) {
          const auto* key = wind::label(direction);
          const auto* translated = theme_.translate ? theme_.translate(key) : nullptr;
          label_capacity = std::max(label_capacity, std::strlen(translated ? translated : key) + 1);
        }
      }
    }
    label_capacity=std::max(label_capacity,strings.largest+1);
    unit_capacity=std::max(unit_capacity,strings.unit_largest+1);
    // Live temperature policy switches reuse these buffers for both suffixes.
    unit_capacity = std::max(
        {unit_capacity, theme_.temperature_unit.size() + 1, sizeof("°C")});
    const size_t records=store.card_count()*sizeof(Prepared);
    if(label_capacity>SIZE_MAX-unit_capacity-number_capacity)return false;
    const size_t base_stride = label_capacity + unit_capacity + number_capacity;
    if (numeric_sublabel_capacity > SIZE_MAX - base_stride) return false;
    const size_t stride = base_stride + numeric_sublabel_capacity;
    if(stride>(SIZE_MAX-records)/Slots)return false;
    const size_t text_end=records+Slots*stride;if(strings.bytes>SIZE_MAX-text_end)return false;
    const size_t strings_end=text_end+strings.bytes;
    const size_t padding=(alignof(CardId)-strings_end%alignof(CardId))%alignof(CardId);
    if(padding>SIZE_MAX-strings_end)return false;
    const size_t summary_offset=strings_end+padding;
    if(summary_count>(SIZE_MAX-summary_offset)/sizeof(CardId))return false;
    size_t bytes=summary_offset+summary_count*sizeof(CardId),weather_offset=0;
    if(has_weather) {
      const auto padding=(alignof(WeatherGlyphs)-bytes%alignof(WeatherGlyphs))%alignof(WeatherGlyphs);
      if(padding>SIZE_MAX-bytes||sizeof(WeatherGlyphs)>SIZE_MAX-bytes-padding)return false;
      weather_offset=bytes+padding;bytes=weather_offset+sizeof(WeatherGlyphs);
    }
    size_t cleaning_offset = 0;
    if (has_cleaning) {
      const auto padding =
          (alignof(CleaningGlyphs) - bytes % alignof(CleaningGlyphs)) % alignof(CleaningGlyphs);
      if (padding > SIZE_MAX - bytes || sizeof(CleaningGlyphs) > SIZE_MAX - bytes - padding) return false;
      cleaning_offset = bytes + padding;
      bytes = cleaning_offset + sizeof(CleaningGlyphs);
    }
    size_t alarm_offset = 0;
    if (has_alarm) {
      const auto padding = (alignof(AlarmGlyphs) - bytes % alignof(AlarmGlyphs)) % alignof(AlarmGlyphs);
      if (padding > SIZE_MAX - bytes || sizeof(AlarmGlyphs) > SIZE_MAX - bytes - padding) return false;
      alarm_offset = bytes + padding;
      bytes = alarm_offset + sizeof(AlarmGlyphs);
    }
    size_t frame_offset=0;
    if(forecast_frames) {
      const auto padding=(alignof(PageForecastFrame)-bytes%alignof(PageForecastFrame))%alignof(PageForecastFrame);
      if(padding>SIZE_MAX-bytes||forecast_frames>(SIZE_MAX-bytes-padding)/sizeof(PageForecastFrame))return false;
      frame_offset=bytes+padding;bytes=frame_offset+forecast_frames*sizeof(PageForecastFrame);
    }
    size_t graph_offset = 0;
    if (graph_count) {
      const size_t pad = (alignof(SensorGraph) - bytes % alignof(SensorGraph)) % alignof(SensorGraph);
      if (pad > SIZE_MAX - bytes || graph_count > (SIZE_MAX - bytes - pad) / sizeof(SensorGraph)) return false;
      graph_offset = bytes + pad;
      bytes = graph_offset + graph_count * sizeof(SensorGraph);
    }
    void *memory=allocator_.allocate(bytes);if(memory==nullptr)return false;
    staged_={memory,bytes,label_capacity,unit_capacity,stride,store.card_count()};staged_.number_capacity=number_capacity;
    staged_.numeric_sublabel_capacity = numeric_sublabel_capacity;
    if (has_alarm) {
      staged_.alarm = new (static_cast<char*>(memory) + alarm_offset) AlarmGlyphs{};
      for (size_t index = 0; index < static_cast<size_t>(AlarmCardGlyph::COUNT); ++index) {
        const auto* glyph =
            actions_.icon(actions_.owner, alarm_card_glyph_name(static_cast<AlarmCardGlyph>(index)), {});
        if (!glyph) {
          discard_prepared();
          return false;
        }
        staged_.alarm->glyphs[index] = glyph;
      }
    }
    if (has_cleaning) {
      staged_.cleaning = new (static_cast<char*>(memory) + cleaning_offset) CleaningGlyphs{};
      for (size_t index = 0; index < static_cast<size_t>(cleaning::Glyph::COUNT); ++index) {
        const auto* glyph =
            actions_.icon(actions_.owner, cleaning::glyph_name(static_cast<cleaning::Glyph>(index)), {});
        if (!glyph) {
          discard_prepared();
          return false;
        }
        staged_.cleaning->glyphs[index] = glyph;
      }
    }
    if(forecast_frames) {
      staged_.frames=reinterpret_cast<PageForecastFrame *>(static_cast<char *>(memory)+frame_offset);staged_.frame_count=forecast_frames;
      for(size_t frame=0;frame<forecast_frames;++frame)new(staged_.frames+frame)PageForecastFrame{};
    }
    if(has_weather) {
      staged_.weather=new(static_cast<char *>(memory)+weather_offset)WeatherGlyphs{};
      for(size_t index=0;index<espcontrol::weather::CONDITION_COUNT;++index) {
        const auto *glyph=actions_.icon(actions_.owner,espcontrol::weather::CONDITION_ROWS[index].icon,{});
        if(!glyph){discard_prepared();return false;}staged_.weather->glyphs[index]=glyph;
      }
      if(has_forecast){staged_.weather->loading=actions_.icon(actions_.owner,"Weather Cloudy Clock",{});if(!staged_.weather->loading){discard_prepared();return false;}}
      if (has_wind) {
        for (size_t direction = 0; direction < staged_.weather->wind.size(); ++direction) {
          const auto* glyph = actions_.icon(actions_.owner, wind::icon(direction), {});
          if (!glyph) { discard_prepared(); return false; }
          staged_.weather->wind[direction] = glyph;
        }
      }
    }
    std::memset(static_cast<char *>(memory)+records,0,Slots*stride);
    memory_.peak_bytes=std::max(memory_.peak_bytes,active_.bytes+bytes);
    if (graph_count)
      staged_.graphs = reinterpret_cast<SensorGraph*>(static_cast<char*>(memory) + graph_offset);
    TextWriter writer(static_cast<char *>(memory)+text_end,strings.bytes);
    for(CardId card=0;card<store.card_count();++card)new(prepared(staged_)+card) Prepared{};
    for(PageId page=0;page<store.page_count();++page) {
      const auto *p=store.page(page);if(!p->navigable)continue;
      for(CardId card=p->first_card;card<p->first_card+p->card_count;++card) {
        auto& view = prepared(staged_)[card];
        GraphSettings settings;
        if (!prepare_basic_card(store, card, view.definition, &writer, relay_, &settings)) {
          discard_prepared();
          return false;
        }
        const auto &d=view.definition;
        if (d.kind == BasicCardKind::NUMBER) {
          view.graph = nullptr;
          if (settings.hours) {
            auto* graph = new (staged_.graphs + staged_.graph_count) SensorGraph{};
            graph->card = card;
            graph->settings = settings;
            // A single History reply serves every style and page for this series.
            for (size_t i = 0; i < staged_.graph_count; ++i) {
              const auto& other = staged_.graphs[i];
              if (other.settings.hours == settings.hours && prepared(staged_)[other.card].definition.sensor == d.sensor) {
                graph->shared_request = true;
                break;
              }
            }
            ++staged_.graph_count;
            view.graph = graph;
          }
        }
        // These cards reuse the icon label for text.
        if (d.kind == BasicCardKind::CLOCK || d.kind == BasicCardKind::CALENDAR ||
            d.kind == BasicCardKind::TIMER ||
            (d.kind == BasicCardKind::MEDIA_CONTROL && d.media.volume_number)) {
          view.off = view.on = "";
          continue;
        }
        if (media_text(d.kind)) {
          view.off = view.on = actions_.icon(actions_.owner, "Music", {});
          if (!view.off) {
            discard_prepared();
            return false;
          }
          continue;
        }
        auto domain=d.entity.substr(0,d.entity.find('.'));
        if(d.kind==BasicCardKind::ICON)domain={};
        const auto fallback=d.kind==BasicCardKind::CLIMATE?std::string_view("Thermostat"):d.kind==BasicCardKind::FOLDER&&d.entity.empty()?std::string_view("Folder"):std::string_view("Auto");
        view.off=actions_.icon(actions_.owner,d.icon.empty()||d.icon=="Auto"?fallback:d.icon,domain);
        view.on=d.icon_on.empty()||d.icon_on=="Auto"?view.off:actions_.icon(actions_.owner,d.icon_on,domain);
        if (d.kind == BasicCardKind::IMAGE &&
            (!d.image.icon || page_image_entity_kind(d.entity) == PageImageEntityKind::UNSUPPORTED))
          view.on = actions_.icon(actions_.owner, "Image Card Loading", {});
        if (d.kind == BasicCardKind::ACCESS && d.access.command && d.access.status) {
          const auto configured = store.field(*store.card(card), CardField::ICON);
          const auto initial = !configured.empty() && configured != "Auto" ? configured
                               : d.sensor == "open" ? (d.access.kind == BasicAccessKind::GATE
                                                           ? std::string_view("Gate Open")
                                                           : std::string_view("Garage Open"))
                               : d.sensor == "stop" ? std::string_view("Stop")
                                                    : d.icon;
          view.access_initial = actions_.icon(actions_.owner, initial, domain);
          if (!view.access_initial) {
            discard_prepared();
            return false;
          }
        }
        if(!view.off||!view.on){discard_prepared();return false;}
      }
    }
    if(writer.used!=strings.bytes){discard_prepared();return false;}
    size_t summary_used=0;auto *summary=reinterpret_cast<CardId *>(static_cast<char *>(memory)+summary_offset);
    for(PageId page=1;page<store.page_count();++page) {
      size_t used=0;
      if(!collect_summary(store,page,summary+summary_used,summary_count-summary_used,used)){
        discard_prepared();return false;
      }
      if(used==0)continue;
      const auto owner=store.page(page)->owner;
      auto &parent=prepared(staged_)[owner];parent.summary=summary+summary_used;parent.summary_count=static_cast<uint16_t>(used);
      summary_used+=used;
    }
    if(summary_used!=summary_count){discard_prepared();return false;}
    return true;
  }
  void discard_prepared()override{release(staged_);}
  void activate_prepared(const PageStore &store)override {
    if(!staged_.arena)return;
    // Rotation and theme changes rebuild the view over the same immutable
    // store. Keep local history and the request schedule, even without HA.
    if (active_.graph_count && active_.graph_count == staged_.graph_count &&
        store_.generation() == store.generation() && store_.source_document() == store.source_document()) {
      std::copy_n(active_.graphs, active_.graph_count, staged_.graphs);
      staged_.sampling = active_.sampling;
    }
    // PageRendererRuntime has invalidated/unbound old shells before this call.
    detach_text();release(active_);active_=staged_;staged_={};store_=store;
  }
  void retire_active()override {
    if(!active_.arena)return;
    for (auto& shell : shells_) {
      clear_cover(shell);
      cancel_position_gesture(shell);
      shell.token = {};
      shell.pressed = {};
      shell.definition = nullptr;
      restore_label(widgets_[shell.index].icon, shell.icon_layout);
      restore_label(widgets_[shell.index].label, shell.label_layout);
      shell.back = {};
      shell.cell = {};
      shell.label = shell.unit = shell.number = nullptr;
      shell.fill_percent = 0;
      shell.frame = nullptr;
      shell.dragging = false;
      shell.pending_target = -1;
    }
    detach_text();for(const auto &w:widgets_){espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.button, true);if(w.forecast)espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.forecast, true);}
    release(active_);store_={};
    dirty_.reset();
    progress_dirty_.reset();
    media_layout_dirty_.reset();
  }
  void unbind(size_t index,PageBindingToken)override {
    if(index>=Slots)return;
    auto &s=shells_[index];
    clear_cover(s);
    const bool feedback=s.definition&&s.definition->definition.push_feedback;
    cancel_position_gesture(s);
    s.token={};s.pressed={};s.definition=nullptr;s.back={};s.cell={};s.label=s.unit=s.number=nullptr;
    const auto &w=widgets_[index];espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.button, true);
    for(const auto selector:{static_cast<lv_style_selector_t>(LV_PART_MAIN),
         static_cast<lv_style_selector_t>(LV_PART_MAIN)|static_cast<lv_style_selector_t>(LV_STATE_CHECKED)})
      lv_obj_set_style_transition(w.button,page_basic_no_transition(),selector);
    // Writing the existing background property cancels LVGL's running colour
    // transition. A press animation must not repaint this shell after rebind.
    if(feedback&&s.painted)for(const auto selector:{static_cast<lv_style_selector_t>(LV_PART_MAIN),
         static_cast<lv_style_selector_t>(LV_PART_MAIN)|static_cast<lv_style_selector_t>(LV_STATE_CHECKED)})
      lv_obj_set_style_bg_color(w.button,lv_color_hex(s.background),selector);
    lv_obj_clear_state(w.button, static_cast<lv_state_t>(LV_STATE_CHECKED | LV_STATE_PRESSED |
                                                         LV_STATE_USER_1 | LV_STATE_USER_2));
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.button, false);
    s.dragging=false;s.pending_target=-1;if(w.slider){espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.slider, true);espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.slider, false);lv_slider_set_value(w.slider,0,LV_ANIM_OFF);}
    s.frame=nullptr;if(w.forecast)espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.forecast, true);
    s.fill_percent=0;if(w.fill){espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.fill, true);lv_obj_set_size(w.fill,0,0);}
    dirty_[index] = false;
    progress_dirty_[index] = false;
    media_layout_dirty_[index] = false;
    // Hidden static text only refers to this port's reusable buffers or
    // firmware glyphs; keep it attached until rebind or arena retirement.
  }
  void bind(size_t index,const PageStore &,const PageCellLayout &cell,PageBackStyleView back,PageBindingToken token)override {
    if(index>=Slots||!active_.arena||(!cell.back&&cell.card>=active_.cards))return;
    auto &s=shells_[index];const auto &w=widgets_[index];
    s.active_child = NO_CARD;
    s.stacked_reading = false;
    s.bound_title = false;
    s.numeric_sublabel = false;
    restore_label(w.icon,s.icon_layout);restore_label(w.label,s.label_layout);
    lv_obj_set_style_text_opa(w.icon, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_text_font(w.unit, s.unit_font, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(w.unit, s.unit_bottom_padding, LV_PART_MAIN);
    lv_obj_set_style_pad_column(w.sensor_container, s.sensor_column_gap, LV_PART_MAIN);
    for (auto* reading : {w.value, w.unit})
      lv_obj_set_style_text_opa(reading, LV_OPA_COVER, LV_PART_MAIN);
    if (theme_.device_width_profile) {
      lv_obj_set_style_transform_scale_x(w.icon, theme_.icon_scale_x,
                                         LV_PART_MAIN);
      lv_obj_set_style_transform_scale_y(w.icon, theme_.icon_scale_y,
                                         LV_PART_MAIN);
      for (auto *object : {w.label, w.sensor_container}) {
        lv_obj_set_style_transform_scale_x(object, theme_.label_scale_x,
                                           LV_PART_MAIN);
        lv_obj_set_style_transform_scale_y(object, theme_.label_scale_y,
                                           LV_PART_MAIN);
      }
    }
    if (token.page != 0) {
      if (theme_.child_label_font)
        lv_obj_set_style_text_font(w.label, theme_.child_label_font,
                                   LV_PART_MAIN);
      if (theme_.child_unit_font)
        lv_obj_set_style_text_font(w.unit, theme_.child_unit_font,
                                   LV_PART_MAIN);
    }
    s.definition=cell.back?nullptr:prepared(active_)+cell.card;
    if (w.subpage_chevron) {
      const bool show = theme_.subpage_chevrons_enabled && s.definition && s.definition->definition.opens_subpage();
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.subpage_chevron, !show);
      if (show) {
        const auto* font = lv_obj_get_style_text_font(w.subpage_chevron, LV_PART_MAIN);
        lv_font_glyph_dsc_t metrics{};
        // The right-aligned glyph's left bearing is empty space the title can use.
        const int inset = single_glyph_metrics(font, lv_label_get_text(w.subpage_chevron), metrics)
                              ? std::max(0, metrics.adv_w - metrics.ofs_x)
                              : (font ? font->line_height : 0);
        lv_obj_set_style_pad_right(w.label, s.label_layout.right + inset + 2, LV_PART_MAIN);
      }
    }
    if (s.definition && s.definition->definition.kind == BasicCardKind::TEXT) {
      lv_label_set_long_mode(w.label, LV_LABEL_LONG_WRAP);
      lv_obj_set_size(w.label, lv_pct(100), LV_SIZE_CONTENT);
      lv_obj_set_style_max_height(w.label, lv_pct(100), LV_PART_MAIN);
      lv_obj_align(w.label, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    } else if (theme_.label_lines > 0) {
      const int lines = cell.row_span > 1 && theme_.label_lines_tall > 0
                            ? theme_.label_lines_tall
                            : theme_.label_lines;
      const auto *font = lv_obj_get_style_text_font(w.label, LV_PART_MAIN);
      const int height = font && font->line_height ? font->line_height : 16;
      lv_obj_set_style_max_height(
          w.label,
          height * lines +
              lv_obj_get_style_text_line_space(w.label, LV_PART_MAIN) *
                  (lines - 1),
          LV_PART_MAIN);
    }
    s.title_max_height = lv_obj_get_style_max_height(w.label, LV_PART_MAIN);
    lv_obj_set_align(w.sensor_container, s.sensor_align);
    lv_obj_set_pos(w.sensor_container, s.sensor_x, s.sensor_y);
    lv_obj_set_width(w.sensor_container, s.sensor_width);
    lv_obj_set_width(w.value, s.value_width);
    lv_obj_set_style_max_height(w.value, s.value_max_height, LV_PART_MAIN);
    lv_obj_set_style_translate_y(w.unit, 0, LV_PART_MAIN);
    if (lv_label_get_long_mode(w.value) != s.value_mode) lv_label_set_long_mode(w.value, s.value_mode);
    if (w.slider) lv_slider_set_range(w.slider, 0, 100);
    s.token=token;s.pressed={};s.cell=cell;s.back=back;
    // USER_1 enables the reserved press styles for cards with their own press colour.
    if (s.definition && has_pressed_color(s.definition->definition))
      lv_obj_add_state(w.button, LV_STATE_USER_1);
    else
      lv_obj_clear_state(w.button, LV_STATE_USER_1);
    if (s.definition && s.definition->definition.kind == BasicCardKind::WIFI_QR &&
        s.definition->definition.qr_tile)
      lv_obj_add_state(w.button, LV_STATE_USER_2);
    else
      lv_obj_clear_state(w.button, LV_STATE_USER_2);
    if (timer_card(s)) s.pending_target = -1;
    if (percent_card(s) || number_card(s) || temperature_card(s)) {
      lv_obj_align(w.icon, LV_ALIGN_TOP_LEFT, 0, 0);
      lv_obj_align(w.label, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    }
    if (s.definition && s.definition->definition.kind == BasicCardKind::CLEANING) {
      lv_label_set_long_mode(w.label, LV_LABEL_LONG_WRAP);
      lv_obj_set_width(w.label, lv_pct(100));
      lv_obj_align(w.label, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    }
    if (w.forecast) {
      lv_obj_set_style_bg_opa(w.forecast, LV_OPA_TRANSP, LV_PART_MAIN);
      lv_obj_set_style_radius(w.forecast, 0, LV_PART_MAIN);
      lv_obj_set_style_clip_corner(w.forecast, false, LV_PART_MAIN);
      lv_obj_set_size(w.forecast, lv_pct(100), lv_pct(100));
      lv_obj_align(w.forecast, LV_ALIGN_TOP_LEFT, 0, 0);
    }
    if (s.definition && s.definition->definition.kind == BasicCardKind::MEDIA_COVER_ART)
      artwork_->bind(token);
    if (s.definition && s.definition->definition.kind == BasicCardKind::WIFI_QR &&
        s.definition->definition.qr_tile)
      qr_tiles_->bind(token, s.definition->definition.qr_payload());
    if (s.definition && s.definition->definition.kind == BasicCardKind::IMAGE) {
      const auto& d = s.definition->definition;
      image_tiles_->bind(token,
                         {d.entity, d.image_trigger(), static_cast<camera::RefreshMode>(d.image.refresh),
                          static_cast<uint32_t>(d.image.interval_seconds) * 1000, d.image.fit,
                          d.supporting_information == BasicSupportingInformation::AGE,
                          d.supporting_information == BasicSupportingInformation::IMAGE_AGE});
      lv_label_set_long_mode(w.label, LV_LABEL_LONG_WRAP);
      lv_obj_set_width(w.label, lv_pct(100));
      lv_obj_set_height(w.label, LV_SIZE_CONTENT);
      lv_obj_align(w.label, LV_ALIGN_BOTTOM_LEFT, 0, 0);
      lv_obj_align(w.icon, LV_ALIGN_TOP_LEFT, 0, 0);
    }
    s.frame=nullptr;
    if(s.definition&&s.definition->definition.kind==BasicCardKind::FORECAST) {
      for(size_t frame=0;frame<active_.frame_count&&!s.frame;++frame) {
        bool used=false;for(const auto &other:shells_)used|=other.frame==active_.frames+frame;
        if(!used)s.frame=active_.frames+frame;
      }
      assert(s.frame);s.frame->count=0;
    }
    auto *text=static_cast<char *>(active_.arena)+active_.cards*sizeof(Prepared)+index*active_.stride;
    s.label=text;s.unit=text+active_.label_capacity;s.number=s.unit+active_.unit_capacity;
    lv_obj_set_grid_cell(w.button,LV_GRID_ALIGN_STRETCH,cell.column,cell.column_span,LV_GRID_ALIGN_STRETCH,cell.row,cell.row_span);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.button, false);
    const bool clickable =
        cell.back ||
        (s.definition &&
         (s.definition->definition.kind == BasicCardKind::TOGGLE ||
          s.definition->definition.kind == BasicCardKind::LOCAL_RELAY ||
          s.definition->definition.kind == BasicCardKind::SCREEN_LOCK ||
          s.definition->definition.kind == BasicCardKind::TIMER ||
          s.definition->definition.kind == BasicCardKind::COVER_COMMAND ||
          s.definition->definition.kind == BasicCardKind::COVER_TOGGLE ||
          s.definition->definition.kind == BasicCardKind::ACCESS ||
          s.definition->definition.kind == BasicCardKind::ALARM ||
          s.definition->definition.kind == BasicCardKind::IMAGE ||
          s.definition->definition.kind == BasicCardKind::WIFI_QR ||
          (s.definition->definition.kind == BasicCardKind::CLEANING &&
           s.definition->definition.cleaning.mode != cleaning::Mode::STATUS) ||
          s.definition->definition.opens_subpage() ||
          s.definition->definition.kind == BasicCardKind::CLIMATE ||
          s.definition->definition.kind == BasicCardKind::PERCENT_SLIDER ||
          s.definition->definition.kind == BasicCardKind::ACTION ||
          s.definition->definition.kind == BasicCardKind::LIGHT ||
          s.definition->definition.kind == BasicCardKind::FAN_CONTROL ||
          s.definition->definition.kind == BasicCardKind::FAN_SWITCH ||
          s.definition->definition.kind == BasicCardKind::FAN_OSCILLATE ||
          s.definition->definition.kind == BasicCardKind::FAN_DIRECTION ||
          s.definition->definition.kind == BasicCardKind::FAN_PRESET ||
          s.definition->definition.kind == BasicCardKind::OPTION_SELECT ||
          s.definition->definition.kind == BasicCardKind::COVER ||
          s.definition->definition.kind == BasicCardKind::FORECAST ||
          s.definition->definition.kind == BasicCardKind::MEDIA_ACTION ||
          s.definition->definition.kind == BasicCardKind::MEDIA_COVER_ART ||
          s.definition->definition.kind == BasicCardKind::MEDIA_CONTROL));
    if(clickable)espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.button, true);else espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.button, false);
    // Do not read the new state graph here: its activation may follow ours.
  }
  void redraw_frame(PageBindingToken token) {
    if (token.shell >= Slots) return;
    const auto& shell = shells_[token.shell];
    if (same(shell.token, token) && shell.cover_asset && widgets_[token.shell].forecast)
      lv_obj_invalidate(widgets_[token.shell].forecast);
  }
  void update(size_t index, PageBindingToken token) override {
    if (index >= Slots || !same(shells_[index].token, token)) return;
    dirty_[index] = false;
    progress_dirty_[index] = false;
    paint(index, token);
  }
  void update_changed(size_t index, PageBindingToken token) override {
    if (index >= Slots) return;
    // A simultaneous state, theme or resize event always needs a full paint.
    if (dirty_[index]) return update(index, token);
    if (!progress_dirty_[index] || !same(shells_[index].token, token)) return;
    progress_dirty_[index] = false;
    paint_position_feedback(shells_[index]);
  }

 private:
  bool feedback_current(PageBindingToken token) const {
    return actions_.bound ? actions_.bound(actions_.owner, token)
                          : actions_.valid && actions_.valid(actions_.owner, token);
  }
  static bool is_input(lv_event_code_t code) {
    return code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_PRESS_LOST ||
           code == LV_EVENT_RELEASED || code == LV_EVENT_CLICKED || code == LV_EVENT_SHORT_CLICKED ||
           code == LV_EVENT_LONG_PRESSED || code == LV_EVENT_LONG_PRESSED_REPEAT ||
           code == LV_EVENT_VALUE_CHANGED || code == LV_EVENT_KEY || code == LV_EVENT_ROTARY ||
           code == LV_EVENT_INDEV_RESET;
  }
  bool stop_covered_input(lv_event_t* event) const {
    if (input_enabled() || !is_input(lv_event_get_code(event))) return false;
    lv_event_stop_processing(event);
    return true;
  }
  static void ellipsize(lv_obj_t* label) {
    // LVGL resets the text offset and schedules a refresh even for the same mode.
    if (lv_label_get_long_mode(label) != LV_LABEL_LONG_DOT)
      lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
  }
  // Only a large number and a supporting line shown together need two text buffers.
  // Keep reservation and rendering in sync across all pages sharing these slots.
  static bool uses_numeric_sublabel(const BasicCardDefinition& card) {
    using Detail = BasicSupportingInformation;
    const auto detail = card.supporting_information;
    switch (card.kind) {
      case BasicCardKind::CLIMATE:
        return card.climate.number != ClimateCardNumber::ICON &&
               (card.climate.label != ClimateCardLabel::OFF || detail == Detail::FAN_MODE || detail == Detail::PRESET);
      case BasicCardKind::TIMER:
        return detail == Detail::STATUS || detail == Detail::FINISHES_AT;
      case BasicCardKind::MEDIA_POSITION:
        return detail == Detail::STATE || detail == Detail::TRACK_TITLE;
      case BasicCardKind::MEDIA_CONTROL:
        return card.media.volume_number && detail == Detail::STATE;
      default:
        return false;
    }
  }
  void paint(size_t index, PageBindingToken token) {
    if(index>=Slots||!same(shells_[index].token,token)||!active_.arena)return;
    auto &s=shells_[index];const auto &w=widgets_[index];
    BasicCardState value;BasicCardDefinition definition;
    const char *glyph="\xF3\xB0\x85\x81"; // MDI arrow-left, U+F0141
    bool number=false,checked=false;
    if(s.cell.back){value.label=s.back.custom_label.empty()?theme_.back_label:s.back.custom_label;definition.custom_off=s.back.custom_color;definition.off_color=s.back.background_color;}
    else {
      definition = s.definition->definition;
      value = read_basic_card(
          definition, {token.configuration, token.card}, state_, s.cell.column_span > 1 ? 2 : 1,
          theme_.temperature_unit, theme_.translate, media_, local_, relay_, fan_status_, percent_slider_,
          number_slider_, temperature_, timer_, cover_toggle_, access_, calendar_, timezone_, alarm_,
          definition.kind == BasicCardKind::SCREEN_LOCK && actions_.screen_locked(actions_.owner));
      if(group_card(s))group_feedback(s,value);
      if (timer_card(s)) timer_feedback(s, value);
      if (definition.folder_mode == BasicFolderMode::CHILDREN) {
        s.active_child = active_summary_child(s);
        value.on = s.active_child != NO_CARD;
      }
      if(definition.kind==BasicCardKind::FOLDER&&definition.folder_mode==BasicFolderMode::NUMBER&&value.label.empty())value.label=theme_.folder_label;
      if(definition.kind==BasicCardKind::EMPTY&&value.label.empty())value.label=theme_.empty_label;
      checked = definition.color_rules.empty() && value.on &&
                (definition.kind == BasicCardKind::TOGGLE || definition.active_color);
      number = definition.kind == BasicCardKind::CLOCK || definition.kind == BasicCardKind::CALENDAR ||
               definition.kind == BasicCardKind::TIMER ||
               (definition.kind == BasicCardKind::CLIMATE &&
                definition.climate.number != ClimateCardNumber::ICON) ||
               definition.kind == BasicCardKind::LOCAL_NUMBER ||
               definition.kind == BasicCardKind::NUMBER ||
               definition.kind == BasicCardKind::DURATION ||
               definition.kind == BasicCardKind::MEDIA_POSITION ||
               (definition.kind == BasicCardKind::MEDIA_CONTROL && definition.media.volume_number) ||
               definition.folder_mode == BasicFolderMode::NUMBER || definition.folder_mode == BasicFolderMode::POSITION ||
               definition.action_display == BasicActionDisplay::NUMBER ||
               (definition.kind == BasicCardKind::TOGGLE && !definition.text_overlay &&
                !definition.sensor.empty() && value.on);
      if (definition.supporting_information == BasicSupportingInformation::READING) number = false;
      const bool state_icon =
          definition.kind == BasicCardKind::TOGGLE || definition.kind == BasicCardKind::LOCAL_RELAY ||
          definition.kind == BasicCardKind::SCREEN_LOCK || definition.kind == BasicCardKind::FAN_SWITCH ||
          definition.kind == BasicCardKind::ICON || definition.kind == BasicCardKind::STATUS ||
          definition.kind == BasicCardKind::FAN_CONTROL || definition.kind == BasicCardKind::LIGHT ||
          definition.kind == BasicCardKind::LIGHT_TEMPERATURE ||
          definition.kind == BasicCardKind::COVER || definition.action_display == BasicActionDisplay::ICON ||
          definition.folder_mode == BasicFolderMode::ENTITY ||
          definition.folder_mode == BasicFolderMode::CLIMATE ||
          definition.folder_mode == BasicFolderMode::MOWER ||
          definition.folder_mode == BasicFolderMode::CHILDREN;
      if (value.alarm.dynamic_icon)
        glyph = active_.alarm->glyphs[static_cast<size_t>(value.alarm.glyph)];
      else if (definition.kind == BasicCardKind::CLEANING && definition.cleaning.automatic_icon &&
               value.cleaning.state_seen && cleaning::needs_state(definition.cleaning))
        glyph = active_.cleaning->glyphs[static_cast<size_t>(value.cleaning.glyph)];
      else if (definition.kind == BasicCardKind::WEATHER && definition.weather.mode == BasicWeatherMode::CURRENT)
        glyph = active_.weather->glyphs[value.weather_condition];
      else if (definition.kind == BasicCardKind::WEATHER && definition.weather.mode == BasicWeatherMode::WIND &&
               value.wind_direction >= 0)
        glyph = active_.weather->wind[wind::arrow_direction(value.wind_direction, definition.weather.reverse_arrow)];
      else
        glyph = definition.kind == BasicCardKind::ACCESS && definition.access.command &&
                        definition.access.status && !value.access.history.reported
                    ? s.definition->access_initial
                : definition.kind == BasicCardKind::ACCESS
                    ? (value.cover_icon_open ? s.definition->on : s.definition->off)
                : definition.kind == BasicCardKind::COVER_TOGGLE
                    ? (value.cover_icon_open ? s.definition->on : s.definition->off)
                : definition.kind == BasicCardKind::PERCENT_SLIDER
                    ? (value.percent_slider.icon_on ? s.definition->on : s.definition->off)
                : definition.kind == BasicCardKind::CLIMATE
                    ? (value.climate_icon_on ? s.definition->on : s.definition->off)
                : state_icon && value.on ? s.definition->on
                                         : s.definition->off;
    }
    const bool disabled = definition.kind == BasicCardKind::ACCESS &&
                          definition.access.kind == BasicAccessKind::GATE && !value.access.enabled;
    for (auto* object : {w.button, w.icon, w.label, w.value, w.unit}) {
      if (disabled)
        lv_obj_add_state(object, LV_STATE_DISABLED);
      else
        lv_obj_clear_state(object, LV_STATE_DISABLED);
    }
    for (auto* label : {w.icon, w.label, w.value, w.unit})
      lv_obj_set_style_text_color(label, lv_color_hex(theme_.disabled_text),
                                  static_cast<lv_style_selector_t>(LV_PART_MAIN) | LV_STATE_DISABLED);
    if (definition.kind == BasicCardKind::ACCESS) {
      if (disabled)
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.button, false);
      else
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.button, true);
    }
    const bool now_playing = media_text(definition.kind);
    if (definition.kind == BasicCardKind::MEDIA_CONTROL && definition.media.volume_number) {
      volume_feedback(s, value);
      lv_obj_align(w.sensor_container, LV_ALIGN_TOP_LEFT, 0, 0);
    }
    const bool percent_value = definition.kind == BasicCardKind::PERCENT_SLIDER;
    const bool slider_value = definition.supporting_information != BasicSupportingInformation::HIDE &&
        ((percent_value && !definition.hide_sublabel) || definition.kind == BasicCardKind::NUMBER_SLIDER ||
         definition.kind == BasicCardKind::LIGHT_TEMPERATURE);
    const auto supporting_text = value.supporting_text();
    const bool numeric_sublabel = number && value.numeric && !supporting_text.empty() &&
                                  uses_numeric_sublabel(definition);
    const bool text_reading = !supporting_text.empty() && !numeric_sublabel;
    if(definition.kind==BasicCardKind::MEDIA_POSITION||(now_playing&&definition.media.progress))position_feedback(s,value);
    if (definition.kind == BasicCardKind::PERCENT_SLIDER) percent_feedback(s, value);
    if (definition.kind == BasicCardKind::NUMBER_SLIDER) number_feedback(s, value);
    if (definition.kind == BasicCardKind::LIGHT_TEMPERATURE) temperature_feedback(s, value);
    if (!now_playing) {
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.label, false);
      write(w.label, s.label, active_.label_capacity,
            value.formatted_label ? std::string_view(value.text) : value.label, value.clock_city_label);
    }
    for(const auto selector:{static_cast<lv_style_selector_t>(LV_PART_MAIN),
         static_cast<lv_style_selector_t>(LV_PART_MAIN)|static_cast<lv_style_selector_t>(LV_STATE_CHECKED)})
      lv_obj_set_style_transition(w.button,definition.push_feedback?page_basic_push_transition():page_basic_no_transition(),selector);
    write(w.unit,s.unit,active_.unit_capacity,value.unit);
    if(now_playing){const char* empty="";if(lv_label_get_text(w.value)!=empty)lv_label_set_text_static(w.value,empty);}
    else {
      if (percent_value && slider_value) write_percent_sublabel(s, value.percent_slider);
      else write(w.value, s.number, active_.number_capacity,
                 text_reading ? supporting_text :
                 (value.numeric || slider_value) ? std::string_view(value.number) : std::string_view{});
      if (!numeric_sublabel) {
        if (theme_.icon_font) lv_obj_set_style_text_font(w.icon, theme_.icon_font, LV_PART_MAIN);
        set_card_icon(w.icon, glyph, s.icon_layout.left);
      }
      if (definition.kind == BasicCardKind::TEXT) {
        const auto* icon_font = glyph[0] ? lv_obj_get_style_text_font(w.icon, LV_PART_MAIN) : nullptr;
        // LVGL subtracts the margin from the parent height when resolving the percentage limit.
        const lv_coord_t margin = icon_font ? icon_font->line_height : s.label_layout.margin_top;
        if (lv_obj_get_style_margin_top(w.label, LV_PART_MAIN) != margin)
          lv_obj_set_style_margin_top(w.label, margin, LV_PART_MAIN);
      }
      const auto *label_font = s.token.page != 0 && theme_.child_label_font
                                   ? theme_.child_label_font
                                   : theme_.label_font;
      if (label_font)
        lv_obj_set_style_text_font(w.label, label_font, LV_PART_MAIN);
    }
    const bool weather_reading = definition.kind == BasicCardKind::WEATHER && value.numeric;
    const auto* sublabel_font = theme_.forecast_small_font ? theme_.forecast_small_font : s.unit_font;
    const bool was_stacked = s.stacked_reading;
    s.stacked_reading = weather_reading || slider_value || text_reading;
    s.numeric_sublabel = numeric_sublabel;
    s.bound_title = s.stacked_reading || s.numeric_sublabel || definition.kind == BasicCardKind::CLIMATE ||
                    definition.kind == BasicCardKind::LIGHT || definition.kind == BasicCardKind::FAN_CONTROL ||
                    definition.kind == BasicCardKind::TIMER ||
                    (definition.kind == BasicCardKind::MEDIA_CONTROL && definition.media.kind == MediaActionKind::CONTROL_MODAL) ||
                    (definition.kind == BasicCardKind::MEDIA_ACTION && definition.media.kind == MediaActionKind::PLAYLIST) ||
                    definition.hide_sublabel || definition.supporting_information == BasicSupportingInformation::HIDE;
    if (was_stacked && !s.stacked_reading) {
      lv_obj_align(w.label, s.label_layout.align, s.label_layout.x, s.label_layout.y);
      lv_obj_set_width(w.label, s.label_layout.width);
      lv_obj_set_style_max_height(w.label, s.title_max_height, LV_PART_MAIN);
      lv_label_set_long_mode(w.label, s.label_layout.mode);
      lv_obj_set_width(w.sensor_container, s.sensor_width);
      lv_obj_set_width(w.value, s.value_width);
      lv_obj_set_style_max_height(w.value, s.value_max_height, LV_PART_MAIN);
      lv_label_set_long_mode(w.value, s.value_mode);
    }
    if (s.bound_title) {
      lv_obj_set_align(w.label, LV_ALIGN_BOTTOM_LEFT);
      lv_obj_set_x(w.label, 0);
      lv_obj_set_width(w.label, lv_pct(100));
      ellipsize(w.label);
    }
    if (s.stacked_reading) {
      lv_obj_align(w.icon, LV_ALIGN_TOP_LEFT, 0, 0);
      lv_obj_set_style_text_font(w.unit, sublabel_font, LV_PART_MAIN);
      lv_obj_set_style_pad_bottom(w.unit, 0, LV_PART_MAIN);
      if (weather_reading)
        lv_obj_set_style_pad_column(w.sensor_container,
                                   lv_font_get_glyph_width(sublabel_font, ' ', 0), LV_PART_MAIN);
      for (auto* reading : {w.value, w.unit})
        lv_obj_set_style_text_opa(reading, value.alarm.history.triggered ? LV_OPA_COVER : LV_OPA_70,
                                  LV_PART_MAIN);
      int detail_height = sublabel_font->line_height;
      if (definition.kind == BasicCardKind::FLIGHTS && s.cell.row_span > 1)
        detail_height += sublabel_font->line_height + lv_obj_get_style_text_line_space(w.value, LV_PART_MAIN);
      lv_obj_set_style_max_height(w.value, detail_height, LV_PART_MAIN);
      if (text_reading || percent_value) {
        lv_obj_set_width(w.sensor_container, lv_pct(100));
        lv_obj_set_width(w.value, lv_pct(100));
        ellipsize(w.value);
      }
      lv_obj_align(w.sensor_container, LV_ALIGN_BOTTOM_LEFT, 0, 0);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, !glyph[0]);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.sensor_container, false);
    } else if (s.numeric_sublabel) {
      // Numeric cards can reuse their hidden icon widget for the supporting line.
      const int height = sublabel_font ? sublabel_font->line_height : 16;
      lv_obj_set_style_text_font(w.icon, sublabel_font, LV_PART_MAIN);
      lv_obj_set_style_text_opa(w.icon, LV_OPA_70, LV_PART_MAIN);
      lv_obj_set_width(w.icon, lv_pct(100));
      lv_obj_set_height(w.icon, height);
      ellipsize(w.icon);
      write(w.icon, s.number + active_.number_capacity, active_.numeric_sublabel_capacity, supporting_text);
      lv_obj_align(w.icon, LV_ALIGN_BOTTOM_LEFT, 0, 0);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, false);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.sensor_container, false);
    } else if (number) {
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, true);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.sensor_container, false);
    } else {
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, !glyph[0]);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.sensor_container, true);
    }
    if (s.bound_title) position_reading_title(s);
    const auto clock_layout =
        definition.kind == BasicCardKind::CLOCK
            ? clock_card_layout(definition.clock, definition.large_numbers && theme_.large_sensor_font,
                                s.cell.row_span, s.cell.column_span)
            : ClockCardLayout{};
    const bool large = definition.kind == BasicCardKind::CLOCK
                           ? clock_layout.large
                           : basic_number_large_font(definition, s.cell.row_span, s.cell.column_span);
    const int unit_offset =
        basic_number_unit_offset(!s.stacked_reading && large && theme_.large_sensor_font,
                                 theme_.large_sensor_font ? theme_.large_sensor_font->line_height : 0,
                                 theme_.large_sensor_unit_offset_percent);
    if (lv_obj_get_style_translate_y(w.unit, LV_PART_MAIN) != unit_offset)
      lv_obj_set_style_translate_y(w.unit, unit_offset, LV_PART_MAIN);
    if (definition.kind == BasicCardKind::CLOCK) {
      if (clock_layout.wide) {
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.label, true);
        lv_obj_align(w.sensor_container, clock_layout.center ? LV_ALIGN_CENTER : LV_ALIGN_LEFT_MID, 0, 0);
      } else {
        lv_obj_set_align(w.sensor_container, s.sensor_align);
        lv_obj_set_pos(w.sensor_container, s.sensor_x, s.sensor_y);
      }
    }
    const auto font = s.stacked_reading ? sublabel_font
                      : large && theme_.large_sensor_font ? theme_.large_sensor_font
                      : theme_.sensor_font                ? theme_.sensor_font
                                                          : s.value_font;
    if(font&&s.painted_font!=font){lv_obj_set_style_text_font(w.value,font,LV_PART_MAIN);s.painted_font=font;}
    if(checked!=lv_obj_has_state(w.button,LV_STATE_CHECKED)){if(checked)lv_obj_add_state(w.button,LV_STATE_CHECKED);else lv_obj_clear_state(w.button,LV_STATE_CHECKED);}
    const auto correct=[this](uint32_t raw){return correct_display_color(raw,theme_.red_percent,theme_.green_percent,theme_.blue_percent);};
    uint32_t background =
        definition.custom_off ? correct(definition.off_color)
        : (definition.kind == BasicCardKind::MEDIA_POSITION || (now_playing && definition.media.progress))
            ? theme_.media_surface
        : (definition.kind == BasicCardKind::LOCAL_NUMBER || definition.kind == BasicCardKind::LOCAL_TEXT ||
           definition.kind == BasicCardKind::OPTION_SELECT || definition.kind == BasicCardKind::NUMBER ||
           definition.kind == BasicCardKind::ICON ||
           definition.kind == BasicCardKind::TEXT || definition.kind == BasicCardKind::DURATION ||
           definition.kind == BasicCardKind::CLOCK || definition.kind == BasicCardKind::CALENDAR ||
           definition.kind == BasicCardKind::STATUS || definition.kind == BasicCardKind::WEATHER ||
           definition.kind == BasicCardKind::FORECAST || definition.kind == BasicCardKind::FLIGHTS ||
           definition.kind == BasicCardKind::IMAGE)
            ? theme_.sensor_surface
            : theme_.surface;
    if(checked)background=definition.custom_on?correct(definition.on_color):definition.custom_off&&!definition.theme_active?correct(active_card_color(definition.off_color)):theme_.active;
    if (value.sensor_color) background = correct(*value.sensor_color);
    const bool inline_qr = definition.kind == BasicCardKind::WIFI_QR && definition.qr_tile;
    if (inline_qr) background = 0xFFFFFF;
    const bool alarm_card = definition.kind == BasicCardKind::ALARM;
    const bool custom_pressed = has_pressed_color(definition);
    uint32_t pressed_background = custom_pressed && !alarm_card
                                      ? correct(darker_card_color(definition.off_color))
                                      : background;
    if (alarm_card) {
      const auto configured_on = definition.custom_on ? correct(definition.on_color)
                                 : definition.custom_off && !definition.theme_active
                                     ? correct(active_card_color(definition.off_color))
                                     : theme_.active;
      pressed_background =
          alarm_card_on_color(definition.alarm.panel, value.alarm.history.triggered, configured_on);
      if (checked)
        background = pressed_background;
      else if (!definition.custom_off && definition.alarm.theme_off)
        background = theme_.alarm_surface;
    }
    const auto foreground =
        alarm_card || checked || definition.custom_off || value.sensor_color ? display_text_color_for_bg(background) : theme_.text;
    const auto pressed_foreground = custom_pressed ? display_text_color_for_bg(pressed_background) : foreground;
    const auto paint_foreground =
        custom_pressed && lv_obj_has_state(w.button, LV_STATE_PRESSED) ? pressed_foreground : foreground;
    const auto pressed_selector =
        static_cast<lv_style_selector_t>(LV_PART_MAIN) | LV_STATE_PRESSED | LV_STATE_USER_1;
    const auto pressed_color = [&](lv_style_prop_t property, uint32_t raw) {
      lv_style_value_t current{};
      const auto color = lv_color_hex(raw);
      if (lv_obj_get_local_style_prop(w.button, property, &current, pressed_selector) != LV_STYLE_RES_FOUND ||
          lv_color_to_u32(current.color) != lv_color_to_u32(color)) {
        current.color = color;
        lv_obj_set_local_style_prop(w.button, property, current, pressed_selector);
      }
    };
    if (inline_qr) {
      for (const auto selector :
           {static_cast<lv_style_selector_t>(LV_PART_MAIN) | LV_STATE_PRESSED | LV_STATE_USER_2,
            static_cast<lv_style_selector_t>(LV_PART_MAIN) | LV_STATE_PRESSED | LV_STATE_CHECKED |
                LV_STATE_USER_2})
        lv_obj_set_style_bg_color(w.button, lv_color_white(), selector);
    }
    if (custom_pressed) {
      pressed_color(LV_STYLE_BG_COLOR, pressed_background);
      pressed_color(LV_STYLE_TEXT_COLOR, pressed_foreground);
    }
    // Both selectors were reserved at startup. Reset them on every bind so a
    // plain card or Back never inherits the preceding card's active pattern.
    for (const auto state : {LV_STATE_CHECKED, LV_STATE_PRESSED}) {
      const auto selector = static_cast<lv_style_selector_t>(LV_PART_MAIN) | state;
      const auto color = state == LV_STATE_PRESSED ? pressed_background : background;
      lv_obj_set_style_bg_grad_color(w.button, lv_color_hex(card_pattern_highlight_color(color)), selector);
      lv_obj_set_style_bg_grad_dir(w.button, definition.on_pattern ? LV_GRAD_DIR_HOR : LV_GRAD_DIR_NONE,
                                   selector);
    }
    if (!s.painted || s.background != background || s.foreground != paint_foreground) {
      for(const auto selector:{static_cast<lv_style_selector_t>(LV_PART_MAIN),(static_cast<lv_style_selector_t>(LV_PART_MAIN)|static_cast<lv_style_selector_t>(LV_STATE_CHECKED))}) {
        lv_obj_set_style_bg_color(w.button,lv_color_hex(background),selector);
        lv_obj_set_style_text_color(w.button,lv_color_hex(foreground),selector);
      }
      for (auto* label : {w.icon, w.label, w.value, w.unit, w.subpage_chevron}) {
        if (label) lv_obj_set_style_text_color(label, lv_color_hex(paint_foreground), LV_PART_MAIN);
      }
      s.painted = true;
      s.background = background;
      s.foreground = paint_foreground;
    }
    if(w.fill) {
      if (definition.kind == BasicCardKind::PERCENT_SLIDER ||
          definition.kind == BasicCardKind::NUMBER_SLIDER ||
          definition.kind == BasicCardKind::LIGHT_TEMPERATURE ||
          definition.kind == BasicCardKind::MEDIA_POSITION || (now_playing && definition.media.progress) ||
          (definition.kind == BasicCardKind::COVER && value.fill_percent)) {
        s.fill_percent=value.fill_percent;update_fill_geometry(s);
        const auto fill_color =
            definition.kind == BasicCardKind::LIGHT_TEMPERATURE && value.light_temperature.color
                ? light_temperature::fill_color(value.light_temperature.fill_kelvin)
            : (definition.kind == BasicCardKind::MEDIA_POSITION || (now_playing && definition.media.progress))
                ? (definition.custom_off ? correct(card_progress_color(definition.off_color))
                                         : theme_.surface)
            : definition.custom_on ? correct(definition.on_color)
            : definition.custom_off && !definition.theme_active
                ? ((definition.kind == BasicCardKind::PERCENT_SLIDER ||
                    definition.kind == BasicCardKind::NUMBER_SLIDER ||
                    definition.kind == BasicCardKind::LIGHT_TEMPERATURE)
                       ? card_slider_fill_color(correct(definition.off_color))
                       : correct(active_card_color(definition.off_color)))
                : theme_.active;
        lv_obj_set_style_bg_color(w.fill,lv_color_hex(fill_color),LV_PART_MAIN);
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.fill, pointer_preview(s));
      } else {
        s.fill_percent = 0;
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.fill, true);
        lv_obj_set_size(w.fill, 0, 0);
      }
    }
    if (now_playing) media_layout_dirty_[index] = true;
    if(definition.kind==BasicCardKind::FORECAST)update_forecast(s);
    else if (definition.kind == BasicCardKind::IMAGE)
      update_image(s, value);
    else if (inline_qr)
      update_qr(s);
    else if (w.forecast && definition.kind != BasicCardKind::MEDIA_COVER_ART)
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.forecast, true);
  }

 public:
  void finish_update() override {
    if (media_layout_dirty_.none() || media_finishing_) return;
    media_finishing_ = true;
    // Include any other media tiles resized while resolving the grid. Only
    // changed labels need their text decoded and measured again.
    lv_obj_update_layout(widgets_[0].button);
    const auto layout = media_layout_dirty_;
    media_layout_dirty_.reset();
    for (auto& shell : shells_)
      if (layout[shell.index]) {
        const auto value =
            read_basic_card(shell.definition->definition, {shell.token.configuration, shell.token.card},
                            state_, 2, theme_.temperature_unit, theme_.translate, media_);
        prepare_now_playing_text(shell, value);
      }
    lv_obj_update_layout(widgets_[0].button);
    for (auto& shell : shells_)
      if (layout[shell.index]) {
        const auto& w = widgets_[shell.index];
        if (shell.media_placeholder) continue;
        // Native DOTS retains the full text's measured height after truncation.
        lv_obj_set_height(w.icon, lv_obj_get_height(w.icon));
        write_media_label(w.icon, shell.number, active_.number_capacity, shell.number,
                          media_title_lines(shell), true);
        if (shell.definition->definition.kind == BasicCardKind::MEDIA_COVER_ART && shell.cell.row_span >= 2 &&
            shell.cell.column_span >= 2)
          lv_obj_align_to(w.label, w.icon, LV_ALIGN_OUT_BOTTOM_LEFT, 0,
                          std::max<int32_t>(0, lv_obj_get_style_pad_top(w.button, LV_PART_MAIN) / 2));
        if (!espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(w.label))
          write_media_label(w.label, shell.label, active_.label_capacity, shell.label, 1, true);
      }
    media_finishing_ = false;
    dirty_ |= media_layout_dirty_;
  }
  void suspend() override {
    for (auto& shell : shells_) {
      clear_cover(shell);
      cancel_position_gesture(shell);
      shell.pending_target = -1;
    }
  }
  // Request a bounded series through the companion, pacing cards to avoid an
  // API burst. A missing companion costs no pending callbacks or retries per tick.
  template<typename Platform> void request_graphs(Platform& platform) {
    auto& a = active_;
    if (!a.graph_count) return;
    auto& timing = a.sampling;
    const auto now = lv_tick_get();
    // Checking for a subscribed HA client need not run on every display frame.
    if (timing.history_poll && now - timing.history_poll < 500) return;
    timing.history_poll = now;
    const auto connection = platform.history_connection();
    if (connection != timing.history_connection) {
      timing.history_connection = connection;
      timing.history_cursor = 0;
      timing.history_tick = now;
      timing.history_wait = 2500;
    }
    if (!connection || now - timing.history_tick < timing.history_wait) return;
    timing.history_tick = now;
    timing.history_wait = 1000;
    auto& graph = a.graphs[timing.history_cursor];
    const auto sensor = prepared(a)[graph.card].definition.sensor;
    if (!platform.request_history(sensor, graph.settings.hours)) {
      timing.history_wait = 5000;
      return;
    }
    do {
      ++timing.history_cursor;
    } while (timing.history_cursor < a.graph_count && a.graphs[timing.history_cursor].shared_request);
    if (timing.history_cursor == a.graph_count) {
      timing.history_cursor = 0;
      timing.history_wait = 300000;
    }
  }

  bool merge_graphs(std::string_view sensor, int hours, std::string_view csv,
                    uint32_t age_ms = 0, bool visible = true) {
    if (!active_.graph_count) return false;
    sample_graphs(visible);
    bool accepted = false;
    const auto now = lv_tick_get();
    for (size_t i = 0; i < active_.graph_count; ++i) {
      auto& graph = active_.graphs[i];
      if (graph.settings.hours != hours || prepared(active_)[graph.card].definition.sensor != sensor) continue;
      // A reply may straddle a sampling boundary. Preserve the newer local
      // point whether or not the sampling loop has already advanced the ring.
      const unsigned offset = graph.started && age_ms > now - graph.start ? 1 : 0;
      bool changed;
      if (!graph.merge_history(csv, changed, offset)) continue;
      accepted = true;
      if (changed && visible) invalidate_graph(graph);
    }
    return accepted;
  }

  void sample_graphs(bool visible) {
    auto& a = active_;
    if (!a.graph_count) return;
    auto& timing = a.sampling;
    const auto now = lv_tick_get();
    const auto previous = timing.graph_revision;
    const auto revision = state_.revision();
    // All intervals are multiples of one minute, starting on the same tick.
    // Advance quiet graphs from the cached endpoint without rereading HA.
    constexpr uint32_t minute = 60000;
    const bool first = !a.graphs[0].started;
    if (first) timing.last_sample = now;
    const uint32_t elapsed = now - timing.last_sample;
    if (!first && elapsed < minute && revision == previous) return;
    timing.last_sample += elapsed / minute * minute;
    timing.graph_revision = revision;
    for (size_t i = 0; i < a.graph_count; ++i) {
      auto& graph = a.graphs[i];
      const auto card = static_cast<CardId>(graph.card);
      const ConfigurationHandle handle{store_.generation(), card};
      float reading = graph.live;
      if (first || (revision != previous && state_.changed_since(handle, previous))) {
        const auto& d = prepared(a)[card].definition;
        reading = sensor_graph_value(state_.read_attribute(handle, d.sensor, ""));
      } else if (!graph.due(now)) {
        continue;
      }
      if (graph.update(now, reading) && visible) invalidate_graph(graph);
    }
  }
  // Standalone renderers maintain their own producers. A native scene already
  // advances them before rendering, including while the display is suspended.
  void use_scene_maintenance() { scene_maintained_ = true; }
  bool state_changed() const override {
    if (!scene_maintained_) {
      if (local_) local_->loop();
      if (fan_status_) fan_status_->loop();
      if (percent_slider_) percent_slider_->loop();
      if (number_slider_) number_slider_->loop();
      if (temperature_) temperature_->loop();
      if (timer_) timer_->loop();
      if (cover_toggle_) cover_toggle_->loop();
      if (access_) access_->loop();
      if (alarm_) alarm_->loop();
    }

    // Sample each owner once before painting. Keep pending bits until update()
    // so a second poll cannot consume a change or lose a simultaneous report.
    using Kind = BasicCardKind;
    const auto bit = [](Kind kind) { return uint64_t{1} << static_cast<unsigned>(kind); };
    static_assert(static_cast<unsigned>(Kind::SCREEN_LOCK) < 64);
    uint64_t kinds = 0;
    const auto observe = [&](auto* owner, uint64_t& seen, Kind kind) {
      if (!owner) return;
      const auto current = owner->revision();
      if (current != seen) {
        kinds |= bit(kind);
        seen = current;
      }
    };
    observe(alarm_, seen_alarm_, Kind::ALARM);
    observe(timezone_, seen_timezone_, Kind::CLOCK);
    observe(calendar_, seen_calendar_, Kind::CALENDAR);
    observe(access_, seen_access_, Kind::ACCESS);
    observe(qr_tiles_, seen_qr_tiles_, Kind::WIFI_QR);
    observe(cover_toggle_, seen_cover_toggle_, Kind::COVER_TOGGLE);
    observe(timer_, seen_timer_, Kind::TIMER);
    observe(temperature_, seen_temperature_, Kind::LIGHT_TEMPERATURE);
    observe(number_slider_, seen_number_slider_, Kind::NUMBER_SLIDER);
    observe(percent_slider_, seen_percent_slider_, Kind::PERCENT_SLIDER);
    observe(fan_status_, seen_fan_status_, Kind::FAN_SWITCH);
    if (kinds & bit(Kind::FAN_SWITCH)) kinds |= bit(Kind::FAN_OSCILLATE);
    observe(relay_, seen_relay_, Kind::LOCAL_RELAY);
    observe(forecasts_, seen_forecast_, Kind::FORECAST);
    const bool locked = actions_.screen_locked && actions_.screen_locked(actions_.owner);
    if (locked != seen_screen_locked_) kinds |= bit(Kind::SCREEN_LOCK);
    seen_screen_locked_ = locked;

    const auto media_revision = media_ ? media_->revision() : 0;
    bool playback_tick = false;
    if (media_ && media_revision != seen_media_) {
      const auto media_state = media_->state_revision();
      playback_tick = media_state == seen_media_state_;
      if (!playback_tick)
        kinds |= bit(Kind::MEDIA_ACTION) | bit(Kind::MEDIA_CONTROL) | bit(Kind::MEDIA_POSITION) |
                 bit(Kind::MEDIA_NOW_PLAYING) | bit(Kind::MEDIA_COVER_ART);
      seen_media_state_ = media_state;
      seen_media_ = media_revision;
    }
    // Camera tiles and cover art share the image pool. A revision reports
    // pool activity, so compare each visible image with its current display.
    const auto tiles = image_tiles_ ? image_tiles_->revision() : 0;
    const auto covers = artwork_ ? artwork_->revision() : 0;
    const bool images_changed = tiles != seen_image_tiles_ || covers != seen_artwork_;
    const auto state = state_.revision();
    const auto local = local_ ? local_->revision() : 0;
    const bool theme = theme_.revision != seen_theme_;
    const bool changed = theme || kinds || playback_tick || images_changed || state != seen_state_ || local != seen_local_;
    if (!changed && !timed_feedback_) return dirty_.any() || progress_dirty_.any();
    timed_feedback_ = false;
    for (const auto& shell : shells_) {
      if (!shell.token.binding) continue;
      if (shell.pending_target >= 0 && light_slider_card(shell)) {
        if (light_slider_settling(lv_tick_get(), shell.pending_ms))
          timed_feedback_ = true;
        else
          dirty_[shell.index] = true;
      } else if (media_ && shell.pending_target >= 0 && !timer_card(shell) && !group_card(shell)) {
        if (static_cast<uint32_t>(media_->now_ms() - shell.pending_ms) >= pending_timeout(shell))
          dirty_[shell.index] = true;
        else
          timed_feedback_ = true;
      }
      if (!changed || dirty_[shell.index]) continue;
      if (theme) {
        dirty_[shell.index] = true;
        continue;
      }
      if (!shell.definition) continue;  // Back only depends on the theme.
      const auto& definition = shell.definition->definition;
      const auto kind = definition.kind;
      const bool kind_changed = (kinds & bit(kind)) &&
          ((kind != Kind::FAN_SWITCH && kind != Kind::FAN_OSCILLATE) ||
           definition.supporting_information != BasicSupportingInformation::STATUS);
      const ConfigurationHandle card{shell.token.configuration, shell.token.card};
      if (playback_tick && seek_card(shell)) progress_dirty_[shell.index] = true;
      if (kind_changed ||
          (images_changed && image_changed(shell)) ||
          (local != seen_local_ && (kind == Kind::LOCAL_NUMBER || kind == Kind::LOCAL_TEXT) &&
           local_->changed_since(card, seen_local_)) ||
          (state != seen_state_ && state_.changed_since(card, seen_state_))) {
        dirty_[shell.index] = true;
        continue;
      }
      const bool relays = kinds & bit(Kind::LOCAL_RELAY);
      if (shell.definition->summary_count && (state != seen_state_ || relays) &&
          summary_changed(shell, state != seen_state_, relays))
        dirty_[shell.index] = true;
    }
    seen_theme_ = theme_.revision;
    seen_state_ = state;
    seen_local_ = local;
    seen_image_tiles_ = tiles;
    seen_artwork_ = covers;
    return dirty_.any() || progress_dirty_.any();
  }
  PageBasicMemory memory()const{auto m=memory_;m.fixed_bytes=sizeof(*this);m.borrowed_widgets=Slots*6;for(const auto &w:widgets_)m.borrowed_widgets+=(w.fill?1:0)+(w.forecast?1:0)+(w.slider?1:0);m.forecast_frames=active_.frame_count;m.active_bytes=active_.bytes;m.staged_bytes=staged_.bytes;return m;}
 private:
  void invalidate_graph(const SensorGraph& graph) {
    for (const auto& shell : shells_) {
      if (shell.token.binding && shell.definition == &prepared(active_)[graph.card])
        lv_obj_invalidate(widgets_[shell.index].button);
    }
  }
  bool shell_changed(size_t index) const override {
    return index < Slots && (dirty_[index] || progress_dirty_[index]);
  }
  bool collect_summary(const PageStore &store,PageId page_id,CardId *cards,size_t capacity,size_t &used)const {
    used=0;const auto *page=store.page(page_id);if(!page||!page->navigable)return true;
    const auto *owner=store.card(page->owner);if(!owner)return false;
    if(!store.field(*owner,CardField::ENTITY).empty()||store.field(*owner,CardField::SENSOR)!="indicator")return true;
    return collect_summary_cards(store,page_id,cards,capacity,used);
  }
  bool collect_summary_cards(const PageStore &store,PageId page_id,CardId *cards,size_t capacity,size_t &used)const {
    if(store.page_depth(page_id)>2)return false;
    std::array<PageCellLayout,Slots>cells{};PageBackAppearance back;
    if(!compile_page_layout(store,page_id,geometry_,cells.data(),Slots,&back))return false;
    for(size_t index=0;index<Slots;++index) {
      const auto &cell=cells[index];
      if(!cell.visible||cell.back||cell.card==NO_CARD)continue;
      bool duplicate=false;
      for(size_t previous=0;previous<index;++previous)
        duplicate|=cells[previous].visible&&!cells[previous].back&&cells[previous].card==cell.card;
      if(duplicate)continue;
      const auto *card=store.card(cell.card);if(!card)return false;
      if(!basic_folder_child_indicator(store,cell.card).empty()) {
        if(used==UINT16_MAX || (cards && used>=capacity))return false;
        if(cards)new(cards+used)CardId(cell.card);
        ++used;
      }
      const auto *target=store.page(card->target);
      if(target && target->navigable &&
         (target->parent!=page_id || !collect_summary_cards(store,card->target,cards,capacity,used)))return false;
    }
    return true;
  }
  struct TextCounter final:BasicCardTextSink {
    bool copy(std::string_view value,std::string_view &out)override {
      largest=std::max(largest,value.size());return count(value,out);
    }
    bool copy_metadata(std::string_view value,std::string_view &out)override{return count(value,out);}
    bool copy_unit(std::string_view value,std::string_view &out)override{unit_largest=std::max(unit_largest,value.size());return count(value,out);}
    bool count(std::string_view value,std::string_view &out){if(value.size()>SIZE_MAX-bytes)return false;bytes+=value.size();out={};return true;}
    size_t bytes{0},largest{0},unit_largest{0};
  };
  struct TextWriter final:BasicCardTextSink {
    TextWriter(char *memory,size_t capacity):memory(memory),capacity(capacity){}
    bool copy(std::string_view value,std::string_view &out)override {
      if(value.size()>capacity-used)return false;
      if(!value.empty())std::memcpy(memory+used,value.data(),value.size());
      out={memory+used,value.size()};used+=value.size();return true;
    }
    char *memory;size_t capacity,used{0};
  };
  struct Prepared {
    BasicCardDefinition definition;
    const char *off{nullptr}, *on{nullptr};
    // Only one of a folder summary, access glyph or numeric history can apply.
    union {
      const CardId* summary{nullptr};
      SensorGraph* graph;
      const char* access_initial;
    };
    uint16_t summary_count{0};
  };
  struct CleaningGlyphs {
    std::array<const char*, static_cast<size_t>(cleaning::Glyph::COUNT)> glyphs{};
  };
  struct AlarmGlyphs {
    std::array<const char*, static_cast<size_t>(AlarmCardGlyph::COUNT)> glyphs{};
  };
  struct WeatherGlyphs {
    std::array<const char*, espcontrol::weather::CONDITION_COUNT> glyphs{};
    std::array<const char*, 8> wind{};
    const char* loading{nullptr};
  };
  struct Arena {
    void* arena{nullptr};
    size_t bytes{0}, label_capacity{0}, unit_capacity{0}, stride{0}, cards{0};
    WeatherGlyphs* weather{nullptr};
    PageForecastFrame* frames{nullptr};
    size_t frame_count{0}, number_capacity{48}, numeric_sublabel_capacity{0};
    CleaningGlyphs* cleaning{nullptr};
    SensorGraph* graphs{nullptr};
    size_t graph_count{};
    struct {
      uint32_t last_sample{};
      uint64_t graph_revision{};
      size_t history_cursor{};
      uint32_t history_connection{}, history_poll{}, history_tick{}, history_wait{};
    } sampling{};
    AlarmGlyphs* alarm{nullptr};
  };
  struct LabelLayout {
    const lv_font_t* font{nullptr};
    lv_coord_t x{0}, y{0}, width{0}, height{0}, maximum{0}, line_space{0}, letter_space{0}, scale_x{256},
        scale_y{256};
    lv_coord_t left{0}, top{0}, right{0}, bottom{0}, margin_top{0};
    lv_align_t align{LV_ALIGN_DEFAULT};
    lv_text_align_t text_align{LV_TEXT_ALIGN_AUTO};
    lv_label_long_mode_t mode{LV_LABEL_LONG_WRAP};
  };
  static LabelLayout label_layout(lv_obj_t* label) {
    return {lv_obj_get_style_text_font(label, LV_PART_MAIN),
            lv_obj_get_style_x(label, LV_PART_MAIN),
            lv_obj_get_style_y(label, LV_PART_MAIN),
            lv_obj_get_style_width(label, LV_PART_MAIN),
            lv_obj_get_style_height(label, LV_PART_MAIN),
            lv_obj_get_style_max_height(label, LV_PART_MAIN),
            lv_obj_get_style_text_line_space(label, LV_PART_MAIN),
            lv_obj_get_style_text_letter_space(label, LV_PART_MAIN),
            lv_obj_get_style_transform_scale_x(label, LV_PART_MAIN),
            lv_obj_get_style_transform_scale_y(label, LV_PART_MAIN),
            lv_obj_get_style_pad_left(label, LV_PART_MAIN),
            lv_obj_get_style_pad_top(label, LV_PART_MAIN),
            lv_obj_get_style_pad_right(label, LV_PART_MAIN),
            lv_obj_get_style_pad_bottom(label, LV_PART_MAIN),
            lv_obj_get_style_margin_top(label, LV_PART_MAIN),
            lv_obj_get_style_align(label, LV_PART_MAIN),
            lv_obj_get_style_text_align(label, LV_PART_MAIN),
            lv_label_get_long_mode(label)};
  }
  static void restore_label(lv_obj_t* label, const LabelLayout& layout) {
    lv_obj_set_style_text_font(label, layout.font, LV_PART_MAIN);
    lv_obj_set_align(label, layout.align);
    lv_obj_set_pos(label, layout.x, layout.y);
    lv_obj_set_size(label, layout.width, layout.height);
    lv_obj_set_style_max_height(label, layout.maximum, LV_PART_MAIN);
    lv_obj_set_style_text_line_space(label, layout.line_space, LV_PART_MAIN);
    lv_obj_set_style_text_letter_space(label, layout.letter_space, LV_PART_MAIN);
    lv_obj_set_style_text_align(label, layout.text_align, LV_PART_MAIN);
    lv_obj_set_style_transform_scale_x(label, layout.scale_x, LV_PART_MAIN);
    lv_obj_set_style_transform_scale_y(label, layout.scale_y, LV_PART_MAIN);
    lv_obj_set_style_pad_left(label, layout.left, LV_PART_MAIN);
    lv_obj_set_style_pad_top(label, layout.top, LV_PART_MAIN);
    lv_obj_set_style_pad_right(label, layout.right, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(label, layout.bottom, LV_PART_MAIN);
    if (lv_obj_get_style_margin_top(label, LV_PART_MAIN) != layout.margin_top)
      lv_obj_set_style_margin_top(label, layout.margin_top, LV_PART_MAIN);
    if (lv_label_get_long_mode(label) != layout.mode) lv_label_set_long_mode(label, layout.mode);
  }
  struct Shell {
    PageBasicLvglPort* port{nullptr};
    LabelLayout icon_layout, label_layout;
    lv_align_t sensor_align{LV_ALIGN_DEFAULT};
    lv_coord_t sensor_x{0}, sensor_y{0}, sensor_width{0}, value_width{0};
    lv_coord_t unit_bottom_padding{0}, sensor_column_gap{0};
    lv_coord_t title_max_height{0}, value_max_height{0};
    bool painted{false}, stacked_reading{false}, bound_title{false}, numeric_sublabel{false};
    lv_label_long_mode_t value_mode{LV_LABEL_LONG_WRAP};
    const lv_font_t *value_font{nullptr}, *unit_font{nullptr};
    size_t index{0};
    PageBindingToken token, pressed;
    PageCellLayout cell;
    PageBackStyleView back;
    Prepared* definition{nullptr};
    char *label{nullptr}, *unit{nullptr}, *number{nullptr};
    // One currently active descendant is sufficient to keep the folder lit.
    mutable CardId active_child{NO_CARD};
    uint8_t fill_percent{0}, contrast_callbacks{0};
    bool forecast_callback{false}, slider_callback{false}, slider_guard_callback{false}, dragging{false};
    // A pointer press ends pending feedback before reusing its storage.
    union {
      uint32_t pending_ms{0};
      uint32_t membership_revision;
      struct {
        int16_t pixels;
        uint16_t label_tick;
      } drag;
    };
    uint32_t gesture_connection{0};
    // Timers use their own confirmation revision/gesture epoch. Other card
    // modes keep an immutable button-press epoch separate from slider/preview
    // state, which may legitimately adopt a fresh connection later.
    union {
      uint32_t timer_state_revision{0};
      uint32_t button_press_connection;
    };
    float pending_target{-1};
    lv_indev_t* input{nullptr};
    PageForecastFrame* frame{nullptr};
    PageCoverArtFrame cover;
    // Artwork and inline seek modes never share a shell at the same time.
    union {
      uint64_t cover_asset{0};
      uint32_t seek_revision;
    };
    bool media_placeholder{false};
    bool image_bound{false};
    PageImageTileStatus image_status{PageImageTileStatus::UNAVAILABLE};
    uint32_t image_age_seconds{UINT32_MAX};
    uint32_t background{0}, foreground{0};
    const lv_font_t* painted_font{nullptr};
  };
  bool summary_child_on(const Shell &shell, CardId id) const {
    // Eligibility and inherited entities were resolved during preparation.
    const auto &child = prepared(active_)[id].definition;
    const auto generation = shell.token.configuration;
    if (child.kind == BasicCardKind::LOCAL_RELAY)
      return relay_ && relay_->on(generation, child.entity);
    const auto mode = child.kind == BasicCardKind::TIMER ? BasicFolderMode::TIMER
                    : child.kind == BasicCardKind::CLEANING && child.cleaning.mower ? BasicFolderMode::MOWER
                    : BasicFolderMode::ENTITY;
    const auto entity = basic_card_uses_sensor_state(child.kind) ? child.sensor : child.entity;
    return read_basic_indicator({generation, id}, entity, state_, mode);
  }
  CardId active_summary_child(const Shell &shell, CardId exclude = NO_CARD) const {
    for (size_t i = 0; i < shell.definition->summary_count; ++i) {
      const auto id = shell.definition->summary[i];
      if (id != exclude && summary_child_on(shell, id)) return id;
    }
    return NO_CARD;
  }
  bool summary_changed(const Shell &shell, bool reports, bool relays) const {
    const auto changed = [&](CardId id) {
      return prepared(active_)[id].definition.kind == BasicCardKind::LOCAL_RELAY
          ? relays : reports && state_.changed_since({shell.token.configuration, id}, seen_state_);
    };
    if (shell.active_child != NO_CARD) {
      if (!changed(shell.active_child) || summary_child_on(shell, shell.active_child)) return false;
      // Other children may have turned on while the indicator was lit.
      shell.active_child = active_summary_child(shell, shell.active_child);
      return shell.active_child == NO_CARD;
    }
    for (size_t i = 0; i < shell.definition->summary_count; ++i) {
      const auto id = shell.definition->summary[i];
      if (changed(id) && summary_child_on(shell, id)) return true;
    }
    return false;
  }
  static bool same(PageBindingToken a,PageBindingToken b){return a.binding!=0&&a.configuration==b.configuration&&a.binding==b.binding&&a.page==b.page&&a.card==b.card&&a.shell==b.shell&&a.back==b.back;}
  static Prepared *prepared(const Arena &arena){return static_cast<Prepared *>(arena.arena);}
  void release(Arena &arena){if(arena.arena)allocator_.release(arena.arena,arena.bytes);arena={};}
  void detach_text(){for(const auto &w:widgets_)if(w.button)for(auto *label:{w.icon,w.label,w.value,w.unit})if(label)lv_label_set_text_static(label,"");}
  void write(lv_obj_t* label, char* buffer, size_t capacity, std::string_view text,
             bool city_spaces = false) {
    bool changed = false;
    const auto result = copy_display_text(buffer, capacity, text, SIZE_MAX, &changed, city_spaces);
    memory_.text_truncations += result.truncated;
    memory_.invalid_text += result.invalid;
    if(changed||lv_label_get_text(label)!=buffer)lv_label_set_text_static(label,buffer);
  }
  static bool single_glyph_metrics(const lv_font_t* font, std::string_view text, lv_font_glyph_dsc_t& metrics) {
    uint32_t codepoint = 0;
    size_t length = 0;
    return font && decode_utf8_codepoint(text, 0, codepoint, length) == Utf8DecodeStatus::VALID &&
           length == text.size() && lv_font_get_glyph_dsc(font, &metrics, codepoint, 0) &&
           metrics.box_w > 0;
  }
  static void set_card_icon(lv_obj_t* label, const char* glyph, lv_coord_t base_padding) {
    lv_font_glyph_dsc_t metrics{};
    const auto* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    // Cancel the glyph's left bearing inside the label so width compensation
    // scales the correction and the artwork together.
    auto padding = base_padding;
    if (single_glyph_metrics(font, glyph, metrics))
      padding -= metrics.ofs_x;
    if (lv_obj_get_style_pad_left(label, LV_PART_MAIN) != padding)
      lv_obj_set_style_pad_left(label, padding, LV_PART_MAIN);
    if (std::strcmp(lv_label_get_text(label), glyph) != 0) lv_label_set_text_static(label, glyph);
  }
  static void contrast_event(lv_event_t* event) {
    auto* shell = static_cast<Shell*>(lv_event_get_user_data(event));
    if (!shell || !shell->definition) return;
    const auto kind=shell->definition->definition.kind;
    if (kind != BasicCardKind::COVER && kind != BasicCardKind::PERCENT_SLIDER &&
        kind != BasicCardKind::NUMBER_SLIDER && kind != BasicCardKind::LIGHT_TEMPERATURE)
      return;
    auto* fill = shell->port->widgets_[shell->index].fill;
    if (pointer_preview(*shell)) {
      const auto area = preview_area(*shell);
      slider_text_contrast_event(event, fill, &area);
    } else {
      slider_text_contrast_event(event, fill);
    }
  }
  void cancel_position_gesture(Shell& shell) {
    auto* input = shell.input;
    const bool dragging = shell.dragging;
    if (dragging && number_card(shell) && number_slider_)
      number_slider_->cancel({shell.token.configuration, shell.token.card});
    if (dragging && temperature_card(shell) && temperature_)
      temperature_->cancel({shell.token.configuration, shell.token.card});
    end_dimmer_preview(shell);
    shell.input = nullptr;
    shell.dragging = false;
    shell.pressed = {};
    if (dragging && input) {
      lv_indev_wait_release(input);
      lv_indev_reset(input, widgets_[shell.index].slider);
    }
    if (widgets_[shell.index].slider) lv_obj_clear_state(widgets_[shell.index].slider, LV_STATE_PRESSED);
  }
  static bool seek_card(const Shell& shell) {
    return shell.definition&&(shell.definition->definition.kind==BasicCardKind::MEDIA_POSITION||
      (shell.definition->definition.kind==BasicCardKind::MEDIA_NOW_PLAYING&&shell.definition->definition.media.progress));
  }
  static bool percent_card(const Shell& shell) {
    return shell.definition && shell.definition->definition.kind == BasicCardKind::PERCENT_SLIDER;
  }
  static bool number_card(const Shell& shell) {
    return shell.definition && shell.definition->definition.kind == BasicCardKind::NUMBER_SLIDER;
  }
  static bool timer_card(const Shell& shell) {
    return shell.definition && shell.definition->definition.kind == BasicCardKind::TIMER;
  }
  PageTimerSnapshot timer_snapshot(const Shell& shell) const {
    timer_->loop();
    return read_basic_timer(shell.definition->definition, {shell.token.configuration, shell.token.card},
                            state_, timer_);
  }
  bool timer_confirmation_valid(const Shell& shell, const PageTimerSnapshot& snapshot) const {
    return shell.pending_target >= 0 && snapshot.mode == PageTimerMode::ACTIVE &&
           shell.gesture_connection == timer_->connection_generation() &&
           shell.timer_state_revision == snapshot.confirmation_revision &&
           static_cast<uint32_t>(timer_->now_ms() - shell.pending_ms) <
               static_cast<uint32_t>(snapshot.confirmation_seconds) * 1000;
  }
  void timer_feedback(Shell& shell, BasicCardState& value) {
    if (!timer_confirmation_valid(shell, value.timer)) shell.pending_target = -1;
    if (shell.pending_target >= 0) {
      const auto* confirm = theme_.translate ? theme_.translate("Confirm") : nullptr;
      value.label = confirm ? confirm : "Confirm";
    }
    if (value.timer.mode == PageTimerMode::UNAVAILABLE)
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(widgets_[shell.index].button, false);
    else
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(widgets_[shell.index].button, true);
  }
  void timer_click(Shell& shell, PageBindingToken origin) {
    const auto snapshot = timer_snapshot(shell);
    if (shell.gesture_connection != timer_->connection_generation() ||
        snapshot.mode == PageTimerMode::UNAVAILABLE) {
      shell.pending_target = -1;
      paint(shell.index, shell.token);
      return;
    }
    const auto action =
        snapshot.mode == PageTimerMode::ACTIVE ? PageTimerAction::CANCEL : PageTimerAction::START;
    if (action == PageTimerAction::CANCEL && snapshot.confirmation &&
        !timer_confirmation_valid(shell, snapshot)) {
      shell.pending_target = 0;
      shell.pending_ms = timer_->now_ms();
      shell.timer_state_revision = snapshot.confirmation_revision;
      paint(shell.index, shell.token);
      return;
    }
    const PageTimerCommandProof proof{shell.gesture_connection, snapshot.confirmation_revision,
                                      action == PageTimerAction::CANCEL && snapshot.confirmation &&
                                          timer_confirmation_valid(shell, snapshot)};
    shell.pending_target = -1;
    paint(shell.index, shell.token);
    if (actions_.timer) actions_.timer(actions_.owner, origin, action, proof);
  }
  static bool temperature_card(const Shell& shell) {
    return shell.definition && shell.definition->definition.kind == BasicCardKind::LIGHT_TEMPERATURE;
  }
  PageLightTemperatureSnapshot temperature_snapshot(const Shell& shell) const {
    temperature_->loop();
    return read_basic_light_temperature(shell.definition->definition,
                                        {shell.token.configuration, shell.token.card}, state_, temperature_);
  }
  static bool light_slider_card(const Shell& shell) {
    return temperature_card(shell) ||
           (percent_card(shell) && shell.definition->definition.percent_slider == PagePercentSliderKind::LIGHT);
  }
  bool light_slider_pending(Shell& shell, bool available) {
    if (shell.pending_target < 0) return false;
    if (!available || shell.gesture_connection != state_.connection_generation() ||
        !light_slider_settling(lv_tick_get(), shell.pending_ms)) {
      shell.pending_target = -1;
      return false;
    }
    return true;
  }
  void temperature_feedback(Shell& shell, BasicCardState& value) {
    const auto& w = widgets_[shell.index];
    auto& snapshot = value.light_temperature;
    if (shell.dragging && (!snapshot.gesture || !snapshot.available ||
                           shell.gesture_connection != temperature_->connection_generation()))
      cancel_position_gesture(shell);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.slider, false);
    if (snapshot.available)
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.slider, true);
    else
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.slider, false);
    if (shell.dragging || light_slider_pending(shell, snapshot.available)) {
      const int span = snapshot.maximum - snapshot.minimum;
      const int kelvin = shell.dragging
          ? snapshot.minimum + static_cast<int64_t>(lv_slider_get_value(w.slider)) * span / 100
          : static_cast<int>(shell.pending_target);
      snapshot.fill_kelvin = kelvin;
      snapshot.percent = static_cast<uint8_t>((static_cast<int64_t>(kelvin - snapshot.minimum) * 100 + span / 2) / span);
      value.fill_percent = snapshot.percent;
      const int display = shell.dragging ? std::clamp((kelvin + 25) / 50 * 50, snapshot.minimum, snapshot.maximum) : kelvin;
      std::snprintf(value.number, sizeof(value.number), "%d", display);
      value.unit = "K";
    }
    lv_slider_set_value(w.slider, snapshot.percent, LV_ANIM_OFF);
  }
  void temperature_pointer(Shell& shell) {
    if (!shell.dragging) return;
    const auto snapshot = temperature_snapshot(shell);
    if (!snapshot.gesture || !snapshot.available ||
        shell.gesture_connection != temperature_->connection_generation()) {
      cancel_position_gesture(shell);
      return;
    }
    percent_pointer(shell);
    temperature_->drag({shell.token.configuration, shell.token.card},
                       lv_slider_get_value(widgets_[shell.index].slider));
  }
  static void temperature_slider_guard(lv_event_t* event) {
    auto* shell = static_cast<Shell*>(lv_event_get_user_data(event));
    auto* port = shell->port;
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
      if (!port->temperature_snapshot(*shell).available || !port->actions_.valid ||
          !port->actions_.valid(port->actions_.owner, shell->token) ||
          !port->temperature_->begin({shell->token.configuration, shell->token.card})) {
        lv_event_stop_processing(event);
        return;
      }
      shell->pressed = shell->token;
      shell->dragging = true;
      shell->input = lv_indev_active();
      shell->pending_target = -1;
      shell->gesture_connection = port->temperature_->connection_generation();
    } else if (code == LV_EVENT_PRESS_LOST || code == LV_EVENT_INDEV_RESET) {
      const bool was = shell->dragging;
      port->cancel_position_gesture(*shell);
      if (was) port->paint(shell->index, shell->token);
    }
  }
  static void temperature_slider_event(lv_event_t* event) {
    auto* shell = static_cast<Shell*>(lv_event_get_user_data(event));
    auto* port = shell->port;
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESS_LOST || code == LV_EVENT_INDEV_RESET) {
      temperature_slider_guard(event);
      return;
    }
    if (!shell->dragging) return;
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_VALUE_CHANGED) {
      port->temperature_pointer(*shell);
      port->paint(shell->index, shell->token);
      return;
    }
    if (code != LV_EVENT_RELEASED) return;
    port->temperature_pointer(*shell);
    if (!shell->dragging) {
      port->paint(shell->index, shell->token);
      return;
    }
    const auto origin = shell->pressed;
    int target;
    if (!same(origin, shell->token) || !port->actions_.valid ||
        !port->actions_.valid(port->actions_.owner, origin) ||
        !port->temperature_snapshot(*shell).available ||
        shell->gesture_connection != port->temperature_->connection_generation() ||
        !port->temperature_->finish({origin.configuration, origin.card},
                                    lv_slider_get_value(port->widgets_[shell->index].slider), target)) {
      port->cancel_position_gesture(*shell);
      port->paint(shell->index, shell->token);
      return;
    }
    shell->pressed = {};
    shell->dragging = false;
    shell->input = nullptr;
    port->paint(shell->index, shell->token);
    if (port->actions_.light_temperature)
      port->actions_.light_temperature(port->actions_.owner, origin, target);
  }
  PageNumberSliderSnapshot number_snapshot(const Shell& shell) const {
    number_slider_->loop();
    return read_basic_number_slider(shell.definition->definition,
                                    {shell.token.configuration, shell.token.card}, state_, number_slider_);
  }
  void number_feedback(Shell& shell, BasicCardState& value) {
    const auto& w = widgets_[shell.index];
    const auto& snapshot = value.number_slider;
    if (shell.dragging && (!snapshot.gesture || !snapshot.available || !snapshot.ready ||
                           shell.gesture_connection != number_slider_->connection_generation()))
      cancel_position_gesture(shell);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.slider, false);
    if (snapshot.available && snapshot.ready)
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.slider, true);
    else
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.slider, false);
    lv_slider_set_range(w.slider, 0, snapshot.positions);
    lv_slider_set_value(w.slider, snapshot.position, LV_ANIM_OFF);
  }
  void paint_number_feedback(Shell& shell) {
    paint(shell.index, shell.token);
  }
  void number_pointer(Shell& shell) {
    if (!shell.dragging) return;
    const auto snapshot = number_snapshot(shell);
    if (!snapshot.gesture || !snapshot.ready || !snapshot.available ||
        shell.gesture_connection != number_slider_->connection_generation()) {
      cancel_position_gesture(shell);
      return;
    }
    auto* slider = widgets_[shell.index].slider;
    if (shell.input && lv_indev_get_type(shell.input) == LV_INDEV_TYPE_POINTER) {
      lv_point_t point;
      lv_indev_get_point(shell.input, &point);
      lv_area_t area;
      lv_obj_get_coords(slider, &area);
      int position;
      if (slider_geometry::vertical_pointer_position(point.y, area.y1, area.y2, snapshot.positions, position))
        lv_slider_set_value(slider, position, LV_ANIM_OFF);
    }
    number_slider_->drag({shell.token.configuration, shell.token.card}, lv_slider_get_value(slider));
  }
  static void number_slider_guard(lv_event_t* event) {
    auto* shell = static_cast<Shell*>(lv_event_get_user_data(event));
    auto* port = shell->port;
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
      const auto snapshot = port->number_snapshot(*shell);
      if (!snapshot.available || !snapshot.ready || !port->actions_.valid ||
          !port->actions_.valid(port->actions_.owner, shell->token) ||
          !port->number_slider_->begin({shell->token.configuration, shell->token.card})) {
        lv_event_stop_processing(event);
        return;
      }
      shell->pressed = shell->token;
      shell->dragging = true;
      shell->input = lv_indev_active();
      shell->gesture_connection = port->number_slider_->connection_generation();
    } else if (code == LV_EVENT_PRESS_LOST || code == LV_EVENT_INDEV_RESET) {
      const bool was = shell->dragging;
      port->cancel_position_gesture(*shell);
      if (was) port->paint_number_feedback(*shell);
    }
  }
  static void number_slider_event(lv_event_t* event) {
    auto* shell = static_cast<Shell*>(lv_event_get_user_data(event));
    auto* port = shell->port;
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESS_LOST || code == LV_EVENT_INDEV_RESET) {
      number_slider_guard(event);
      return;
    }
    if (!shell->dragging) return;
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_VALUE_CHANGED) {
      port->number_pointer(*shell);
      port->paint_number_feedback(*shell);
      return;
    }
    if (code != LV_EVENT_RELEASED) return;
    port->number_pointer(*shell);
    if (!shell->dragging) {
      port->paint_number_feedback(*shell);
      return;
    }
    const auto origin = shell->pressed;
    const auto snapshot = port->number_snapshot(*shell);
    double target;
    if (!same(origin, shell->token) || !port->actions_.valid ||
        !port->actions_.valid(port->actions_.owner, origin) || !snapshot.available || !snapshot.ready ||
        shell->gesture_connection != port->number_slider_->connection_generation() ||
        !port->number_slider_->finish({origin.configuration, origin.card},
                                      lv_slider_get_value(port->widgets_[shell->index].slider), target)) {
      port->cancel_position_gesture(*shell);
      port->paint_number_feedback(*shell);
      return;
    }
    shell->pressed = {};
    shell->dragging = false;
    shell->input = nullptr;
    port->paint_number_feedback(*shell);
    if (port->actions_.number_slider)
      port->actions_.number_slider(port->actions_.owner, origin, target, snapshot.metadata);
  }
  PagePercentSliderSnapshot percent_snapshot(const Shell& shell) const {
    return read_basic_percent_slider(shell.definition->definition,
                                     {shell.token.configuration, shell.token.card}, state_, percent_slider_);
  }
  void percent_feedback(Shell& shell, BasicCardState& value) {
    const auto& w = widgets_[shell.index];
    if (shell.dragging && shell.gesture_connection != percent_slider_->connection_generation())
      cancel_position_gesture(shell);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.slider, false);
    if (value.percent_slider.available)
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.slider, true);
    else {
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.slider, false);
      cancel_position_gesture(shell);
    }
    if (light_slider_pending(shell, value.percent_slider.available)) {
      value.percent_slider.percent = static_cast<uint8_t>(shell.pending_target);
      value.percent_slider.fill_known = true;
      value.fill_percent = value.percent_slider.percent;
    }
    if (!shell.dragging) lv_slider_set_value(w.slider, value.percent_slider.percent, LV_ANIM_OFF);
    const bool inverted = inverted_slider(shell);
    if (shell.dragging) {
      const auto percent = lv_slider_get_value(w.slider);
      value.fill_percent = static_cast<uint8_t>(inverted ? 100 - percent : percent);
    }
  }
  void write_percent_sublabel(Shell& shell, const PagePercentSliderSnapshot& snapshot) {
    const auto& widget = widgets_[shell.index];
    char value[64] = "--";
    if (shell.dragging || snapshot.fill_known) {
      const auto percent = static_cast<unsigned>(shell.dragging ? lv_slider_get_value(widget.slider)
                                                                : snapshot.percent);
      const bool tilt = snapshot.kind == PagePercentSliderKind::COVER_TILT;
      if (tilt || snapshot.kind == PagePercentSliderKind::COVER_POSITION)
        format_cover_sublabel(value, sizeof(value), percent, tilt, theme_.translate);
      else
        std::snprintf(value, sizeof(value), "%u%%", percent);
    }
    write(widget.value, shell.number, active_.number_capacity, value);
  }
  void paint_percent_feedback(Shell& shell) {
    if (!percent_card(shell)) return;
    BasicCardState value;
    value.percent_slider = percent_snapshot(shell);
    const bool inverted = inverted_slider(shell);
    value.fill_percent = !value.percent_slider.fill_known ? 0
                         : inverted                       ? 100 - value.percent_slider.percent
                                                          : value.percent_slider.percent;
    percent_feedback(shell, value);
    if (!shell.definition->definition.hide_sublabel &&
        shell.definition->definition.supporting_information != BasicSupportingInformation::HIDE)
      write_percent_sublabel(shell, value.percent_slider);
    shell.fill_percent = value.fill_percent;
    const auto& w = widgets_[shell.index];
    if (espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(w.fill)) lv_obj_invalidate(w.button);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.fill, false);
    update_fill_geometry(shell);
  }

  static bool pointer_preview(const Shell& shell) {
    return shell.dragging && percent_card(shell) && shell.input &&
           lv_indev_get_type(shell.input) == LV_INDEV_TYPE_POINTER;
  }
  static void end_dimmer_preview(Shell& shell) {
    if (pointer_preview(shell) && light_slider_card(shell))
      lv_obj_clear_state(shell.port->widgets_[shell.index].button, LV_STATE_USER_3);
  }
  static bool inverted_slider(const Shell& shell) {
    const auto kind = shell.definition->definition.percent_slider;
    return kind == PagePercentSliderKind::COVER_POSITION || kind == PagePercentSliderKind::COVER_TILT;
  }
  static lv_area_t preview_area(const Shell& shell) {
    lv_area_t area;
    lv_obj_get_coords(shell.port->widgets_[shell.index].button, &area);
    if (inverted_slider(shell)) area.y2 = area.y1 + shell.drag.pixels - 1;
    else area.y1 = area.y2 - shell.drag.pixels + 1;
    return area;
  }
  static void draw_percent_preview(lv_event_t* event, const Shell& shell) {
    if (!shell.drag.pixels) return;
    const auto& w = shell.port->widgets_[shell.index];
    const auto area = preview_area(shell);
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.base.obj = w.slider;
    rect.radius = lv_obj_get_style_radius(w.button, LV_PART_MAIN);
    rect.bg_color = lv_obj_get_style_bg_color(w.fill, LV_PART_MAIN);
    rect.bg_opa = lv_obj_get_style_opa_recursive(w.button, LV_PART_MAIN);
    lv_draw_rect(lv_event_get_layer(event), &rect, &area);
  }
  // The LVGL slider is a transparent input target. During a drag, moving its
  // knob and resizing the fill widget would invalidate the entire card twice.
  // Draw the preview directly and repaint only the moving edge and changed text.
  void move_percent_preview(Shell& shell, bool first) {
    const auto& w = widgets_[shell.index];
    lv_point_t point;
    lv_indev_get_point(shell.input, &point);
    lv_obj_transform_point(w.slider, &point, LV_OBJ_POINT_TRANSFORM_FLAG_INVERSE_RECURSIVE);
    lv_area_t area;
    lv_obj_get_coords(w.button, &area);
    const int height = lv_area_get_height(&area);
    if (height <= 1) return;
    const int distance = std::clamp<int>(area.y2 - point.y, 0, height - 1);
    const int percent = (distance * 100 + (height - 1) / 2) / (height - 1);
    const bool inverted = inverted_slider(shell);
    const int pixels = percent == 100 ? height : percent == 0 ? 0 : distance;
    const int next = inverted ? height - pixels : pixels;
    if (!first && shell.drag.pixels == next) {
      update_drag_label(shell, true);
      return;
    }
    const int previous = shell.drag.pixels;
    shell.drag.pixels = next;
    if (first) {
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.fill, true);
    } else {
      const int radius = lv_obj_get_style_radius(w.button, LV_PART_MAIN);
      // LVGL reduces both corner radii when the fill is shorter than its diameter.
      const int smaller = std::min(previous, next);
      const int start = smaller < 2 * radius ? 0 : smaller - radius;
      const int end = std::max(previous, next);
      if (inverted) {
        area.y2 = area.y1 + end - 1;
        area.y1 += start;
      } else {
        area.y1 = area.y2 - end + 1;
        area.y2 -= start;
      }
    }
    lv_obj_invalidate_area(w.button, &area);
    auto* display = lv_obj_get_display(w.slider);
    // The touch timer runs before display refresh. Show the newest edge in
    // this pass even when the previous frame was less than one period ago.
    if (auto* timer = lv_display_get_refr_timer(display)) lv_timer_ready(timer);
    if (!first && percent == lv_slider_get_value(w.slider)) return;
    lv_display_enable_invalidation(display, false);
    lv_slider_set_value(w.slider, percent, LV_ANIM_OFF);
    lv_display_enable_invalidation(display, true);
    update_drag_label(shell, first);
  }
  void update_drag_label(Shell& shell, bool immediate) {
    const auto& definition = shell.definition->definition;
    if (definition.hide_sublabel || definition.supporting_information == BasicSupportingInformation::HIDE) return;
    // The label is at the opposite end of the card for much of a drag.
    // Updating both regions makes the S3 copy the entire span between them.
    // Catch up on the first stationary sample. Release always paints the final value.
    const auto now = static_cast<uint16_t>(lv_tick_get());
    if (!immediate && definition.percent_slider == PagePercentSliderKind::LIGHT &&
        static_cast<uint16_t>(now - shell.drag.label_tick) < 96) return;
    shell.drag.label_tick = now;
    PagePercentSliderSnapshot preview;
    preview.kind = definition.percent_slider;
    write_percent_sublabel(shell, preview);
  }
  static void percent_pointer(Shell& shell) {
    auto* port = shell.port;
    if (!shell.dragging || !shell.input || lv_indev_get_type(shell.input) != LV_INDEV_TYPE_POINTER) return;
    lv_point_t point;
    lv_indev_get_point(shell.input, &point);
    auto* slider = port->widgets_[shell.index].slider;
    lv_area_t area;
    lv_obj_get_coords(slider, &area);
    int percent;
    if (slider_geometry::vertical_pointer_percent(point.y, area.y1, area.y2, percent))
      lv_slider_set_value(slider, percent, LV_ANIM_OFF);
  }
  static void percent_slider_guard(lv_event_t* event) {
    auto* shell = static_cast<Shell*>(lv_event_get_user_data(event));
    auto* port = shell->port;
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_DRAW_MAIN && pointer_preview(*shell)) {
      // Skip the transparent stock bar and knob underneath the preview.
      lv_event_stop_processing(event);
      draw_percent_preview(event, *shell);
      return;
    }
    if (code == LV_EVENT_PRESSED) {
      const auto snapshot = port->percent_snapshot(*shell);
      if (!snapshot.available || !port->actions_.valid ||
          !port->actions_.valid(port->actions_.owner, shell->token)) {
        lv_event_stop_processing(event);
        return;
      }
      shell->pressed = shell->token;
      shell->dragging = true;
      shell->input = lv_indev_active();
      shell->pending_target = -1;
      shell->gesture_connection = port->percent_slider_->connection_generation();
      shell->drag = {};
      if (pointer_preview(*shell) && light_slider_card(*shell))
        lv_obj_add_state(port->widgets_[shell->index].button, LV_STATE_USER_3);
    }
    if (pointer_preview(*shell) &&
        (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_RELEASED)) {
      lv_event_stop_processing(event);
      port->move_percent_preview(*shell, code == LV_EVENT_PRESSED);
      if (code == LV_EVENT_RELEASED) percent_slider_event(event);
      return;
    }
    if (code == LV_EVENT_PRESS_LOST || code == LV_EVENT_INDEV_RESET) {
      const bool was = shell->dragging;
      end_dimmer_preview(*shell);
      shell->dragging = false;
      shell->pressed = {};
      shell->input = nullptr;
      if (was) port->paint_percent_feedback(*shell);
    }
  }
  static void percent_slider_event(lv_event_t* event) {
    auto* shell = static_cast<Shell*>(lv_event_get_user_data(event));
    auto* port = shell->port;
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_VALUE_CHANGED) {
      if (shell->dragging) port->paint_percent_feedback(*shell);
      return;
    }
    if (code != LV_EVENT_RELEASED || !shell->dragging) return;
    const auto origin = shell->pressed;
    const auto connection = shell->gesture_connection;
    end_dimmer_preview(*shell);
    shell->pressed = {};
    shell->dragging = false;
    shell->input = nullptr;
    if (!same(origin, shell->token) || !port->actions_.valid ||
        !port->actions_.valid(port->actions_.owner, origin) ||
        connection != port->percent_slider_->connection_generation() ||
        !port->percent_snapshot(*shell).available) {
      port->paint_percent_feedback(*shell);
      return;
    }
    const auto& definition = shell->definition->definition;
    const ConfigurationHandle handle{origin.configuration, origin.card};
    int percent = lv_slider_get_value(port->widgets_[shell->index].slider);
    if (definition.percent_slider == PagePercentSliderKind::FAN) {
      const auto step = port->state_.read_attribute(handle, definition.entity, "percentage_step");
      if (step.status == PageEntityStatus::AVAILABLE)
        percent = snap_fan_speed(percent, parse_fan_speed_step(step.value));
    }
    if (percent < 0 || percent > 100 ||
        !port->percent_slider_->preview(handle, static_cast<uint8_t>(percent))) {
      port->paint_percent_feedback(*shell);
      return;
    }
    port->paint_percent_feedback(*shell);
    if (port->actions_.percent_slider) port->actions_.percent_slider(port->actions_.owner, origin, percent);
  }
  bool position_snapshot(Shell& shell, PageMediaPlaybackSnapshot& snapshot) const {
    if (!media_ || !seek_card(shell))
      return false;
    const auto& definition = shell.definition->definition;
    const ConfigurationHandle handle{shell.token.configuration, shell.token.card};
    if (!media_->playback(handle, definition.entity, snapshot)) return false;
    for (const auto* attribute : {"", "media_duration", "media_content_id"})
      if (state_.read_attribute(handle, definition.entity, attribute).status == PageEntityStatus::EXHAUSTED)
        snapshot.available = false;
    return true;
  }
  static bool seek_available(const PageMediaPlaybackSnapshot& snapshot) {
    int seconds;
    return snapshot.available && snapshot.has_duration && snapshot.seek_revision &&
           media::seek_seconds(snapshot.duration, 100, seconds);
  }
  void update_fill_geometry(Shell& shell) {
    const auto& w = widgets_[shell.index];
    if (percent_card(shell) || number_card(shell) || temperature_card(shell)) {
      const auto width = lv_obj_get_width(w.button), height = lv_obj_get_height(w.button);
      if (width <= 0 || height <= 0 || !w.slider || !w.fill) return;
      const auto left = lv_obj_get_style_pad_left(w.button, LV_PART_MAIN);
      const auto right = lv_obj_get_style_pad_right(w.button, LV_PART_MAIN);
      const auto top = lv_obj_get_style_pad_top(w.button, LV_PART_MAIN);
      const auto bottom = lv_obj_get_style_pad_bottom(w.button, LV_PART_MAIN);
      const auto content_width = lv_obj_get_content_width(w.button),
                 content_height = lv_obj_get_content_height(w.button);
      const auto shift_x = (content_width + left + right) / 2 - content_width / 2 - left;
      const auto shift_y = (content_height + top + bottom) / 2 - content_height / 2 - top;
      const auto slider_width = std::max<int32_t>(1, width >= height ? height - 1 : width);
      lv_obj_set_size(w.slider, slider_width, height);
      lv_obj_align(w.slider, LV_ALIGN_CENTER, shift_x, shift_y);
      const auto fill_height = static_cast<int32_t>(height) * shell.fill_percent / 100;
      const bool inverted = percent_card(shell) && inverted_slider(shell);
      lv_obj_set_size(w.fill, width, fill_height);
      lv_obj_align(w.fill, inverted ? LV_ALIGN_TOP_MID : LV_ALIGN_BOTTOM_MID, shift_x,
                   inverted ? -top : bottom);
      lv_obj_set_style_radius(w.fill, lv_obj_get_style_radius(w.button, LV_PART_MAIN), LV_PART_MAIN);
      return;
    }
    const bool horizontal =
        seek_card(shell);
    const auto width = lv_obj_get_width(w.button), height = lv_obj_get_height(w.button);
    const auto x = -lv_obj_get_style_pad_left(w.button, LV_PART_MAIN),
               y = -lv_obj_get_style_pad_top(w.button, LV_PART_MAIN);
    if (horizontal && w.slider) {
      const auto slider_height = std::max<lv_coord_t>(1, height >= width ? width - 1 : height);
      lv_obj_set_size(w.slider, width, slider_height);
      lv_obj_align(w.slider, LV_ALIGN_CENTER, 0, 0);
    }
    if (!w.fill || (!horizontal && !shell.fill_percent)) return;
    const auto radius = lv_obj_get_style_radius(w.button, LV_PART_MAIN);
    const auto horizontal_width =
        std::max<lv_coord_t>(std::min<lv_coord_t>(width, std::max<lv_coord_t>(0, radius * 2)),
                             static_cast<lv_coord_t>(static_cast<int32_t>(width) * shell.fill_percent / 100));
    lv_obj_set_size(w.fill, horizontal ? horizontal_width : width,
                    horizontal
                        ? height
                        : static_cast<lv_coord_t>(static_cast<int32_t>(height) * shell.fill_percent / 100));
    if (horizontal)
      lv_obj_align(w.fill, LV_ALIGN_LEFT_MID, x, 0);
    else
      lv_obj_set_pos(w.fill, x, y);
    lv_obj_set_style_radius(w.fill, lv_obj_get_style_radius(w.button, LV_PART_MAIN), LV_PART_MAIN);
  }
  static uint32_t pending_timeout(const Shell& shell) {
    return shell.definition && shell.definition->definition.kind == BasicCardKind::MEDIA_CONTROL ? 1500
                                                                                                 : 3000;
  }
  static bool group_card(const Shell& shell) {
    return shell.definition && shell.definition->definition.kind == BasicCardKind::MEDIA_CONTROL &&
           shell.definition->definition.media.kind == MediaActionKind::SPEAKER_GROUP;
  }
  void group_feedback(Shell& shell, BasicCardState& value) {
    if (shell.pending_target < 0) return;
    const auto& definition = shell.definition->definition;
    const ConfigurationHandle card{shell.token.configuration, shell.token.card};
    const auto primary = state_.read_attribute(card, definition.entity, "");
    const auto members = state_.read_attribute(card, definition.entity, "group_members");
    PageMediaSourceSnapshot source;
    if (!media_->source_snapshot(card, definition.entity, source) || !source.available ||
        primary.status != PageEntityStatus::AVAILABLE ||
        !media_group_source_available(primary.value.substr(0, HA_SHORT_STATE_MAX_LEN)) ||
        members.status == PageEntityStatus::EXHAUSTED ||
        media_->group_revision(card, definition.entity) != shell.membership_revision ||
        shell.gesture_connection != media_->connection_generation()) {
      shell.pending_target = -1;
      return;
    }
    value.on = shell.pending_target > 0;
  }
  void volume_feedback(Shell& shell, BasicCardState& value) {
    if (shell.pending_target < 0) return;
    PageMediaSourceSnapshot source;
    const auto& definition = shell.definition->definition;
    const bool current =
        media_->source_snapshot({shell.token.configuration, shell.token.card}, definition.entity, source);
    if (!current || !source.available || shell.gesture_connection != media_->connection_generation() ||
        value.media_volume.mode != media::VolumeControlMode::ABSOLUTE ||
        static_cast<uint32_t>(media_->now_ms() - shell.pending_ms) >= 1500 ||
        (value.media_volume.known && value.media_volume.display == shell.pending_target)) {
      shell.pending_target = -1;
      return;
    }
    std::snprintf(value.number, sizeof(value.number), "%d", static_cast<int>(shell.pending_target));
    value.numeric = true;
  }
  void position_feedback(Shell& shell, BasicCardState& value, bool progress_only = false) {
    const auto& w = widgets_[shell.index];
    PageMediaPlaybackSnapshot snapshot;
    const bool current = position_snapshot(shell, snapshot);
    if ((shell.dragging || shell.pending_target >= 0) &&
        (shell.gesture_connection != media_->connection_generation() || !current ||
         shell.seek_revision != snapshot.seek_revision)) {
      cancel_position_gesture(shell);
      shell.pending_target = -1;
    }
    const bool interactive = current && seek_available(snapshot);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.slider, false);
    if (interactive)
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.slider, true);
    else {
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.slider, false);
      cancel_position_gesture(shell);
      shell.pending_target = -1;
    }
    const auto now = media_->now_ms();
    if (shell.pending_target >= 0 &&
        (static_cast<uint32_t>(now - shell.pending_ms) >= 3000 ||
         (snapshot.has_position && std::fabs(snapshot.seconds - shell.pending_target) <= 2.0f)))
      shell.pending_target = -1;
    if (shell.dragging) {
      value.fill_percent = static_cast<uint8_t>(lv_slider_get_value(w.slider));
      media::format_playback_time(
          static_cast<float>(static_cast<double>(snapshot.duration) * value.fill_percent / 100), value.number,
          sizeof(value.number));
    } else if (shell.pending_target >= 0) {
      media::PlaybackClock pending;
      pending.duration = snapshot.duration;
      pending.has_duration = snapshot.has_duration;
      pending.position = shell.pending_target;
      pending.has_position = true;
      pending.updated_ms = shell.pending_ms;
      pending.anchored = true;
      pending.playing = snapshot.playing;
      value.fill_percent = pending.percent(now);
      media::format_playback_time(pending.seconds(now), value.number, sizeof(value.number));
    } else if (progress_only) {
      value.fill_percent = snapshot.percent;
      if (shell.definition->definition.kind == BasicCardKind::MEDIA_POSITION)
        media::format_playback_time(snapshot.seconds, value.number, sizeof(value.number));
    }
    if (!shell.dragging) lv_slider_set_value(w.slider, value.fill_percent, LV_ANIM_OFF);
  }
  void paint_position_feedback(Shell& shell) {
    if (!seek_card(shell)) return;
    BasicCardState value;
    position_feedback(shell, value, true);
    const auto& w = widgets_[shell.index];
    if (shell.definition->definition.kind == BasicCardKind::MEDIA_POSITION)
      write(w.value, shell.number, active_.number_capacity, value.number);
    shell.fill_percent = value.fill_percent;
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.fill, false);
    update_fill_geometry(shell);
  }
  // Capture/cancel the binding before LVGL can update the slider. Commands read
  // the final value in the ordinary callback, after the class has handled release.
  static void slider_guard(lv_event_t* event) {
    auto* shell = static_cast<Shell*>(lv_event_get_user_data(event));
    auto* port = shell->port;
    if (port->stop_covered_input(event)) return;
    if (temperature_card(*shell)) {
      temperature_slider_guard(event);
      return;
    }
    if (number_card(*shell)) {
      number_slider_guard(event);
      return;
    }
    if (percent_card(*shell)) {
      percent_slider_guard(event);
      return;
    }
    if (!seek_card(*shell)) return;
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
      PageMediaPlaybackSnapshot snapshot;
      if (port->position_snapshot(*shell, snapshot) && seek_available(snapshot) && port->actions_.valid &&
          port->actions_.valid(port->actions_.owner, shell->token)) {
        shell->pressed = shell->token;
        shell->dragging = true;
        shell->input = lv_indev_active();
        shell->gesture_connection = port->media_->connection_generation();
        shell->seek_revision = snapshot.seek_revision;
        shell->pending_target = -1;
      } else
        lv_event_stop_processing(event);
      return;
    }
    if (code == LV_EVENT_PRESS_LOST || code == LV_EVENT_INDEV_RESET) {
      const bool was_dragging = shell->dragging;
      shell->pressed = {};
      shell->dragging = false;
      shell->input = nullptr;
      if (was_dragging) port->paint_position_feedback(*shell);
      return;
    }
  }
  static void slider_event(lv_event_t* event) {
    auto* shell = static_cast<Shell*>(lv_event_get_user_data(event));
    auto* port = shell->port;
    if (port->stop_covered_input(event)) return;
    if (temperature_card(*shell)) {
      temperature_slider_event(event);
      return;
    }
    if (number_card(*shell)) {
      number_slider_event(event);
      return;
    }
    if (percent_card(*shell)) {
      percent_slider_event(event);
      return;
    }
    if (!seek_card(*shell)) return;
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_VALUE_CHANGED) {
      if (shell->dragging && same(shell->pressed, shell->token)) port->paint_position_feedback(*shell);
      return;
    }
    if (code != LV_EVENT_RELEASED) return;
    const auto origin = shell->pressed;
    shell->pressed = {};
    const bool dragging = shell->dragging;
    shell->dragging = false;
    shell->input = nullptr;
    if (!dragging || shell->gesture_connection != port->media_->connection_generation() ||
        !same(origin, shell->token) || !port->actions_.valid ||
        !port->actions_.valid(port->actions_.owner, origin))
      return;
    PageMediaPlaybackSnapshot snapshot;
    if (!port->position_snapshot(*shell, snapshot) || !seek_available(snapshot) ||
        snapshot.seek_revision != shell->seek_revision) {
      port->paint_position_feedback(*shell);
      return;
    }
    const auto percent = static_cast<uint8_t>(lv_slider_get_value(port->widgets_[shell->index].slider));
    const PageMediaSeekProof proof{shell->gesture_connection, shell->seek_revision};
    port->paint_position_feedback(*shell);
    if (port->actions_.seek)
      port->actions_.seek(port->actions_.owner, origin, proof, percent, snapshot.duration);
  }
  static bool media_text(BasicCardKind kind) {
    return kind == BasicCardKind::MEDIA_NOW_PLAYING || kind == BasicCardKind::MEDIA_COVER_ART;
  }
  static uint8_t media_title_lines(const Shell& shell) {
    if (shell.definition->definition.kind == BasicCardKind::MEDIA_COVER_ART) {
      if (shell.cell.row_span == 3 && shell.cell.column_span == 3) return 5;
      if (shell.cell.row_span == 1 || (shell.cell.row_span == 2 && shell.cell.column_span == 2)) return 2;
      return 0;
    }
    return shell.cell.row_span == 1 ? 2 : 0;
  }
  void clear_cover(Shell& shell) {
    const auto token = shell.token;
    const bool owned =
        shell.definition && shell.definition->definition.kind == BasicCardKind::MEDIA_COVER_ART;
    shell.cover = {};
    shell.cover_asset = 0;
    shell.media_placeholder = false;
    if (owned && artwork_) artwork_->unbind(token);
    if (shell.definition && shell.definition->definition.kind == BasicCardKind::IMAGE && image_tiles_)
      image_tiles_->unbind(token);
    if (shell.definition && shell.definition->definition.kind == BasicCardKind::WIFI_QR &&
        shell.definition->definition.qr_tile && qr_tiles_)
      qr_tiles_->unbind(token);
  }
  void update_qr(Shell& shell) {
    if (!shell.definition || shell.definition->definition.kind != BasicCardKind::WIFI_QR ||
        !shell.definition->definition.qr_tile || !qr_tiles_)
      return;
    const auto& w = widgets_[shell.index];
    if (!w.forecast) return;
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, true);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.label, true);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.sensor_container, true);
    const auto width = lv_obj_get_width(w.button), height = lv_obj_get_height(w.button);
    if (width <= 0 || height <= 0 || width > UINT16_MAX || height > UINT16_MAX) return;
    qr_tiles_->size(shell.token, width, height, shell.cell.row_span, shell.cell.column_span);
    const auto state = qr_tiles_->snapshot(shell.token);
    const auto asset = state.ready ? state.asset : 0;
    const bool changed = asset != shell.cover_asset || lv_obj_get_width(w.forecast) != width ||
                         lv_obj_get_height(w.forecast) != height;
    shell.cover_asset = asset;
    const auto border = lv_obj_get_style_border_width(w.button, LV_PART_MAIN);
    lv_obj_set_pos(w.forecast, -lv_obj_get_style_pad_left(w.button, LV_PART_MAIN) - border,
                   -lv_obj_get_style_pad_top(w.button, LV_PART_MAIN) - border);
    lv_obj_set_size(w.forecast, width, height);
    lv_obj_set_style_bg_color(w.forecast, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(w.forecast, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(w.forecast, 0, LV_PART_MAIN);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.forecast, false);
    if (changed) lv_obj_invalidate(w.forecast);
  }
  void qr_event(Shell& shell, lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_DRAW_MAIN) return;
    const auto token = shell.token;
    const auto asset = shell.cover_asset;
    if (!asset || !qr_tiles_ || !actions_.bound || !same(token, shell.token) ||
        !actions_.bound(actions_.owner, token))
      return;
    qr_tiles_->draw(token, asset, widgets_[shell.index].forecast, lv_event_get_layer(event));
  }
  void update_cover(Shell& shell) {
    const auto& w = widgets_[shell.index];
    const auto width = lv_obj_get_width(w.button), height = lv_obj_get_height(w.button);
    if (width <= 0 || height <= 0 || width > UINT16_MAX || height > UINT16_MAX) return;
    int percent = theme_.media_artwork_width_percent;
    percent = percent <= 0 ? 100 : std::clamp(percent, 50, 150);
    const auto decode_width = std::max<int32_t>(1, (static_cast<int64_t>(width) * percent + 50) / 100);
    if (decode_width > UINT16_MAX) return;
    artwork_->size(shell.token, decode_width, height);
    const auto surface = artwork_->surface(shell.token);
    shell.cover = {};
    shell.cover_asset = 0;
    if (!surface.source || !surface.asset) {
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.forecast, true);
      return;
    }
    const auto overscan = esphome::artwork_image::cover_alignment_edge_overscan(decode_width, height, width,
                                                                                height, LV_SCALE_NONE);
    lv_obj_set_pos(w.forecast, -lv_obj_get_style_pad_left(w.button, LV_PART_MAIN),
                   -lv_obj_get_style_pad_top(w.button, LV_PART_MAIN));
    lv_obj_set_size(w.forecast, width + overscan, height);
    lv_obj_set_style_radius(w.forecast, lv_obj_get_style_radius(w.button, LV_PART_MAIN), LV_PART_MAIN);
    lv_obj_set_style_clip_corner(w.forecast, lv_obj_get_style_clip_corner(w.button, LV_PART_MAIN),
                                 LV_PART_MAIN);
    shell.cover = {surface.source, surface.tint, width, height,
                   shell.definition->definition.media.track_details};
    shell.cover_asset = surface.asset;
    lv_obj_move_background(w.forecast);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.forecast, false);
    lv_obj_refresh_ext_draw_size(w.forecast);
    lv_obj_invalidate(w.forecast);
    for (auto* label : {w.icon, w.label, w.value, w.unit})
      lv_obj_set_style_text_color(label, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_text_color(w.button, lv_color_white(), LV_PART_MAIN);
    shell.foreground = 0xFFFFFF;
  }
  void cover_event(Shell& shell, lv_event_t* event) {
    const auto code = lv_event_get_code(event);
    if (code != LV_EVENT_DRAW_MAIN && code != LV_EVENT_REFR_EXT_DRAW_SIZE) return;
    const auto token = shell.token;
    const auto asset = shell.cover_asset;
    const auto valid = [&]() {
      return same(token, shell.token) && asset && artwork_ && actions_.bound &&
             actions_.bound(actions_.owner, token) && artwork_->surface(token).asset == asset;
    };
    if (!valid()) return;
    auto frame = shell.cover;
    frame.source = artwork_->surface(token).source;
    auto* surface = widgets_[shell.index].forecast;
    if (code == LV_EVENT_REFR_EXT_DRAW_SIZE) {
      auto* size = static_cast<int32_t*>(lv_event_get_param(event));
      if (size) frame.extend_draw_size(surface, *size);
      return;
    }
    if (frame.draw_image(surface, lv_event_get_layer(event)) && valid())
      frame.draw_tint(surface, lv_event_get_layer(event));
  }
  bool image_changed(const Shell& shell) const {
    const auto kind = shell.definition->definition.kind;
    if (kind == BasicCardKind::IMAGE && image_tiles_) {
      const auto frame = image_tiles_->surface(shell.token);
      return frame.policy.bound != shell.image_bound || frame.policy.status != shell.image_status ||
             frame.policy.age_seconds != shell.image_age_seconds ||
             (frame.source ? frame.policy.asset : 0) != shell.cover_asset;
    }
    return kind == BasicCardKind::MEDIA_COVER_ART && artwork_ &&
           artwork_->surface(shell.token).asset != shell.cover_asset;
  }
  void update_image(Shell& shell, const BasicCardState& value) {
    const auto& w = widgets_[shell.index];
    const auto& d = shell.definition->definition;
    const auto width = lv_obj_get_width(w.button), height = lv_obj_get_height(w.button);
    shell.cover = {};
    shell.cover_asset = 0;
    if (width <= 0 || height <= 0 || width > UINT16_MAX || height > UINT16_MAX) return;
    image_tiles_->size(shell.token, width, height, shell.background);
    const auto surface = image_tiles_->surface(shell.token);
    shell.image_bound = surface.policy.bound;
    shell.image_status = surface.policy.status;
    shell.image_age_seconds = surface.policy.age_seconds;
    const bool ready =
        surface.source && surface.policy.asset && surface.policy.status == PageImageTileStatus::READY;
    // Reuse the image draw surface for the full loading background below the
    // labels. It holds no image descriptor until policy readiness is current.
    lv_obj_set_pos(w.forecast, -lv_obj_get_style_pad_left(w.button, LV_PART_MAIN),
                   -lv_obj_get_style_pad_top(w.button, LV_PART_MAIN));
    lv_obj_set_size(w.forecast, width, height);
    lv_obj_set_style_radius(w.forecast, lv_obj_get_style_radius(w.button, LV_PART_MAIN), LV_PART_MAIN);
    lv_obj_set_style_clip_corner(w.forecast, true, LV_PART_MAIN);
    lv_obj_move_background(w.forecast);
    shell.stacked_reading = ready && (surface.policy.age_seconds != UINT32_MAX ||
                                     d.supporting_information == BasicSupportingInformation::IMAGE_AGE);
    shell.bound_title = shell.stacked_reading;
    if (!shell.stacked_reading) {
      lv_obj_align(w.label, LV_ALIGN_BOTTOM_LEFT, 0, 0);
      lv_obj_set_style_max_height(w.label, shell.title_max_height, LV_PART_MAIN);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.sensor_container, true);
    }
    if (ready) {
      lv_obj_set_style_bg_opa(w.forecast, LV_OPA_TRANSP, LV_PART_MAIN);
      shell.cover.source = surface.source;
      shell.cover.fit = d.image.fit;
      shell.cover_asset = surface.policy.asset;
      lv_obj_move_background(w.forecast);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.forecast, false);
      lv_obj_refresh_ext_draw_size(w.forecast);
      lv_obj_invalidate(w.forecast);
      write(w.label, shell.label, active_.label_capacity, value.label);
      if (d.image.label)
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.label, false);
      else
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.label, true);
      if (d.image.icon)
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, false);
      else
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, true);
      for (auto* label : {w.icon, w.label})
        lv_obj_set_style_text_color(label, lv_color_white(), LV_PART_MAIN);
      if (shell.stacked_reading) {
        char age[32];
        const auto seconds = surface.policy.age_seconds;
        if (seconds == UINT32_MAX)
          std::snprintf(age, sizeof(age), "--");
        else if (seconds < 60)
          std::snprintf(age, sizeof(age), "%lu s", static_cast<unsigned long>(seconds));
        else
          std::snprintf(age, sizeof(age), "%lu min", static_cast<unsigned long>(seconds / 60));
        const auto* font = theme_.forecast_small_font ? theme_.forecast_small_font : shell.unit_font;
        lv_obj_set_style_text_font(w.value, font, LV_PART_MAIN);
        lv_obj_set_style_text_opa(w.value, LV_OPA_70, LV_PART_MAIN);
        lv_obj_set_style_text_color(w.value, lv_color_white(), LV_PART_MAIN);
        lv_obj_set_width(w.sensor_container, lv_pct(100));
        lv_obj_set_width(w.value, lv_pct(100));
        lv_obj_set_style_max_height(w.value, font->line_height, LV_PART_MAIN);
        ellipsize(w.value);
        ellipsize(w.label);
        write(w.unit, shell.unit, active_.unit_capacity, {});
        write(w.value, shell.number, active_.number_capacity, age);
        lv_obj_align(w.sensor_container, LV_ALIGN_BOTTOM_LEFT, 0, 0);
        espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.sensor_container, false);
        position_reading_title(shell);
      }
    } else {
      lv_obj_set_style_bg_color(w.forecast,
                                lv_color_hex(d.custom_off ? shell.background : theme_.image_loading_surface),
                                LV_PART_MAIN);
      lv_obj_set_style_bg_opa(w.forecast, LV_OPA_COVER, LV_PART_MAIN);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.forecast, false);
      lv_obj_refresh_ext_draw_size(w.forecast);
      const auto* key = d.entity.empty()                                                       ? "Configure"
                        : page_image_entity_kind(d.entity) == PageImageEntityKind::UNSUPPORTED ? "Unavailable"
                        : !surface.policy.bound                                                ? "Too many"
                        : surface.policy.status == PageImageTileStatus::LOADING ? "Loading"
                                                                                : "Unavailable";
      const auto* caption = theme_.translate ? theme_.translate(key) : nullptr;
      write(w.label, shell.label, active_.label_capacity, caption ? caption : key);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.label, false);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, false);
      set_card_icon(w.icon, shell.definition->on, shell.icon_layout.left);
      const auto color = d.custom_off ? display_text_color_for_bg(shell.background) : theme_.text;
      for (auto* label : {w.icon, w.label})
        lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
    }
  }
  void image_event(Shell& shell, lv_event_t* event) {
    const auto code = lv_event_get_code(event);
    if (code != LV_EVENT_DRAW_MAIN && code != LV_EVENT_REFR_EXT_DRAW_SIZE) return;
    const auto token = shell.token;
    const auto asset = shell.cover_asset;
    const auto valid = [&] {
      if (!same(token, shell.token) || !asset || !image_tiles_ || !actions_.bound ||
          !actions_.bound(actions_.owner, token))
        return false;
      const auto current = image_tiles_->surface(token);
      return current.policy.status == PageImageTileStatus::READY && current.policy.asset == asset &&
             current.source;
    };
    if (!valid()) return;
    auto frame = shell.cover;
    frame.source = image_tiles_->surface(token).source;
    auto* canvas = widgets_[shell.index].forecast;
    if (code == LV_EVENT_REFR_EXT_DRAW_SIZE) {
      auto* size = static_cast<int32_t*>(lv_event_get_param(event));
      if (size) frame.extend_draw_size(canvas, *size);
      return;
    }
    if (!frame.draw_image(canvas, lv_event_get_layer(event)) || !valid()) return;
    if (!shell.definition->definition.image.label) return;
    auto* label = widgets_[shell.index].label;
    lv_area_t area;
    lv_obj_get_coords(label, &area);
    ++area.x1;
    ++area.x2;
    ++area.y1;
    ++area.y2;
    lv_draw_label_dsc_t shadow;
    lv_draw_label_dsc_init(&shadow);
    shadow.base.layer = lv_event_get_layer(event);
    shadow.base.obj = canvas;
    shadow.text = lv_label_get_text(label);
    shadow.font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    shadow.color = lv_color_black();
    shadow.opa = LV_OPA_MIX2(LV_OPA_50, lv_obj_get_style_opa_recursive(label, LV_PART_MAIN));
    shadow.align = LV_TEXT_ALIGN_LEFT;
    shadow.letter_space = lv_obj_get_style_text_letter_space(label, LV_PART_MAIN);
    shadow.line_space = lv_obj_get_style_text_line_space(label, LV_PART_MAIN);
    lv_draw_label(lv_event_get_layer(event), &shadow, &area);
  }
  void prepare_now_playing_text(Shell& shell, const BasicCardState& value) {
    if (!shell.definition || !media_text(shell.definition->definition.kind)) return;
    const auto& w = widgets_[shell.index];
    const auto& definition = shell.definition->definition;
    const bool cover = definition.kind == BasicCardKind::MEDIA_COVER_ART;
    char decoded_title[HA_STATE_TEXT_MAX_LEN + 1];
    char decoded_artist[HA_STATE_TEXT_MAX_LEN + 1];
    auto title = value.media_source_title
                     ? std::string_view(value.text)
                     : decode_html_entities_bounded(decoded_title, sizeof(decoded_title), value.media_title);
    if (title == "unknown" || title == "unavailable") title = {};
    title = media::normalize_media_display_text_bounded(decoded_title, sizeof(decoded_title), title);
    auto artist = decode_html_entities_bounded(decoded_artist, sizeof(decoded_artist), value.media_artist);
    if (artist == "unknown" || artist == "unavailable") artist = {};
    artist = media::normalize_media_display_text_bounded(decoded_artist, sizeof(decoded_artist), artist);
    if (!cover) {
      if (media::missing_now_playing_text(title)) title = {};
      if (media::missing_now_playing_text(artist)) artist = {};
    }
    shell.media_placeholder = cover ? value.media_idle
                                    : title.empty() && (artist.empty() || value.media_external_input);
    if (cover) update_cover(shell);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.sensor_container, true);
    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.button, cover || definition.media.play_pause_background);
    if (shell.media_placeholder) {
      restore_label(w.icon, shell.icon_layout);
      restore_label(w.label, shell.label_layout);
      if (theme_.icon_font) lv_obj_set_style_text_font(w.icon, theme_.icon_font, LV_PART_MAIN);
      const auto *label_font = shell.token.page != 0 && theme_.child_label_font
                                   ? theme_.child_label_font
                                   : theme_.label_font;
      if (label_font)
        lv_obj_set_style_text_font(w.label, label_font, LV_PART_MAIN);
      set_card_icon(w.icon, shell.definition->off, shell.icon_layout.left);
      if (cover) {
        const auto* idle = theme_.translate ? theme_.translate("Idle") : nullptr;
        write(w.label, shell.label, active_.label_capacity, idle ? idle : "Idle");
      } else {
        const auto name = decode_html_entities_bounded(decoded_title, sizeof(decoded_title), value.label);
        write(w.label, shell.label, active_.label_capacity,
              media::missing_now_playing_text(name) ? definition.entity : name);
      }
      lv_obj_align(w.icon, LV_ALIGN_TOP_LEFT, 0, 0);
      lv_obj_align(w.label, LV_ALIGN_BOTTOM_LEFT, 0, 0);
      lv_obj_set_width(w.label, lv_pct(100));
      lv_label_set_long_mode(w.label, LV_LABEL_LONG_WRAP);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, false);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.label, false);
      return;
    }
    const bool large = cover && shell.cell.row_span >= 2 && shell.cell.column_span >= 2;
    const bool compact = large && shell.cell.row_span == 2 && shell.cell.column_span == 2;
    const auto* title_font = compact && theme_.compact_portrait && theme_.media_control_title_font
                                 ? theme_.media_control_title_font
                             : compact && theme_.cover_artist_font          ? theme_.cover_artist_font
                             : large && !compact && theme_.cover_title_font ? theme_.cover_title_font
                                                                            : theme_.media_title_font;
    const auto *baseline_artist =
        shell.token.page != 0 && theme_.child_label_font
            ? theme_.child_label_font
        : theme_.label_font ? theme_.label_font
                            : shell.label_layout.font;
    const auto* artist_font = compact && theme_.compact_portrait && theme_.media_control_artist_font
                                  ? theme_.media_control_artist_font
                              : large && !compact && theme_.cover_artist_font ? theme_.cover_artist_font
                                                                              : baseline_artist;
    lv_obj_set_style_text_font(w.icon, title_font, LV_PART_MAIN);
    lv_obj_set_style_text_font(w.label, artist_font, LV_PART_MAIN);
    lv_obj_set_style_pad_all(w.icon, 0, LV_PART_MAIN);
    lv_obj_set_style_text_line_space(w.icon, -1, LV_PART_MAIN);
    lv_obj_set_style_text_letter_space(w.icon, lv_obj_get_style_text_letter_space(w.button, LV_PART_MAIN),
                                       LV_PART_MAIN);
    lv_obj_set_style_text_align(w.icon, lv_obj_get_style_text_align(w.button, LV_PART_MAIN), LV_PART_MAIN);
    for (auto* label : {w.icon, w.label}) {
      lv_obj_set_style_transform_scale_x(label, theme_.media_text_scale_x, LV_PART_MAIN);
      lv_obj_set_style_transform_scale_y(label, theme_.media_text_scale_y, LV_PART_MAIN);
    }
    const uint8_t lines = media_title_lines(shell);
    lv_obj_set_style_max_height(w.icon, lines ? title_font->line_height * lines - (lines - 1) : LV_COORD_MAX,
                                LV_PART_MAIN);
    lv_obj_set_style_max_height(w.label, shell.label_layout.maximum, LV_PART_MAIN);
    lv_obj_set_height(w.label, artist_font->line_height);
    lv_obj_align(w.icon, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_align(w.label, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_set_height(w.icon, LV_SIZE_CONTENT);
    lv_coord_t width = lv_pct(100);
    if (definition.media.progress) {
      const auto left = lv_obj_get_style_pad_left(w.button, LV_PART_MAIN),
                 right = lv_obj_get_style_pad_right(w.button, LV_PART_MAIN);
      const auto available = lv_obj_get_width(w.button) - left - right;
      width = left > 0 && available > 1 ? available : lv_obj_get_content_width(w.button) + left + right;
    }
    lv_obj_set_width(w.icon, width);
    lv_obj_set_width(w.label, width);
    write(w.icon, shell.number, active_.number_capacity, title.empty() ? std::string_view("--") : title);
    if (lv_label_get_long_mode(w.icon) != LV_LABEL_LONG_WRAP)
      lv_label_set_long_mode(w.icon, LV_LABEL_LONG_WRAP);
    if (value.media_external_input) {
      const auto* translated = theme_.translate ? theme_.translate("Source") : nullptr;
      artist = translated ? translated : "Source";
    }
    write(w.label, shell.label, active_.label_capacity, artist);
    if (lv_label_get_long_mode(w.label) != LV_LABEL_LONG_WRAP)
      lv_label_set_long_mode(w.label, LV_LABEL_LONG_WRAP);
    if (cover && !definition.media.track_details && !value.media_source_title)
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, true);
    else
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, false);
    if (artist.empty() || (cover && !definition.media.track_details && !value.media_source_title))
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.label, true);
    else
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.label, false);
  }
  void update_forecast(Shell& shell) {
    if (!shell.frame || !shell.definition || shell.definition->definition.kind != BasicCardKind::FORECAST ||
        !forecasts_)
      return;
    const auto& w = widgets_[shell.index];
    const auto& definition = shell.definition->definition;
    PageForecastSnapshot snapshot;
    snapshot.loading = false;
    const bool mapped =
        forecasts_->snapshot({shell.token.configuration, shell.token.card}, definition.entity, snapshot);
    if (mapped)
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.button, true);
    else
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(w.button, false);
    PageForecastTextStyle style;
    style.font = lv_obj_get_style_text_font(w.label, LV_PART_MAIN);
    style.temperature_font = theme_.forecast_small_font ? theme_.forecast_small_font : style.font;
    style.icon_font = theme_.forecast_icon_font ? theme_.forecast_icon_font
                                                : lv_obj_get_style_text_font(w.icon, LV_PART_MAIN);
    style.translate = theme_.translate;
    style.temperature = theme_.forecast_temperature;
    style.low_first = theme_.forecast_low_first && theme_.forecast_low_first();
    style.scale_x = theme_.forecast_scale_x;
    style.scale_y = theme_.forecast_scale_y;
    style.letter_space = lv_obj_get_style_text_letter_space(w.label, LV_PART_MAIN);
    style.line_space = lv_obj_get_style_text_line_space(w.label, LV_PART_MAIN);
    style.direction = lv_obj_get_style_base_dir(w.label, LV_PART_MAIN);
    shell.frame->build(snapshot, definition.forecast_view, lv_obj_get_content_width(w.button),
                       lv_obj_get_content_height(w.button), style, active_.weather->glyphs.data(),
                       active_.weather->loading);
    write(w.label, shell.label, active_.label_capacity, shell.frame->caption);
    if (shell.frame->placeholder) {
      set_card_icon(w.icon, shell.frame->placeholder, shell.icon_layout.left);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, false);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.forecast, true);
    } else {
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.icon, true);
      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(w.forecast, false);
      lv_obj_invalidate(w.forecast);
    }
  }
  static void forecast_event(lv_event_t* event) {
    auto* shell = static_cast<Shell*>(lv_event_get_user_data(event));
    auto* port = shell->port;
    if (!port->active_.arena || !shell->token.binding) return;
    if (shell->definition && shell->definition->definition.kind == BasicCardKind::WIFI_QR &&
        shell->definition->definition.qr_tile) {
      port->qr_event(*shell, event);
      return;
    }
    if (shell->definition && shell->definition->definition.kind == BasicCardKind::IMAGE) {
      port->image_event(*shell, event);
      return;
    }
    if (shell->definition && shell->definition->definition.kind == BasicCardKind::MEDIA_COVER_ART) {
      port->cover_event(*shell, event);
      return;
    }
    if (lv_event_get_code(event) != LV_EVENT_DRAW_MAIN || !shell->frame) return;
    const auto token = shell->token;
    const auto count = shell->frame->count;
    const auto style = shell->frame->style;
    auto* canvas = port->widgets_[shell->index].forecast;
    lv_area_t area;
    lv_obj_get_coords(canvas, &area);
    const auto color = lv_obj_get_style_text_color(port->widgets_[shell->index].button, LV_PART_MAIN);
    const auto opacity = lv_obj_get_style_text_opa(port->widgets_[shell->index].button, LV_PART_MAIN);
    const bool antialias = lv_display_get_antialiasing(lv_obj_get_display(canvas));
    for (size_t i = 0; i < count; ++i) {
      if (!same(token, shell->token) || !shell->frame) break;
      draw_forecast_text(lv_event_get_layer(event), shell->frame->texts[i], {area.x1, area.y1}, style, color,
                         opacity, antialias);
    }
  }
  void position_reading_title(const Shell& shell) {
    const auto& w = widgets_[shell.index];
    auto* top = lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(w.icon) || shell.numeric_sublabel
                          ? w.sensor_container : w.icon;
    const auto* detail = shell.stacked_reading ? w.sensor_container : shell.numeric_sublabel ? w.icon : nullptr;
    const int subtitle_height = detail ? lv_obj_get_height(detail) : 0;
    int offset = detail ? subtitle_height + CARD_SUBLABEL_GAP : 0;
    if (detail) {
      lv_area_t detail_bounds;
      lv_obj_get_coords(detail, &detail_bounds);
      const int detail_top = detail_bounds.y1;
      lv_obj_get_transformed_area(detail, &detail_bounds, LV_OBJ_POINT_TRANSFORM_FLAG_NONE);
      offset += std::max<int>(0, detail_top - detail_bounds.y1);
    }
    lv_area_t content, reading;
    lv_obj_get_content_coords(w.button, &content);
    if (top == detail || lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(top)) {
      reading.y2 = content.y1 - 1;
    } else {
      lv_obj_get_coords(top, &reading);
      lv_obj_get_transformed_area(top, &reading, LV_OBJ_POINT_TRANSFORM_FLAG_NONE);
    }
    const auto* font = lv_obj_get_style_text_font(w.label, LV_PART_MAIN);
    const auto line_space = lv_obj_get_style_text_line_space(w.label, LV_PART_MAIN);
    const int scale = std::max<int>(256, lv_obj_get_style_transform_scale_y(w.label, LV_PART_MAIN));
    const int available = content.y2 - offset - reading.y2 - CARD_SUBLABEL_GAP;
    const int allowed = slider_geometry::title_height_for_space(available * 256 / scale, font->line_height, line_space);
    const int preferred = detail && shell.cell.row_span == 1 && shell.cell.column_span == 1
                              ? font->line_height : shell.title_max_height;
    const int maximum = std::min(allowed, preferred);
    if (detail)
      offset += (maximum * (scale - 256) + 255) / 256;
    if (lv_obj_get_style_y(w.label, LV_PART_MAIN) != -offset)
      lv_obj_set_y(w.label, -offset);
    if (lv_obj_get_style_max_height(w.label, LV_PART_MAIN) != maximum)
      lv_obj_set_style_max_height(w.label, maximum, LV_PART_MAIN);
  }
  static bool has_pressed_color(const BasicCardDefinition& definition) {
    return definition.kind == BasicCardKind::ALARM ||
           (definition.custom_off && !definition.custom_on && !definition.theme_active &&
            !(definition.kind == BasicCardKind::WIFI_QR && definition.qr_tile));
  }
  static void event(lv_event_t *event) {
    auto *shell=static_cast<Shell *>(lv_event_get_user_data(event));auto *port=shell->port;
    if (port->stop_covered_input(event)) return;
    const auto code=lv_event_get_code(event);
    if (code == LV_EVENT_DRAW_MAIN && shell->token.binding && shell->definition &&
        shell->definition->definition.kind == BasicCardKind::NUMBER && shell->definition->graph) {
      const auto& graph = *shell->definition->graph;
      const auto& w = port->widgets_[shell->index];
      lv_area_t box;
      lv_obj_get_content_coords(w.button, &box);
      // Live Reading places the icon above the plot and the digits under
      // the title. Ordinary numeric cards place the digits at the top.
      for (auto* child : {w.sensor_container, w.label, w.icon}) {
        if (lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(child)) continue;
        lv_area_t bounds;
        lv_obj_get_coords(child, &bounds);
        lv_obj_get_transformed_area(child, &bounds, LV_OBJ_POINT_TRANSFORM_FLAG_NONE);
        if (child == (shell->stacked_reading ? w.icon : w.sensor_container))
          box.y1 = std::max(box.y1, bounds.y2 + 2);
        else
          box.y2 = std::min(box.y2, bounds.y1 - 2);
      }
      const auto& theme = port->theme_;
      const auto text = lv_obj_get_style_text_color(w.value, LV_PART_MAIN);
      const auto ink = graph.settings.color == UINT32_MAX ? text :
          lv_color_hex(correct_display_color(graph.settings.color, theme.red_percent, theme.green_percent, theme.blue_percent));
      const auto* font = shell->cell.row_span >= 2 && shell->cell.column_span >= 2 ? theme.forecast_small_font : nullptr;
      draw_sensor_graph(lv_event_get_layer(event), graph, box, shell->definition->definition.precision, font, text, ink);
      return;
    }
    if (code == LV_EVENT_CHILD_CHANGED) {
      const auto& w = port->widgets_[shell->index];
      const auto* child = lv_event_get_param(event);
      if (shell->bound_title && (child == w.icon || child == w.sensor_container))
        port->position_reading_title(*shell);
      return;
    }
    if (code == LV_EVENT_SIZE_CHANGED) {
      if (shell->bound_title) port->position_reading_title(*shell);
      port->update_fill_geometry(*shell);
      port->update_forecast(*shell);
      port->update_qr(*shell);
      if (shell->definition && media_text(shell->definition->definition.kind)) {
        if (port->media_finishing_)
          port->media_layout_dirty_[shell->index] = true;
        else
          port->dirty_[shell->index] = true;
      }
      return;
    }
    if (code == LV_EVENT_PRESSED) {
      port->press(*shell);
      return;
    }
    if (code == LV_EVENT_PRESS_LOST) {
      shell->pressed = {};
      if (shell->definition &&
          has_pressed_color(shell->definition->definition))
        port->paint(shell->index, shell->token);
      return;
    }
    if (code == LV_EVENT_RELEASED && shell->definition &&
        has_pressed_color(shell->definition->definition)) {
      port->paint(shell->index, shell->token);
      return;
    }
    if (code != LV_EVENT_CLICKED)
      return;
    port->click(*shell);
  }
  static bool activates_on_press(const BasicCardDefinition &card) {
    if (card.confirmation) return false;
    switch (card.kind) {
      case BasicCardKind::TOGGLE: {
        // Only the Switch card's supported domains. Legacy button entities
        // also use TOGGLE but send a one-shot action on release.
        const auto dot = card.entity.find('.');
        if (dot == std::string_view::npos || dot + 1 == card.entity.size()) return false;
        const auto domain = card.entity.substr(0, dot);
        return domain == "switch" || domain == "light" || domain == "input_boolean" || domain == "fan";
      }
      case BasicCardKind::ALARM:
        return card.alarm.panel;
      case BasicCardKind::MEDIA_ACTION:
        return card.media.kind == MediaActionKind::PREVIOUS ||
               card.media.kind == MediaActionKind::NEXT ||
               card.media.kind == MediaActionKind::PLAY_PAUSE;
      case BasicCardKind::MEDIA_NOW_PLAYING:
        return card.media.play_pause_background;
      case BasicCardKind::FAN_DIRECTION:
      case BasicCardKind::FAN_SWITCH:
      case BasicCardKind::FAN_OSCILLATE:
      case BasicCardKind::LIGHT:
      case BasicCardKind::CLIMATE:
      case BasicCardKind::COVER:
      case BasicCardKind::FAN_CONTROL:
      case BasicCardKind::FAN_PRESET:
      case BasicCardKind::OPTION_SELECT:
      case BasicCardKind::MEDIA_CONTROL:
      case BasicCardKind::MEDIA_COVER_ART:
      case BasicCardKind::FORECAST:
      case BasicCardKind::WIFI_QR:
      case BasicCardKind::IMAGE:
        return true;
      default:
        return false;
    }
  }
  void press(Shell &item) {
    auto *shell = &item;
    auto *port = this;
    // Device wake handlers can clear their guard before CLICKED in the same
    // LVGL event sequence. A press rejected at its start must stay rejected.
    shell->pressed = {};
    if (!port->actions_.valid ||
        !port->actions_.valid(port->actions_.owner, shell->token))
      return;
    shell->pressed = shell->token;
    if (shell->token.back ||
        (shell->definition && shell->definition->definition.opens_subpage())) {
      // Queue navigation on touch-down. Waiting for CLICKED first renders the
      // pressed old page and then waits for release before preparing the new one.
      // click() consumes the captured token, so release cannot navigate twice.
      port->click(*shell);
      return;
    }
    if (shell->definition && shell->definition->definition.ha_input &&
        !timer_card(*shell))
      shell->button_press_connection = port->state_.connection_generation();
    if (shell->definition &&
        (shell->definition->definition.kind == BasicCardKind::COVER_COMMAND ||
         shell->definition->definition.kind == BasicCardKind::COVER_TOGGLE ||
         shell->definition->definition.kind == BasicCardKind::ACCESS ||
         shell->definition->definition.kind == BasicCardKind::CLEANING ||
         shell->definition->definition.kind == BasicCardKind::ALARM ||
         shell->definition->definition.kind == BasicCardKind::IMAGE ||
         shell->definition->definition.confirmation))
      shell->gesture_connection = port->state_.connection_generation();
    if (shell->definition &&
        has_pressed_color(shell->definition->definition))
      port->paint(shell->index, shell->token);
    if (shell->definition && activates_on_press(shell->definition->definition)) {
      // Reuse the click checks after capturing the connection. click() consumes
      // the press token, including when both edges arrive in the same read.
      port->click(*shell);
      return;
    }
    if (timer_card(*shell)) {
      port->timer_->loop();
      if (shell->gesture_connection != port->timer_->connection_generation())
        shell->pending_target = -1;
      shell->gesture_connection = port->timer_->connection_generation();
    }
  }
  void click(Shell &item) {
    auto *shell = &item;
    auto *port = this;
    const auto origin=shell->pressed;shell->pressed={};
    if(!same(origin,shell->token)||!port->actions_.valid||!port->actions_.valid(port->actions_.owner,origin))return;
    if(origin.back){if(port->actions_.back)port->actions_.back(port->actions_.owner,origin);return;}
    if(!shell->definition)return;
    const auto &definition=shell->definition->definition;
    if (definition.ha_input && !timer_card(*shell) &&
        shell->button_press_connection != port->state_.connection_generation())
      return;
    if (definition.confirmation) {
      if (definition.kind == BasicCardKind::ACTION) {
        if (port->actions_.confirmation)
          port->actions_.confirmation(port->actions_.owner, origin, shell->button_press_connection, false);
        return;
      }
      if (definition.kind == BasicCardKind::TOGGLE) {
        const auto source =
            port->state_.read_attribute({origin.configuration, origin.card}, definition.entity, {});
        if (source.status != PageEntityStatus::AVAILABLE || !page_confirmation_known(source.value)) return;
        const bool currently_on =
            read_basic_card(definition, {origin.configuration, origin.card}, port->state_).on;
        if (definition.needs_confirmation(currently_on)) {
          if (port->actions_.confirmation)
            port->actions_.confirmation(port->actions_.owner, origin, shell->button_press_connection,
                                        currently_on);
          return;
        }
      }
    }
    if (definition.kind == BasicCardKind::WIFI_QR) {
      if (!definition.qr_payload().empty() && port->actions_.wifi_qr)
        port->actions_.wifi_qr(port->actions_.owner, origin);
      return;
    }
    if (definition.kind == BasicCardKind::ALARM) {
      const auto snapshot =
          read_basic_alarm(definition, {origin.configuration, origin.card}, port->state_, port->alarm_);
      if (!snapshot.enabled || shell->gesture_connection != port->state_.connection_generation()) return;
      if (port->actions_.alarm) port->actions_.alarm(port->actions_.owner, origin);
      return;
    }
    if (definition.kind == BasicCardKind::CLEANING) {
      const auto snapshot =
          read_basic_cleaning(definition, {origin.configuration, origin.card}, port->state_);
      if (snapshot.service && shell->gesture_connection == port->state_.connection_generation()) {
        if (port->actions_.device)
          port->actions_.device(port->actions_.owner, origin, shell->button_press_connection);
        else if (port->actions_.cleaning)
          port->actions_.cleaning(port->actions_.owner, origin, snapshot.service);
      }
      return;
    }
    if (definition.kind == BasicCardKind::ACCESS) {
      port->access_->loop();
      const auto snapshot =
          read_basic_access(definition, {origin.configuration, origin.card}, port->state_, port->access_);
      if (!snapshot.enabled || shell->gesture_connection != port->state_.connection_generation()) return;
      const bool currently_on = definition.access.command ? definition.sensor != "open" : snapshot.history.on;
      if (definition.needs_confirmation(currently_on)) {
        if (port->actions_.confirmation)
          port->actions_.confirmation(port->actions_.owner, origin, shell->button_press_connection,
                                      currently_on);
        return;
      }
      if (port->actions_.device) {
        port->actions_.device(port->actions_.owner, origin, shell->button_press_connection);
        return;
      }
      if (!definition.access.command && definition.access.kind != BasicAccessKind::LOCK)
        lv_obj_add_state(port->widgets_[shell->index].button, LV_STATE_CHECKED);
      if (port->actions_.access)
        port->actions_.access(port->actions_.owner, origin, {snapshot.history.on, snapshot.history.locked});
      return;
    }
    if (definition.kind == BasicCardKind::COVER_TOGGLE) {
      const ConfigurationHandle card{origin.configuration, origin.card};
      if (definition.entity.empty() || shell->gesture_connection != port->state_.connection_generation() ||
          port->state_.read_attribute(card, definition.entity, {}).status == PageEntityStatus::EXHAUSTED)
        return;
      if (port->actions_.device) {
        port->actions_.device(port->actions_.owner, origin, shell->button_press_connection);
        return;
      }
      // Existing cover toggles dispatch without an availability gate and optimistically check the card.
      lv_obj_add_state(port->widgets_[shell->index].button, LV_STATE_CHECKED);
      if (port->actions_.toggle) port->actions_.toggle(port->actions_.owner, origin, definition.entity);
      return;
    }
    if (definition.kind == BasicCardKind::COVER_COMMAND) {
      const auto command =
          read_basic_cover_command(definition, {origin.configuration, origin.card}, port->state_);
      if (shell->gesture_connection == port->state_.connection_generation() && command.supported) {
        if (port->actions_.device)
          port->actions_.device(port->actions_.owner, origin, shell->button_press_connection);
        else if (port->actions_.cover_command)
          port->actions_.cover_command(port->actions_.owner, origin, command);
      }
      return;
    }
    if (definition.kind == BasicCardKind::FAN_SWITCH || definition.kind == BasicCardKind::FAN_OSCILLATE) {
      if (!port->fan_status_) return;
      port->fan_status_->loop();
      const ConfigurationHandle card{origin.configuration, origin.card};
      const auto status = port->fan_status_->read(card).status;
      if (status == PageFanStatus::UNAVAILABLE || status == PageFanStatus::UNSUPPORTED ||
          port->state_.read_attribute(card, definition.entity, {}).status != PageEntityStatus::AVAILABLE ||
          (definition.kind == BasicCardKind::FAN_OSCILLATE &&
           port->state_.read_attribute(card, definition.entity, "oscillating").status !=
               PageEntityStatus::AVAILABLE))
        return;
    }
    if (timer_card(*shell)) {
      port->timer_click(*shell, origin);
      return;
    }
    if (percent_card(*shell) && port->actions_.slider_toggle) {
      port->actions_.slider_toggle(port->actions_.owner, origin, shell->button_press_connection);
      return;
    }
    if(definition.opens_subpage()) {
      const auto target=port->store_.card(origin.card)->target;
      if(port->actions_.open&&target!=NO_PAGE)port->actions_.open(port->actions_.owner,origin,target);
    } else if ((definition.kind == BasicCardKind::FAN_DIRECTION ||
                definition.kind == BasicCardKind::FAN_SWITCH ||
                definition.kind == BasicCardKind::FAN_OSCILLATE) &&
               (port->actions_.device || port->actions_.action)) {
      if (port->actions_.device)
        port->actions_.device(port->actions_.owner, origin, shell->button_press_connection);
      else
        port->actions_.action(port->actions_.owner, origin);
    } else if ((definition.kind == BasicCardKind::FAN_PRESET ||
                definition.kind == BasicCardKind::OPTION_SELECT) &&
               port->actions_.control)
      port->actions_.control(port->actions_.owner, origin);
    else if (definition.kind == BasicCardKind::CLIMATE && port->actions_.climate)
      port->actions_.climate(port->actions_.owner,origin);
    else if (definition.kind == BasicCardKind::SCREEN_LOCK && port->actions_.screen_lock)
      port->actions_.screen_lock(port->actions_.owner, origin, definition.screensaver_on_lock);
    else if ((definition.kind == BasicCardKind::TOGGLE || definition.kind == BasicCardKind::LOCAL_RELAY) &&
             port->actions_.toggle)
      port->actions_.toggle(port->actions_.owner,origin,definition.entity);
    else if ((definition.kind == BasicCardKind::LIGHT || definition.kind == BasicCardKind::COVER ||
              definition.kind == BasicCardKind::FAN_CONTROL) &&
             port->actions_.control)
      port->actions_.control(port->actions_.owner, origin);
    else if(definition.kind==BasicCardKind::FORECAST&&port->actions_.forecast)
      port->actions_.forecast(port->actions_.owner,origin);
    else if((definition.kind==BasicCardKind::MEDIA_ACTION||(definition.kind==BasicCardKind::MEDIA_NOW_PLAYING&&definition.media.play_pause_background))&&port->actions_.media)
      port->actions_.media(port->actions_.owner, origin, shell->button_press_connection);
    else if (definition.kind == BasicCardKind::IMAGE && port->actions_.image) {
      if (shell->gesture_connection == port->state_.connection_generation() &&
          port->image_tiles_->surface(origin).policy.can_open)
        port->actions_.image(port->actions_.owner, origin);
    } else if (definition.kind == BasicCardKind::MEDIA_COVER_ART && port->actions_.media_control)
      port->actions_.media_control(port->actions_.owner, origin);
    else if (definition.kind == BasicCardKind::MEDIA_CONTROL) {
      if (definition.media.kind == MediaActionKind::VOLUME) {
        if (port->actions_.media_volume) port->actions_.media_volume(port->actions_.owner, origin);
      } else if (port->actions_.media_control)
        port->actions_.media_control(port->actions_.owner, origin);
    } else if (definition.kind == BasicCardKind::ACTION && port->actions_.action)
      port->actions_.action(port->actions_.owner,origin);
  }
  PageArenaAllocator &allocator_;PageEntityStateRuntime &state_;std::array<PageBasicWidgets,Slots>widgets_;
  PageViewGeometry geometry_;
  const PageBasicTheme& theme_;
  PageBasicActions actions_;
  bool scene_maintained_{false};
  PageForecastRuntime* forecasts_{nullptr};
  PageMediaStateRuntime* media_{nullptr};
  PageCoverArtView* artwork_{nullptr};
  PageLocalSensorRuntime* local_{nullptr};
  PageLocalRelayRuntime* relay_{nullptr};
  PageFanStatusRuntime* fan_status_{nullptr};
  PagePercentSliderRuntime* percent_slider_{nullptr};
  PageNumberSliderRuntime* number_slider_{nullptr};
  PageLightTemperatureRuntime* temperature_{nullptr};
  PageTimerRuntime* timer_{nullptr};
  PageCoverToggleRuntime* cover_toggle_{nullptr};
  PageAccessStateRuntime* access_{nullptr};
  PageCalendarRuntime* calendar_{nullptr};
  PageTimezoneRuntime* timezone_{nullptr};
  PageAlarmStateRuntime* alarm_{nullptr};
  PageImageTileView* image_tiles_{nullptr};
  PageQrTileView* qr_tiles_{nullptr};
  std::array<Shell, Slots> shells_{};
  Arena active_, staged_;
  PageStore store_;
  bool initialized_{false}, media_finishing_{false};
  mutable bool seen_screen_locked_{false}, timed_feedback_{false};
  mutable std::bitset<Slots> dirty_, progress_dirty_;
  std::bitset<Slots> media_layout_dirty_;
  bool input_covered_{false}, input_cancel_pending_{false}, input_settling_{false};
  size_t callbacks_{0};
  mutable uint64_t seen_alarm_{0}, seen_timezone_{0}, seen_calendar_{0}, seen_access_{0}, seen_cover_toggle_{0},
      seen_timer_{0}, seen_temperature_{0}, seen_number_slider_{0}, seen_percent_slider_{0},
      seen_relay_{0}, seen_local_{0}, seen_theme_{0}, seen_forecast_{0},
      seen_media_{0}, seen_artwork_{0};
  mutable uint64_t seen_fan_status_{0}, seen_state_{0}, seen_media_state_{0}, seen_image_tiles_{0}, seen_qr_tiles_{0};
  PageBasicMemory memory_;
};
}  // namespace espcontrol::pages
