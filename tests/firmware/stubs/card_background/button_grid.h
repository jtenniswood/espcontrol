#pragma once

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Host boundary for the complete renderer. Keep real binding, retry, timer,
// per-page ownership and cache decisions in card_background_rendering.cpp.
constexpr int MAX_GRID_SLOTS = 20;
int bounded_grid_slots(int n) { return std::clamp(n, 0, MAX_GRID_SLOTS); }
template<class... Args> void ESP_LOGD(Args...) {}
template<class... Args> void ESP_LOGI(Args...) {}
#define ESP_LOGW(...) ((void)0)
#define ESPHOME_VERSION_CODE 1
#define VERSION_CODE(...) 1
constexpr int ESP_OK = 0;
using lv_coord_t = int;
using lv_state_t = unsigned;
using lv_style_selector_t = unsigned;
constexpr int LV_PART_MAIN = 0, LV_OPA_COVER = 255, LV_OPA_TRANSP = 0;
constexpr int LV_STATE_DEFAULT = 0, LV_STATE_CHECKED = 1, LV_STATE_PRESSED = 2, LV_STATE_DISABLED = 4;
constexpr int LV_OBJ_FLAG_HIDDEN = 1, LV_OBJ_FLAG_CLICKABLE = 2, LV_OBJ_FLAG_SCROLLABLE = 4;
constexpr int LV_EVENT_CHILD_CREATED = 1;

struct lv_obj_t {
  lv_obj_t *parent = nullptr;
  int width = 160, height = 160;
  bool hidden = false;
  const void *source = nullptr;
};
lv_obj_t *visible = nullptr;
int layouts = 0, clears = 0, reads = 0, writes = 0, loads = 0, releases = 0;
size_t bytes_read = 0;
std::vector<lv_obj_t *> widgets;
lv_obj_t *lv_scr_act() { return visible; }
lv_obj_t *lv_obj_get_parent(lv_obj_t *obj) { return obj->parent; }
int lv_obj_get_width(lv_obj_t *obj) { return obj->width; }
int lv_obj_get_height(lv_obj_t *obj) { return obj->height; }
void lv_obj_update_layout(lv_obj_t *) { ++layouts; }
lv_obj_t *lv_image_create(lv_obj_t *btn) {
  auto *widget = new lv_obj_t{btn};
  widgets.push_back(widget);
  return widget;
}
void lv_obj_del(lv_obj_t *widget) {
  assert(!widget->source);
  widgets.erase(std::find(widgets.begin(), widgets.end(), widget));
  delete widget;
}
void image_card_clear_widget_source(lv_obj_t *widget) {
  if (!widget) return;
  ++clears;
  widget->source = nullptr;
  widget->hidden = true;
}
void image_card_set_widget_source(lv_obj_t *widget, const void *source, bool reveal = true) {
  widget->source = source;
  widget->hidden = !reveal;
}
namespace espcontrol::lvgl_flags {
template<int Flag> void set(lv_obj_t *obj, bool value) {
  if (Flag == LV_OBJ_FLAG_HIDDEN) obj->hidden = value;
}
template<int> bool is_set(lv_obj_t *obj) { return obj->hidden; }
}

struct lv_timer_t {
  void (*tick)(lv_timer_t *);
  void *data;
  uint32_t period;
};
int timers = 0;
lv_timer_t *lv_timer_create(void (*tick)(lv_timer_t *), uint32_t period, void *data) {
  ++timers;
  return new lv_timer_t{tick, data, period};
}
void lv_timer_del(lv_timer_t *timer) { --timers; delete timer; }
void *lv_timer_get_user_data(lv_timer_t *timer) { return timer->data; }

