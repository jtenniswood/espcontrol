"""Exercise production colour palettes, sensor backgrounds and state updates."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from generate_media_lifecycle_integration import definition

root = Path(__file__).resolve().parents[2]
headers = root / "components/espcontrol"
source = r'''
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>
struct lv_obj_t;
void lv_label_set_text(lv_obj_t *, const char *) {}
#include "i18n_generated.h"
#include "button_grid_config_parser.h"
#define ESPCONTROL_SUBPAGE_PARSER_ONLY
#include "button_grid_subpages.h"
#include "display_color.h"
#include "button_grid_style.h"
using lv_color_t = uint32_t;
using lv_style_selector_t = int;
constexpr int LV_PART_MAIN = 0, LV_STATE_DEFAULT = 0, LV_STATE_CHECKED = 1, LV_STATE_PRESSED = 2;
constexpr int LV_EVENT_ALL = 0, LV_EVENT_PRESSED = 3, LV_EVENT_RELEASED = 4, LV_EVENT_PRESS_LOST = 5;
constexpr int LV_OPA_COVER = 255, LV_OPA_TRANSP = 0;
struct lv_event_t { lv_obj_t *target; int code; void *user_data = nullptr; void *param = nullptr; };
struct lv_area_t { int x1 = 0, y1 = 0, x2 = 39, y2 = 39; };
using lv_event_cb_t = void (*)(lv_event_t *);
struct lv_obj_t {
  uint32_t background[3] = {}, text[3] = {}, gradient[3] = {};
  int gradient_direction[3] = {};
  int state = 0;
  int flags = 0;
  std::vector<lv_event_cb_t> events;
  std::vector<lv_obj_t *> children;
  std::string content;
  lv_area_t area;
  lv_obj_t *parent = nullptr;
};
struct BtnSlot { lv_obj_t *btn, *icon_lbl = nullptr, *text_lbl = nullptr; };
struct AlarmCardCtx { lv_obj_t *btn; uint32_t off_color; bool off_theme_owned = false; int theme_red_percent = 100, theme_green_percent = 100, theme_blue_percent = 100; };
struct DisplayProfile {
  struct { int red_percent = 100, green_percent = 100, blue_percent = 100; } color;
};
uint32_t lv_color_hex(uint32_t rgb) { return rgb; }
void theme_set_content_background(lv_obj_t *, bool) {}
uint32_t current_grid_sensor_surface_color() { return current_theme().surface_sensor; }
uint32_t current_grid_sensor_color() { return current_theme().surface_secondary; }
uint32_t current_grid_correct_color(uint32_t rgb) { return rgb; }
void lv_obj_set_style_bg_color(lv_obj_t *obj, uint32_t rgb, int selector) { obj->background[selector] = rgb; }
void lv_obj_set_style_text_color(lv_obj_t *obj, uint32_t rgb, int selector) { obj->text[selector] = rgb; }
constexpr int LV_GRAD_DIR_HOR = 1;
void lv_obj_set_style_bg_grad_color(lv_obj_t *obj, uint32_t rgb, int selector) { obj->gradient[selector] = rgb; }
void lv_obj_set_style_bg_grad_dir(lv_obj_t *obj, int direction, int selector) { obj->gradient_direction[selector] = direction; }
void lv_obj_set_style_bg_opa(lv_obj_t *, int, int) {}
void lv_obj_set_style_border_color(lv_obj_t *, uint32_t, int) {}
void lv_obj_set_style_border_width(lv_obj_t *, int, int) {}
void lv_obj_set_style_shadow_width(lv_obj_t *, int, int) {}
uint32_t lv_obj_get_style_text_color(lv_obj_t *obj, int) {
  return obj->text[(obj->state & LV_STATE_PRESSED) ? LV_STATE_PRESSED
    : ((obj->state & LV_STATE_CHECKED) ? LV_STATE_CHECKED : LV_STATE_DEFAULT)];
}
constexpr int CARD_TEXT_COLOR_PROTECTED_FLAG = 16;
bool lv_obj_has_flag(lv_obj_t *obj, int flag) { return (obj->flags & flag) != 0; }
bool lv_obj_has_state(lv_obj_t *obj, int state) { return (obj->state & state) != 0; }
void lv_obj_add_state(lv_obj_t *obj, int state) { obj->state |= state; }
void lv_obj_clear_state(lv_obj_t *obj, int state) { obj->state &= ~state; }
int lv_event_get_code(lv_event_t *event) { return event->code; }
lv_obj_t *lv_event_get_target(lv_event_t *event) { return event->target; }
void lv_obj_remove_event_cb_with_user_data(lv_obj_t *obj, lv_event_cb_t callback, void *) {
  auto &events = obj->events;
  events.erase(std::remove(events.begin(), events.end(), callback), events.end());
}
void lv_obj_add_event_cb(lv_obj_t *obj, lv_event_cb_t callback, int, void *) { obj->events.push_back(callback); }
void send_event(lv_obj_t *obj, int code) {
  lv_event_t event{obj, code};
  for (auto callback : obj->events) callback(&event);
}
inline void bind_card_text_contrast_events(lv_obj_t *);
std::map<std::string, std::function<void(esphome::StringRef)>> subscriptions;
void ha_subscribe_state(const std::string &entity, std::function<void(esphome::StringRef)> callback) {
  subscriptions[entity] = callback;
}
void subscribe_friendly_name(lv_obj_t *, const std::string &) {}
void lv_label_set_display_text(lv_obj_t *label, const char *text) { label->content = text; }
void set_wrapped_button_label_text(lv_obj_t *label, const std::string &text) { label->content = text; }
namespace espcontrol::cards {
const char *status_entity_driver_inactive_icon(const ParsedCfg &, const Context &) { return "off"; }
const char *status_entity_driver_active_icon(const ParsedCfg &, const Context &) { return "on"; }
}
struct ImageCardCtx { bool artwork_visible = false; };
struct MediaNowPlayingCtx {
  lv_obj_t *btn, *icon_lbl, *idle_lbl, *title_lbl, *artist_lbl;
  ImageCardCtx *cover_art;
  bool cover_art_mode = true, custom_fallback_background = false;
  uint32_t fallback_background_color = 0;
};
bool image_card_media_artwork_visible(const ImageCardCtx *ctx) { return ctx && ctx->artwork_visible; }
void set_card_content_disabled(lv_obj_t *, bool) {}
constexpr int LV_STATE_DISABLED = 4, LV_OBJ_FLAG_HIDDEN = 1, LV_OBJ_FLAG_CLICKABLE = 2, LV_OBJ_FLAG_USER_2 = 1<<28;
void set_card_disabled_state(lv_obj_t *obj, bool disabled) {
  if (!obj) return;
  if (disabled) lv_obj_add_state(obj, LV_STATE_DISABLED);
  else lv_obj_clear_state(obj, LV_STATE_DISABLED);
}
bool lv_obj_has_flag(lv_obj_t *obj,int flag){return (obj->flags & flag)!=0;}
constexpr int LV_OPA_50 = 128, MEDIA_CONTROL_SPEAKER_VOLUME_TEXT_OPA = 204;
using lv_coord_t = int;
void lv_obj_add_flag(lv_obj_t *obj, int flag) { obj->flags |= flag; }
void lv_obj_clear_flag(lv_obj_t *obj, int flag) { obj->flags &= ~flag; }
void lv_obj_set_style_opa(lv_obj_t *, int, int) {}
void lv_obj_set_style_text_opa(lv_obj_t *, int, int) {}
int lv_obj_get_height(lv_obj_t *obj) { return obj->area.y2 - obj->area.y1 + 1; }
void lv_obj_set_height(lv_obj_t *, int) {}
struct MediaControlCtx {
  uint32_t accent_color;
  std::string entity_id = "media_player.primary";
  int width_compensation_percent = 100;
  bool selected = true;
};
struct MediaSpeakerRowState {
  std::string entity_id = "media_player.speaker", friendly_name = "Speaker";
  bool selected = false, pending = false, available = true, volume_known = true;
  int volume_pct = 50;
  lv_obj_t *row = nullptr, *name_label = nullptr, *speaker_icon = nullptr;
  lv_obj_t *volume_controls = nullptr, *volume_minus_btn = nullptr, *volume_plus_btn = nullptr, *volume_label = nullptr;
};
bool media_control_group_contains(MediaControlCtx *ctx, const std::string &) { return ctx->selected; }
bool media_control_speaker_row_shows_volume(MediaControlCtx *, MediaSpeakerRowState *) { return true; }
struct ControlModalLayout { int short_side = 480; };
struct TestMediaModal { MediaControlCtx *active = nullptr; };
TestMediaModal &media_control_modal_ui() { static TestMediaModal ui; return ui; }
ControlModalLayout control_modal_calc_layout(int) { return {}; }
int media_control_speaker_row_height(MediaControlCtx *, MediaSpeakerRowState *, int) { return 40; }
std::string media_control_speaker_fallback_name(const std::string &) { return "Speaker"; }
const char *find_icon(const char *name) { return name; }
void media_volume_set_button_enabled(lv_obj_t *, bool) {}
int media_control_volume_max_pct(MediaControlCtx *) { return 100; }
size_t lv_obj_get_child_cnt(lv_obj_t *obj) { return obj->children.size(); }
lv_obj_t *lv_obj_get_child(lv_obj_t *obj, size_t index) { return obj->children[index]; }
int lv_obj_get_width(lv_obj_t *obj) { return obj->area.x2 - obj->area.x1 + 1; }
lv_obj_t *lv_obj_get_parent(lv_obj_t *obj) { return obj->parent; }
void lv_obj_get_coords(lv_obj_t *obj, lv_area_t *area) { *area = obj->area; }
uint32_t lv_obj_get_style_bg_color(lv_obj_t *obj, int) { return obj->background[0]; }
uint32_t lv_color_to_int(uint32_t color) { return color; }
bool lv_color_eq(uint32_t a, uint32_t b) { return a == b; }
void *lv_event_get_user_data(lv_event_t *event) { return event->user_data; }
void *lv_event_get_param(lv_event_t *event) { return event->param; }
bool lv_area_intersect(lv_area_t *result, const lv_area_t *a, const lv_area_t *b) {
  *result = {std::max(a->x1, b->x1), std::max(a->y1, b->y1), std::min(a->x2, b->x2), std::min(a->y2, b->y2)};
  return result->x1 <= result->x2 && result->y1 <= result->y2;
}
constexpr int LV_DRAW_TASK_TYPE_LABEL = 1;
struct lv_layer_t { lv_area_t _clip_area; };
struct lv_draw_label_dsc_t { struct { lv_layer_t *layer; } base; uint32_t color; int text_local = 0; };
struct lv_draw_task_t { int type; lv_area_t area, clip_area; lv_draw_label_dsc_t *descriptor; };
// Solid-surface contrast coverage; image-backed task composition is exercised
// with the production helper in card_background_text_test.py.
lv_draw_task_t *card_background_prepare_text_task(lv_draw_task_t *task) { return task; }
struct DrawnLabel { lv_area_t area, clip; uint32_t color; };
std::vector<DrawnLabel> drawn_labels;
int lv_draw_task_get_type(lv_draw_task_t *task) { return task->type; }
void *lv_draw_task_get_draw_dsc(lv_draw_task_t *task) { return task->descriptor; }
void lv_draw_label(lv_layer_t *layer, lv_draw_label_dsc_t *descriptor, lv_area_t *area) {
  assert(descriptor->text_local == 1);
  drawn_labels.push_back({*area, layer->_clip_area, descriptor->color});
}
'''
grid = (headers / "button_grid_grid.h").read_text()

groups = (
    ("button_grid_slider_contrast.h", "", ("slider_text_contrast_event", "slider_text_contrast_event_cb")),
    ("button_grid_display.h", "", ("display_correct_color",)),
    ("button_grid_layout.h", "", ("parse_hex_color", "apply_button_colors", "apply_button_on_pattern", "apply_card_descendant_text_color", "sync_card_checked_text_color", "card_text_contrast_event_cb", "bind_card_text_contrast_events", "set_card_checked_state")),
    ("button_grid_grid.h", "", ("card_palette_for_config",)),
    ("button_grid_grid.h", "", ("apply_subpage_back_colors",)),
    ("button_grid_sensor_driver.h", "espcontrol::cards", ("sensor_driver_is_local", "sensor_driver_apply_background")),
    ("button_grid_grid.h", "", ("grid_card_uses_sensor_surface",)),
    ("button_grid_weather_driver.h", "espcontrol::cards", ("weather_driver_apply_background",)),
    ("clock_bar.h", "", ("format_fixed_decimal",)),
    ("button_grid_subscriptions.h", "", ("apply_sensor_background", "apply_sensor_active_color", "apply_sensor_color_rules", "subscribe_sensor_color_rules", "subscribe_sensor_value", "subscribe_sensor_text_card_value", "subscribe_sensor_icon_state")),
    ("button_grid_status_entity_driver.h", "espcontrol::cards", ("status_entity_driver_matches", "status_entity_driver_state_active", "status_entity_driver_active_color_enabled", "status_entity_driver_bind_data")),
    ("button_grid_alarm.h", "", ("alarm_theme_off_color", "alarm_set_card_state_colors")),
    ("button_grid_media.h", "", ("media_cover_art_apply_theme", "media_control_refresh_speaker_row")),
    ("button_grid_fan.h", "", ("fan_control_style_binary_button",)),
    ("button_grid_climate.h", "", ("climate_style_range_target_button",)),
)
for filename, namespace, names in groups:
    text = (headers / filename).read_text()
    if namespace:
        source += "\nnamespace " + namespace + " {\n"
    for name in names:
        line, code = definition(text, name)
        source += f'\n#line {line} "{filename}"\n{code}\n'
    if namespace:
        source += "\n}\n"
source += r'''
#line 1 "card_colour_rendering_cases"
int main() {
  // Exercise a glyph crossing each fill edge, including reversed cover fills.
  // Every visible pixel must use the foreground of the surface beneath it.
  for (bool pale_base : {false, true}) for (bool horizontal : {false, true})
    for (bool inverted : {false, true}) for (int percent : {0, 1, 10, 50, 90, 99, 100}) {
      lv_obj_t button, fill;
      button.area = {0, 0, 99, 99};
      button.background[0] = pale_base ? 0xFFFFFF : 0x313131;
      button.text[0] = display_text_color_for_bg(button.background[0]);
      fill.parent = &button;
      fill.background[0] = pale_base ? 0x000000 : 0xFFFFFF;
      fill.area = horizontal
        ? (inverted ? lv_area_t{100-percent, 0, 99, 99} : lv_area_t{0, 0, percent-1, 99})
        : (inverted ? lv_area_t{0, 0, 99, percent-1} : lv_area_t{0, 100-percent, 99, 99});
      lv_layer_t layer{{0, 0, 99, 99}};
      lv_draw_label_dsc_t descriptor{{&layer}, button.text[0]};
      lv_draw_task_t task{LV_DRAW_TASK_TYPE_LABEL, {0, 0, 99, 99}, layer._clip_area, &descriptor};
      lv_event_t event{nullptr, 0, &fill, &task};
      drawn_labels.clear();
      slider_text_contrast_event_cb(&event);
      drawn_labels.push_back({task.area, task.clip_area, descriptor.color});
      assert(layer._clip_area.x1 == 0 && layer._clip_area.y1 == 0 && layer._clip_area.x2 == 99 && layer._clip_area.y2 == 99);
      for (int y = 0; y < 100; ++y) for (int x = 0; x < 100; ++x) {
        int matches = 0;
        const bool filled = x >= fill.area.x1 && x <= fill.area.x2 && y >= fill.area.y1 && y <= fill.area.y2;
        const uint32_t expected = display_text_color_for_bg(filled ? fill.background[0] : button.background[0]);
        for (const auto &draw : drawn_labels) {
          if (x >= draw.clip.x1 && x <= draw.clip.x2 && y >= draw.clip.y1 && y <= draw.clip.y2) {
            ++matches;
            assert(draw.color == expected);
          }
        }
        assert(matches == 1);
      }
    }
  assert(display_text_color_for_bg(0xB2B2B2) == 0xFFFFFF);
  assert(display_text_color_for_bg(0xB3B3B3) == 0x212121);
  assert(display_text_color_for_bg(0x00D9D9) == 0xFFFFFF);
  assert(display_text_color_for_bg(0x00DADA) == 0x212121);

  auto background = parse_cfg("light.kitchen;Kitchen;Auto;Auto;;;;;bg_image=kitchen-scene,card_off_color=3F51B5");
  assert(cfg_option_value(background.options, "bg_image") == "kitchen-scene");
  assert(cfg_option_value(background.options, "card_off_color") == "3F51B5");
  lv_obj_t background_button, background_text, background_shadow;
  background_button.children = {&background_text, &background_shadow};
  background_shadow.flags = CARD_TEXT_COLOR_PROTECTED_FLAG;
  background_shadow.text[0] = 0;
  apply_card_descendant_text_color(&background_button, 0xFFFFFF);
  assert(background_text.text[0] == 0xFFFFFF);
  assert(background_shadow.text[0] == 0);

  for (const std::string token : {"B", "Bd", "Bw", "Bb", "Bt", "Bx"}) {
    for (const std::string prefix : {"", "~"}) {
      const auto order = get_subpage_order(prefix + "1," + token + "=Return%3AHome%2C50%25:#ffec16,2|ignored");
      assert(get_subpage_back_label(order) == "Return:Home,50%");
      assert(get_subpage_back_color(order) == "FFEC16");
      lv_obj_t back, icon, label;
      back.children = {&icon, &label};
      assert(!apply_subpage_back_colors(&back, order, DisplayProfile{}));
      assert(back.background[0] == 0xFFEC16);
      assert(icon.text[0] == 0x212121 && label.text[0] == 0x212121);
      back.state = LV_STATE_PRESSED;
      send_event(&back, LV_EVENT_PRESSED);
      assert(back.background[LV_STATE_PRESSED] == active_card_color(0xFFEC16));
      assert(label.text[0] == display_text_color_for_bg(active_card_color(0xFFEC16)));
      back.state = 0;
      assert(apply_subpage_back_colors(&back, "B", DisplayProfile{}));
      assert(back.background[0] == current_theme().surface_card);
      assert(back.background[LV_STATE_PRESSED] == current_theme().surface_card);
      assert(label.text[0] == display_text_color_for_bg(current_theme().surface_card));
    }
  }
  for (const std::string order : {"", "B", "B=Return%3AHome", "B=Back:invalid", "B=Back:12345", "1=Back:FFEC16"})
    assert(get_subpage_back_color(order).empty());
  assert(get_subpage_back_label("B=Back:invalid") == "Back");
  set_espcontrol_language("de");
  assert(get_subpage_back_label("B=:FFEC16") == "Zurück");
  assert(get_subpage_back_label("B") == "Zurück");
  assert(get_subpage_back_label("B=Return:FFEC16") == "Return");
  set_espcontrol_language("en");
  for (const ThemePalette *theme : {&DARK_THEME, &LIGHT_THEME}) {
    set_active_theme_palette(*theme);
    // Forecast temperatures retain muted grey through card contrast updates.
    lv_obj_t forecast_card, forecast_day, forecast_icon, forecast_temperature;
    forecast_card.children={&forecast_day,&forecast_icon,&forecast_temperature};
    forecast_temperature.flags=LV_OBJ_FLAG_USER_2;
    forecast_temperature.text[0]=theme->text_muted;
    apply_button_colors(&forecast_card,true,0xFFEC16,true,0x212121);
    sync_card_checked_text_color(&forecast_card);
    for(int event:{LV_EVENT_PRESSED,LV_EVENT_RELEASED,LV_EVENT_PRESS_LOST}){
      forecast_card.state=event==LV_EVENT_PRESSED?LV_STATE_PRESSED:0;
      send_event(&forecast_card,event);
      assert(forecast_temperature.text[0]==theme->text_muted);
      assert(forecast_day.text[0]==lv_obj_get_style_text_color(&forecast_card,LV_PART_MAIN));
      assert(forecast_icon.text[0]==forecast_day.text[0]);
    }
    for (uint32_t background : {0xFFEC16u, 0x88C440u, 0xFFFFFFu, 0x00BCD4u}) {
      // A selected media speaker row must use contrast on its actual fill.
      lv_obj_t row_button, name, icon, volume;
      MediaControlCtx media{background};
      MediaSpeakerRowState row;
      row.row = &row_button; row.name_label = &name;
      row.speaker_icon = &icon; row.volume_label = &volume;
      media_control_refresh_speaker_row(&media, &row);
      assert(row_button.background[0] == background);
      for (auto *label : {&name, &icon, &volume})
        assert(label->text[0] == readable_text_color_for_bg(background));
      media.selected = false;
      media_control_refresh_speaker_row(&media, &row);
      assert(row_button.background[0] == theme->surface_primary);
      for (auto *label : {&name, &icon, &volume})
        assert(label->text[0] == theme->text_primary);
      // Cover-art fallbacks preserve a calibrated custom fill through themes.
      lv_obj_t card, idle, title, artist, music;
      ImageCardCtx art;
      MediaNowPlayingCtx cover{&card, &music, &idle, &title, &artist, &art};
      cover.custom_fallback_background = true;
      cover.fallback_background_color = background;
      for (bool visible : {false, true, false}) {
        art.artwork_visible = visible;
        media_cover_art_apply_theme(&cover, *theme);
        assert(card.background[0] == background);
        for (auto *label : {&card, &music, &idle, &title, &artist})
          assert(label->text[0] == (visible ? CARD_ACCENT_TEXT_COLOR : readable_text_color_for_bg(background)));
      }
      cover.custom_fallback_background = false;
      media_cover_art_apply_theme(&cover, *theme);
      assert(card.background[0] == theme->surface_card);
      assert(idle.text[0] == theme->text_primary);
    }
  }
  assert(card_slider_fill_color(0x6633B9) == 0x826AAA);
  assert(active_card_color(0x6633B9) == 0xA385D5);
  assert(card_slider_fill_color(0xFFFFFF) == 0xBFBFBF);
  const auto contrast = [](uint32_t text, uint32_t background) {
    const double a = display_relative_luminance(text) + 50000;
    const double b = display_relative_luminance(background) + 50000;
    return a > b ? a / b : b / a;
  };
  assert(card_pattern_highlight_color(active_card_color(0xA0A0A0)) == 0x4E4E4E);
  assert(card_pattern_highlight_color(0xBFBFBF) == 0xD5D5D5);
  lv_obj_t striped, striped_label;
  striped.children = {&striped_label};
  const auto stripe_base = active_card_color(0xA0A0A0);
  apply_button_colors(&striped, true, stripe_base, true, 0xA0A0A0);
  apply_button_on_pattern(&striped, "on_pattern=stripes", true, stripe_base);
  set_card_checked_state(&striped, true);
  assert(striped.gradient[LV_STATE_CHECKED] == 0x4E4E4E);
  assert(striped.gradient[LV_STATE_PRESSED] == 0x4E4E4E);
  assert(striped.gradient_direction[LV_STATE_CHECKED] == LV_GRAD_DIR_HOR);
  assert(striped_label.text[0] == display_text_color_for_bg(stripe_base));
  for (uint32_t value = 0; value <= 255; ++value) {
    const uint32_t background = value * 0x010101;
    assert(card_slider_fill_color(background) != background);
    const auto active = active_card_color(background);
    const auto foreground = display_text_color_for_bg(active);
    assert(contrast(foreground, card_pattern_highlight_color(active)) >= contrast(foreground, active));
  }
  for (uint32_t background : {0x6D6D6Du, 0x6D6D6Eu, 0x6D6E6Du, 0x6E6D6Du, 0x6E6E6Du, 0x6D6E6Eu, 0x6E6D6Eu, 0x6E6E6Eu}) {
    assert(card_slider_fill_color(background) != background);
    assert(contrast(display_text_color_for_bg(background), card_slider_fill_color(background)) >= 4.5);
  }
  for (uint32_t base : {0xAAC93Fu, 0xEED146u, 0xEA3323u, 0x8F28ABu, 0xA0A0A0u}) {
    const auto active = active_card_color(base);
    const auto foreground = display_text_color_for_bg(active);
    assert(contrast(foreground, active) >= 2.1);
    assert(contrast(foreground, card_pattern_highlight_color(active)) >= 4.5);
  }
  assert(active_card_color(0xAAC93F) == 0x80972F);
  assert(active_card_color(0xEED146) == 0xB39D35);
  assert(display_text_color_for_bg(0x80972F) == 0xFFFFFF);
  assert(display_text_color_for_bg(0xB39D35) == 0xFFFFFF);
  CardPalette defaults;
  defaults.has_on = defaults.has_off = defaults.has_sensor_color = true;
  defaults.on_val = 0xFF8C00;
  defaults.off_val = 0x313131;
  defaults.sensor_val = 0x212121;
  assert(card_slider_fill_color(defaults) == defaults.on_val);
  DisplayProfile display;
  for (const std::string type : {"", "sensor", "presence", "door_window", "light_control", "fan_control", "media", "cover"}) {
    for (const std::string mode : {"matching", "theme", "custom"}) {
      const std::string options = "card_off_color=6633B9,card_active_color=" + mode + ",card_on_color=FFFFFF";
      const ParsedCfg configs[] = {
        parse_cfg("light.test;Test;Auto;Auto;sensor.test;;" + type + ";;" + options),
        parsed_cfg_from_subpage_btn(parse_subpage_config("B,1|light.test:Test:Auto:Auto:sensor.test::" + type + "::" + options).at(0)),
        parsed_cfg_from_subpage_btn(parse_subpage_config("~B,1|" + type + ",light.test,Test,,,sensor.test,,," + encode_compact_field(options)).at(0)),
      };
      for (const auto &config : configs) {
        for (uint32_t accent : {0xFF8C00u, 0x00BCD4u}) {
          defaults.on_val = accent;
          for (int calibration : {100, 50}) {
            display.color.red_percent = calibration;
            const auto palette = card_palette_for_config(defaults, config, display);
            const uint32_t expected = mode == "theme" ? accent : display_correct_color(mode == "custom" ? 0xFFFFFF : 0xA385D5, display);
            assert(palette.on_val == expected);
            assert(card_slider_fill_color(palette) == (mode == "matching"
              ? card_slider_fill_color(palette.off_val) : expected));
            assert(palette.off_val == display_correct_color(0x6633B9, display));
            lv_obj_t button, label;
            button.children = {&label};
            apply_button_colors(&button, palette.has_on, palette.on_val, palette.has_off, palette.off_val);
            set_card_checked_state(&button, true);
            assert(button.background[LV_STATE_CHECKED] == expected);
            assert(label.text[0] == display_text_color_for_bg(expected));
            set_card_checked_state(&button, false);
            assert(label.text[0] == display_text_color_for_bg(palette.off_val));
          }
        }
      }
    }
  }
  display.color.red_percent = 100;
  defaults.on_val = 0xFF8C00;
  assert(card_progress_color(0xFF8C00) == 0xFFAF4D);
  assert(card_progress_color(0x9D9D9D) == 0xBABABA);
  assert(display_text_color_for_bg(0x00BCD4) == 0xFFFFFF);
  assert(display_text_color_for_bg(lighter_card_color(0x00BCD4)) == 0xFFFFFF);
  assert(display_text_color_for_bg(0xBFEAFF) == 0x212121);
  struct Colour { const char *hex; uint32_t base, active, text; };
  const Colour colours[] = {
    {"AAC93F", 0xAAC93F, 0x80972F, 0x212121},
    {"EED146", 0xEED146, 0xB39D35, 0x212121},
    {"6633B9", 0x6633B9, 0xA385D5, 0xFFFFFF},
    {"FF0000", 0xFF0000, 0xFF6666, 0xFFFFFF},
    {"F6402C", 0xF6402C, 0xFA8C80, 0xFFFFFF},
    {"FF8C00", 0xFF8C00, 0xFFBA66, 0xFFFFFF},
    {"1093F5", 0x1093F5, 0x70BEF9, 0xFFFFFF},
    {"46AF4A", 0x46AF4A, 0x90CF92, 0xFFFFFF},
    {"009687", 0x009687, 0x66C0B7, 0xFFFFFF},
    {"00BBD5", 0x00BBD5, 0x66D6E6, 0xFFFFFF},
    {"00BCD4", 0x00BCD4, 0x66D7E5, 0xFFFFFF},
    {"B2B2B2", 0xB2B2B2, 0x868686, 0xFFFFFF},
    {"B3B3B3", 0xB3B3B3, 0x868686, 0x212121},
    {"88C440", 0x88C440, 0x669330, 0x212121},
    {"CCDD1E", 0xCCDD1E, 0x99A617, 0x212121},
    {"FFFFFF", 0xFFFFFF, 0xBFBFBF, 0x212121},
    {"FFEC16", 0xFFEC16, 0xBFB111, 0x212121},
    {"000000", 0x000000, 0x666666, 0xFFFFFF},
  };
  for (const auto &colour : colours) {
    lv_obj_t modal_button, modal_label;
    modal_button.children = {&modal_label};
    fan_control_style_binary_button(&modal_button, true, colour.active, theme_display_color(current_theme().surface_primary));
    assert(modal_label.text[0] == display_text_color_for_bg(colour.active));
    climate_style_range_target_button(&modal_button, true, colour.active);
    assert(modal_label.text[0] == display_text_color_for_bg(colour.active));
    for (const std::string type : {"sensor", "local_sensor"}) {
      for (const std::string precision : {"0", "text", "icon", "time"}) {
        const std::string options = "card_off_color=" + std::string(colour.hex);
        const std::string main = "sensor.temp;Temperature;Thermometer;Auto;sensor.temp;C;" + type + ";" + precision + ";" + options;
        const std::string legacy = "B,1|sensor.temp:Temperature:Thermometer:Auto:sensor.temp:C:" + type + ":" + precision + ":" + options;
        const std::string compact = "~B,1|" + type + ",sensor.temp,Temperature,Thermometer,,sensor.temp,C," + precision + "," + options;
        const ParsedCfg configs[] = {
          parse_cfg(main),
          parsed_cfg_from_subpage_btn(parse_subpage_config(legacy).at(0)),
          parsed_cfg_from_subpage_btn(parse_subpage_config(compact).at(0)),
        };
        for (const auto &config : configs) {
          const auto palette = card_palette_for_config(defaults, config, display);
          lv_obj_t button, label, value, unit;
          button.children = {&label, &value, &unit};
          BtnSlot slot{&button};
          apply_button_colors(&button, palette.has_on, palette.on_val, palette.has_off, palette.off_val);
          sync_card_checked_text_color(&button);
          espcontrol::cards::sensor_driver_apply_background(slot, palette);
          assert(palette.custom_background);
          const auto fill = card_slider_fill_color(palette);
          const auto foreground = readable_text_color_for_bg(palette.off_val);
          assert(contrast(foreground, fill) >= std::min(4.5, contrast(foreground, palette.off_val)));
          assert(fill != palette.off_val);
          assert(palette.on_val != palette.off_val);
          assert(palette.progress_val == card_progress_color(colour.base));
          assert(palette.progress_val != colour.base);
          assert(palette.surface_sensor_val == colour.base);
          assert(button.background[LV_STATE_DEFAULT] == colour.base);
          assert(button.background[LV_STATE_CHECKED] == colour.active);
          assert(label.text[0] == colour.text && value.text[0] == colour.text && unit.text[0] == colour.text);
          apply_button_colors(&button, palette.has_on, palette.on_val, palette.has_off, palette.off_val);
          assert(button.events.size() == 1);
          button.state = LV_STATE_PRESSED;
          send_event(&button, LV_EVENT_PRESSED);
          assert(value.text[0] == display_text_color_for_bg(colour.active));
          button.state = 0;
          send_event(&button, LV_EVENT_RELEASED);
          assert(value.text[0] == colour.text);
          button.state = LV_STATE_PRESSED;
          send_event(&button, LV_EVENT_PRESSED);
          button.state = 0;
          send_event(&button, LV_EVENT_PRESS_LOST);
          assert(value.text[0] == colour.text);
          set_card_checked_state(&button, true);
          assert(value.text[0] == display_text_color_for_bg(colour.active));
          set_card_checked_state(&button, false);
          assert(value.text[0] == colour.text);
          for (const char *state : {"42", "0", "42"}) {
            apply_sensor_active_color(&button, true, esphome::StringRef(state), palette.on_val, palette.sensor_val, false, true, true);
            const auto expected = std::string(state) == "0" ? colour.base : colour.active;
            assert(button.background[0] == expected);
            assert(value.text[0] == display_text_color_for_bg(expected));
            assert(label.text[0] == value.text[0] && unit.text[0] == value.text[0]);
          }
          apply_sensor_active_color(&button, true, esphome::StringRef("unavailable"), palette.on_val, palette.sensor_val, true, false, true);
          assert(button.background[0] == colour.base);
          espcontrol::cards::weather_driver_apply_background(slot, palette);
          assert(button.background[0] == colour.base);
        }
      }
    }
    for (const std::string type : {"door_window", "presence"}) {
      const std::string options = "active_color,card_off_color=" + std::string(colour.hex);
      const ParsedCfg configs[] = {
        parse_cfg(";Status;Auto;Auto;binary_sensor.status;;" + type + ";;" + options),
        parsed_cfg_from_subpage_btn(parse_subpage_config("B,1|:Status:Auto:Auto:binary_sensor.status::" + type + "::" + options).at(0)),
        parsed_cfg_from_subpage_btn(parse_subpage_config("~B,1|" + type + ",,Status,,,binary_sensor.status,,,active_color%2Ccard_off_color=" + colour.hex).at(0)),
      };
      for (size_t index = 0; index < 3; ++index) {
        const auto &config = configs[index];
        const auto context = card_runtime_context(config, index == 0
          ? espcontrol::cards::Surface::MAIN_GRID : espcontrol::cards::Surface::SUBPAGE);
        const auto palette = card_palette_for_config(defaults, config, display);
        lv_obj_t button, label, icon;
        button.children = {&label, &icon};
        BtnSlot slot{&button, &icon, &label};
        apply_button_colors(&button, palette.has_on, palette.on_val, palette.has_off, palette.off_val);
        sync_card_checked_text_color(&button);
        subscriptions.clear();
        assert(espcontrol::cards::status_entity_driver_bind_data(slot, config, context, palette));
        assert(subscriptions.count(config.sensor) == 1);
        assert(icon.content == "Minus" && (button.state & LV_STATE_DISABLED));
        for (const char *state : {"on", "off", "unknown", "unavailable", "", "on"}) {
          subscriptions.at(config.sensor)(esphome::StringRef(state));
          const auto expected = std::string(state) == "on" ? colour.active : colour.base;
          const bool unavailable = ha_state_unavailable_ref(esphome::StringRef(state));
          assert(bool(button.state & LV_STATE_DISABLED) == unavailable);
          assert(icon.content == (unavailable ? "Minus" : (std::string(state) == "on" ? "on" : "off")));
          assert(button.background[0] == expected);
          assert(label.text[0] == display_text_color_for_bg(expected));
          assert(icon.text[0] == label.text[0]);
        }
      }
    }
  }
  // A conditional Action card uses the normal Action surface and retains its pressed colour.
  {
    lv_obj_t button, label;
    button.children = {&label};
    apply_button_colors(&button, true, 0xFFAA00, true, current_theme().surface_card);
    const auto config = parse_cfg("script.ac;AC;Flash;Auto;script.turn_on;;action;;"
      "color_rules=1/climate.office/eq/cool/3C64DE/na/888888");
    auto rules = action_card_color_rules(config, action_card_state_entity(config));
    assert(rules.entity == "climate.office");
    subscribe_sensor_color_rules(&button, std::move(rules), UINT32_MAX, false);
    const auto &update = subscriptions.at("climate.office");
    for (const auto &[state, background] : std::vector<std::pair<const char *, uint32_t>>{
        {"cool", 0x3C64DE}, {"off", current_theme().surface_card}, {"unavailable", 0x888888}}) {
      update(esphome::StringRef(state));
      assert(button.background[0] == background);
      assert(button.background[LV_STATE_PRESSED] == 0xFFAA00);
    }
    subscriptions.erase("climate.office");
  }
  // Colour the unrounded reading, while keeping the value, unit and foreground in sync.
  const auto threshold_config = parse_cfg(
    "sensor.room;Room;Auto;Auto;sensor.room;%;sensor;;"
    "active_color,threshold_colors=35/65/000000/FFFFFF/EA3323");
  const auto thresholds = sensor_color_rules(threshold_config.options);
  assert(thresholds.rules.size() == 3);
  for (uint32_t custom : {UINT32_MAX, uint32_t{0x6633B9}}) {
    lv_obj_t button, label, value, unit;
    button.children = {&label, &value, &unit};
    subscribe_sensor_value(&value, threshold_config.sensor, 0, &unit, "%",
                           &button, true, 0xFFAA00, true, custom, thresholds.rules);
    const auto &update = subscriptions.at(threshold_config.sensor);
    struct Reading { const char *state; const char *display; uint32_t background; };
    const Reading readings[] = {
      {"34.9", "35", 0x000000}, {"35", "35", 0xFFFFFF}, {"48", "48", 0xFFFFFF},
      {"65", "65", 0xFFFFFF}, {"65.1", "65", 0xEA3323}, {"unavailable", "", 0},
      {"48garbage", "", 0}, {"nan", "", 0}, {"48", "48", 0xFFFFFF},
    };
    for (const auto &reading : readings) {
      update(esphome::StringRef(reading.state));
      const bool valid = reading.display[0] != '\0';
      const uint32_t bg = valid ? reading.background :
        (custom == UINT32_MAX ? current_grid_sensor_surface_color() : custom);
      const uint32_t fg = valid || custom != UINT32_MAX
        ? display_text_color_for_bg(bg) : current_theme().text_primary;
      assert(button.background[0] == bg);
      assert(value.content == reading.display && unit.content == (valid ? "%" : ""));
      assert(label.text[0] == fg && value.text[0] == fg && unit.text[0] == fg);
    }
    subscriptions.erase(threshold_config.sensor);
  }
  {
    lv_obj_t tile, reading, unit;
    auto rules = sensor_color_rules("color_rules=1/sensor.battery_flow/lt/-1000/EA3323/in/-1000/-1/EED146/gt/0/64AD54");
    subscribe_sensor_value(&reading, "sensor.battery_charge", 0, &unit, "%", &tile);
    subscribe_sensor_color_rules(&tile, std::move(rules), 0x123456);
    subscriptions.at("sensor.battery_charge")(esphome::StringRef("73"));
    const auto &change = subscriptions.at("sensor.battery_flow");
    for (const auto &[state, color] : std::vector<std::pair<const char *, uint32_t>>{
      {"0", 0x123456}, {"-1001", 0xEA3323}, {"-1000", 0xEED146}, {"-1", 0xEED146},
      {"-0.5", 0x123456}, {"1", 0x64AD54}, {"unavailable", 0x123456},
    }) {
      change(esphome::StringRef(state));
      assert(tile.background[0] == color);
      assert(reading.content == "73" && unit.content == "%");
    }
    change(esphome::StringRef("5"));
    subscriptions.at("sensor.battery_charge")(esphome::StringRef("74"));
    assert(tile.background[0] == 0x64AD54 && reading.content == "74");
    subscriptions.erase("sensor.battery_charge");
    subscriptions.erase("sensor.battery_flow");
  }
  {
    lv_obj_t tile, label;
    const auto dryer = parse_cfg(
      ";Dryer;Auto;Auto;sensor.dryer;;sensor;text;color_rules=1//eq/running%252Fwarm/64AD54/na/EA3323,"
      "state_labels,state_input=running/warm,state_output=Drying");
    auto rules = sensor_color_rules(dryer.options);
    subscribe_sensor_text_card_value(&label, dryer, &tile, false, 0, true, 0x123456, rules.rules);
    subscriptions.at("sensor.dryer")(esphome::StringRef("running/warm"));
    assert(tile.background[0] == 0x64AD54 && label.content == "Drying");
    subscriptions.at("sensor.dryer")(esphome::StringRef("stopped"));
    assert(tile.background[0] == 0x123456 && label.content == "Stopped");
    subscriptions.at("sensor.dryer")(esphome::StringRef("unavailable"));
    assert(tile.background[0] == 0xEA3323);
    auto reported = sensor_color_rules("color_rules=1/sensor.tile_colour/rgb");
    subscribe_sensor_color_rules(&tile, std::move(reported), 0x123456);
    subscriptions.at("sensor.tile_colour")(esphome::StringRef("#0012ab"));
    assert(tile.background[0] == 0x0012AB);
    subscriptions.at("sensor.tile_colour")(esphome::StringRef("0x000000"));
    assert(tile.background[0] == 0);
    subscriptions.at("sensor.tile_colour")(esphome::StringRef("invalid"));
    assert(tile.background[0] == 0x123456);
    subscriptions.erase("sensor.dryer");
    subscriptions.erase("sensor.tile_colour");
  }
  {
    const auto saved = parse_cfg(
      ";Sensor;Auto;Auto;sensor.sample;;sensor;time;"
      "color_rules=2//theme/gt/30/EA3323,card_off_color=8F28AB");
    assert(card_palette_for_config(CardPalette{}, saved, DisplayProfile{}).custom_background);
    for (const auto surface : {espcontrol::cards::Surface::MAIN_GRID, espcontrol::cards::Surface::SUBPAGE}) {
      const auto context = card_runtime_context(saved, surface);
      assert(grid_card_uses_sensor_surface(context, saved, true));
      auto custom = saved;
      custom.options = "color_rules=2//000000/gt/30/EA3323,card_off_color=8F28AB";
      assert(!grid_card_uses_sensor_surface(context, custom, true));
      custom.options = "card_off_color=8F28AB";
      assert(!grid_card_uses_sensor_surface(context, custom, true));
      assert(grid_card_uses_sensor_surface(context, custom, false));
    }
    const auto missing = parse_sensor_color_rules("2///eq/unknown/EED146/ci/UNAVAILABLE/FFFFFF/na/EA3323");
    assert(sensor_color_for_state(missing.rules, "unknown", true) == 0xEED146);
    assert(sensor_color_for_state(missing.rules, "Unavailable", true) == 0xFFFFFF);
    assert(sensor_color_for_state(missing.rules, "", true) == 0xEA3323);
  }
  {
    const auto config = parse_cfg(
      ";Sensor;Auto;Auto;sensor.sample;;sensor;icon;"
      "color_rules=2//000000/num/60/EA3323/ci/Straße/64AD54/eq/READY/FFFFFF");
    const auto rules = sensor_color_rules(config.options);
    assert(rules.fallback == 0 && rules.rules.size() == 3);
    assert(parse_sensor_color_rules("2//theme/lt/0/EA3323").fallback == UINT32_MAX);
    assert(parse_sensor_color_rules("2//invalid/lt/0/EA3323").rules.empty());
    assert(parse_sensor_color_rules("1//num/60/EA3323").rules.empty());
    lv_obj_t tile, label;
    tile.children = {&label};
    for (const auto &[state, color] : std::vector<std::pair<const char *, uint32_t>>{
      {"6e1", 0xEA3323}, {"60.1", 0x000000}, {" STRASSE ", 0x64AD54},
      {"READY", 0xFFFFFF}, {"ready", 0x000000}, {"unavailable", 0x000000},
    }) {
      apply_sensor_color_rules(&tile, rules.rules, esphome::StringRef(state), *rules.fallback);
      assert(tile.background[0] == color);
      assert(label.text[0] == display_text_color_for_bg(color));
    }
    for (const ThemePalette *theme : {&LIGHT_THEME, &DARK_THEME}) {
      set_active_theme_palette(*theme);
      apply_sensor_color_rules(&tile, rules.rules, esphome::StringRef("unavailable"), UINT32_MAX);
      assert(tile.background[0] == current_grid_sensor_surface_color());
      assert(label.text[0] == current_theme().text_primary);
    }
  }
  // Icon Sensors use the same unknown treatment while preserving configured icons.
  for (bool active_colour : {false, true}) {
    ParsedCfg config;
    config.sensor = "binary_sensor.icon"; config.icon = "My Off"; config.icon_on = "My On";
    lv_obj_t button, icon;
    subscribe_sensor_icon_state(&button, &icon, config, active_colour);
    assert(icon.content == "Minus" && (button.state & LV_STATE_DISABLED));
    for (const char *state : {"on", "unavailable", "off", "unknown", "", "on"}) {
      subscriptions.at(config.sensor)(esphome::StringRef(state));
      const bool unavailable = ha_state_unavailable_ref(esphome::StringRef(state));
      assert(bool(button.state & LV_STATE_DISABLED) == unavailable);
      assert(icon.content == (unavailable ? "Minus" : (std::string(state) == "on" ? "My On" : "My Off")));
      assert(bool(button.state & LV_STATE_CHECKED) == (active_colour && std::string(state) == "on"));
      assert(!(button.flags & LV_OBJ_FLAG_CLICKABLE));
    }
  }
  for (const char *options : {"", "card_off_color=invalid"}) {
    ParsedCfg config;
    config.options = options;
    const auto palette = card_palette_for_config(defaults, config, display);
    assert(palette.on_val == defaults.on_val && palette.off_val == defaults.off_val);
    assert(palette.sensor_val == defaults.sensor_val);
  }
  ParsedCfg config;
  config.options = "card_off_color=FF8C00";
  display.color.red_percent = 50;
  display.color.green_percent = 75;
  const auto corrected_progress = card_palette_for_config(defaults, config, display);
  assert(corrected_progress.progress_val == display_correct_color(0xFFAF4D, display));
  for (const ThemePalette *theme : {&DARK_THEME, &LIGHT_THEME}) {
    set_active_theme_palette(*theme);
    const auto neutral = card_palette_for_config(CardPalette{}, ParsedCfg{}, DisplayProfile{});
    assert(!neutral.custom_background && neutral.surface_sensor_val == theme->surface_sensor);
    const auto custom = card_palette_for_config(CardPalette{}, config, DisplayProfile{});
    assert(custom.custom_background && custom.surface_sensor_val == 0xFF8C00);
    lv_obj_t sensor, label;
    sensor.children = {&label};
    ParsedCfg text_config;
    text_config.sensor = "sensor.text";
    subscribe_sensor_text_card_value(&label, text_config, &sensor, true, custom.on_val, true, custom.surface_sensor_val);
    subscriptions.at(text_config.sensor)(esphome::StringRef("unavailable"));
    assert(sensor.background[0] == custom.surface_sensor_val);
    assert(label.text[0] == display_text_color_for_bg(custom.surface_sensor_val));
    subscribe_sensor_text_card_value(&label, text_config, &sensor, true, neutral.on_val, true);
    subscriptions.at(text_config.sensor)(esphome::StringRef("unavailable"));
    assert(sensor.background[0] == theme->surface_sensor);
  }
  set_active_theme_palette(DARK_THEME);
  const auto corrected = card_palette_for_config(defaults, config, display);
  assert(corrected.sensor_val == 0x7F6900);
  assert(corrected.off_val == corrected.sensor_val);
  assert(corrected.on_val == 0x7F8B66);
  assert(card_slider_fill_color(corrected) == card_slider_fill_color(corrected.off_val));
  assert(defaults.sensor_val == 0x212121);
  const auto explicit_colour = card_palette_for_config(CardPalette{}, config, DisplayProfile{});
  assert(explicit_colour.has_on && explicit_colour.has_off && explicit_colour.has_sensor_color);
  assert(explicit_colour.sensor_val == 0xFF8C00);
  lv_obj_t alarm, alarm_label;
  alarm.children = {&alarm_label};
  AlarmCardCtx alarm_context{&alarm, 0xFFEC16};
  alarm_set_card_state_colors(&alarm_context, 0xFFF25C);
  set_card_checked_state(&alarm, true);
  assert(alarm_label.text[0] == 0x212121);
  alarm_set_card_state_colors(&alarm_context, 0xC62828);
  assert(alarm.background[LV_STATE_CHECKED] == 0xC62828);
  assert(alarm_label.text[0] == 0xFFFFFF);
  alarm_set_card_state_colors(&alarm_context, 0xFFF25C);
  assert(alarm_label.text[0] == 0x212121);
}
'''
with tempfile.TemporaryDirectory(prefix="card-colour-rendering-") as directory:
    cpp = Path(directory) / "test.cpp"
    binary = Path(directory) / "test"
    cpp.write_text(source)
    subprocess.run([sys.argv[1] if len(sys.argv) > 1 else "c++", "-std=c++17", "-include", str(Path(__file__).with_name("lvgl_flag_stubs.h")), "-Wall", "-Wextra", "-Werror",
                    "-I" + str(root / "tests/firmware/stubs"), "-I" + str(headers), str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("Card colour rendering checks passed: main/subpage sensor backgrounds, state updates, contrast, defaults and display correction.")