namespace esphome {
uint32_t now = 0;
uint32_t millis() { return now; }
namespace card_image_store {
struct CardImageInfo { uint32_t crc32 = 1; };
}
namespace artwork_image {
enum class ImageResizeMode { COVER };
struct ArtworkImage {
  int width = 0, height = 0;
  std::string key;
  std::vector<uint8_t> frame;
  std::vector<std::function<void(bool)>> finished;
  std::vector<std::function<void()>> errors;
  void release() {
    for (auto *widget : widgets) assert(widget->source != this);
    ++releases;
    frame.clear();
  }
  void set_target_size(int w, int h) { width = w; height = h; }
  void set_resize_mode(ImageResizeMode mode) { assert(mode == ImageResizeMode::COVER); }
  int get_fixed_width() const { return width; }
  int get_fixed_height() const { return height; }
  const std::string &get_url() const { return key; }
  const uint8_t *get_buffer_data() const { return frame.data(); }
  size_t get_active_buffer_size() const { return frame.size(); }
  void add_on_finished_callback(std::function<void(bool)> cb) { finished.push_back(cb); }
  void add_on_error_callback(std::function<void()> cb) { errors.push_back(cb); }
  void complete(bool cached = false) {
    frame.resize(width * height * 2);
    for (auto &cb : finished) cb(cached);
  }
  bool request_update_rgb565_frame(const std::string &url, int w, int h,
                                   const std::function<bool(uint8_t *, size_t)> &loader) {
    key = url;
    frame.resize(w * h * 2);
    if (!loader(frame.data(), frame.size())) return false;
    complete(true);
    return true;
  }
  bool request_update_container(bool, const std::string &url) {
    key = url;
    ++loads;
    return true;  // Test controls completion or error.
  }
};
}
}
using Image = esphome::artwork_image::ArtworkImage;
namespace espcontrol {
struct Assets {
  uint32_t crc = 1, read_ms = 0;
  bool present = true, cached = true;
  template<typename T> T &ensure_card_background_runtime(void (*)(T &)) {
    static T state;
    return state;
  }
  template<typename T> const T *card_background_runtime_if_present() {
    return &ensure_card_background_runtime<T>(nullptr);
  }
  bool find(const std::string &, esphome::card_image_store::CardImageInfo &info) {
    info.crc32 = crc;
    return present;
  }
  bool has_rgb565_cache(const std::string &, uint32_t, int, int) { return cached; }
  bool read_rgb565_cache(const std::string &, uint32_t, int, int, uint8_t *, size_t size) {
    esphome::now += read_ms;
    ++reads;
    bytes_read += size;
    return true;
  }
  int write_rgb565_cache(const std::string &, uint32_t, int, int, const uint8_t *, size_t) {
    ++writes;
    return ESP_OK;
  }
  bool open(const std::string &) { return present; }
} assets;
Assets *card_asset_service() { return &assets; }
}

struct GridConfig { Image **card_background_images; int card_background_image_count; };
struct BtnSlot {
  lv_obj_t *btn;
  lv_obj_t *icon_lbl = nullptr, *text_lbl = nullptr, *subpage_lbl = nullptr, *sensor_container = nullptr;
};
struct ParsedCfg { std::string options; };
constexpr int CARD_BACKGROUND_IMAGE_OPTION = 1;
bool card_background_supported_card(const ParsedCfg &) { return true; }
std::string cfg_option_value(const std::string &id, int) { return id; }
bool card_background_image_id_valid(const std::string &id) { return !id.empty(); }

// Text and style behavior is exercised separately by card_background_text_test.
struct lv_event_t {};
using Event = void (*)(lv_event_t *);
using Query = bool (*)(lv_obj_t *);
Query &card_background_text_query() { static Query query; return query; }
unsigned lv_obj_get_event_count(lv_obj_t *) { return 0; }
unsigned lv_obj_get_child_cnt(lv_obj_t *) { return 0; }
lv_obj_t *lv_obj_get_child(lv_obj_t *, unsigned) { return nullptr; }
Event lv_obj_get_event_dsc(lv_obj_t *, unsigned) { return nullptr; }
Event lv_event_dsc_get_cb(Event event) { return event; }
void *lv_event_get_param(lv_event_t *) { return nullptr; }
void slider_text_contrast_event_cb(lv_event_t *) {}
void card_background_text_event_cb(lv_event_t *) {}
void card_background_bind_text_label(lv_obj_t *, bool) {}
void lv_obj_remove_event_cb(lv_obj_t *, Event) {}
void lv_obj_add_event_cb(lv_obj_t *, Event, int, void *) {}
void lv_obj_invalidate(lv_obj_t *) {}
void lv_obj_move_background(lv_obj_t *) {}
void lv_obj_move_foreground(lv_obj_t *) {}
void image_card_delete_label_shadow(lv_obj_t *, lv_obj_t *) {}
bool image_card_position_widget_after_layout(lv_obj_t *, lv_obj_t *) { return true; }
void image_card_apply_tile_image_align(lv_obj_t *) {}
void notify_dashboard_content_changed() {}
void lv_obj_set_style_pad_all(lv_obj_t *, int, unsigned) {}
void lv_obj_set_style_border_width(lv_obj_t *, int, unsigned) {}
void lv_obj_set_style_opa(lv_obj_t *, int, unsigned) {}
void lv_obj_set_style_bg_opa(lv_obj_t *, int, unsigned) {}
void lv_obj_set_style_img_opa(lv_obj_t *, int, unsigned) {}
void lv_obj_set_style_img_recolor_opa(lv_obj_t *, int, unsigned) {}
