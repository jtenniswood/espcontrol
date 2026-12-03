#include <array>
#include <cassert>
#include <cstdlib>

#include "modal_page_cover.h"

extern "C" {
void lv_mem_init() {}
void lv_mem_deinit() {}
lv_mem_pool_t lv_mem_add_pool(void*, size_t) { return nullptr; }
void lv_mem_remove_pool(lv_mem_pool_t) {}
void* lv_malloc_core(size_t size) { return std::malloc(size); }
void lv_free_core(void* ptr) { std::free(ptr); }
void* lv_realloc_core(void* ptr, size_t size) { return std::realloc(ptr, size); }
void lv_mem_monitor_core(lv_mem_monitor_t* out) { *out = {}; }
lv_result_t lv_mem_test_core() { return LV_RESULT_OK; }
}

namespace {
constexpr int screen_size = 100;
constexpr lv_area_t interior{48, 48, 51, 51};
constexpr lv_area_t corner{20, 20, 22, 22};
constexpr lv_area_t margin{4, 47, 7, 50};
constexpr lv_area_t boundary{18, 47, 24, 50};

void count_event(lv_event_t* event) {
  ++*static_cast<unsigned*>(lv_event_get_user_data(event));
}

void dismiss(lv_event_t* event) {
  auto* overlay = static_cast<lv_obj_t*>(lv_event_get_user_data(event));
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(overlay, true);
}

struct Pointer {
  lv_point_t point{};
  lv_indev_state_t state{LV_INDEV_STATE_RELEASED};

  static void read(lv_indev_t* device, lv_indev_data_t* data) {
    auto& pointer = *static_cast<Pointer*>(lv_indev_get_user_data(device));
    data->point = pointer.point;
    data->state = pointer.state;
  }

  void tap(lv_indev_t* device, lv_point_t position) {
    point = position;
    state = LV_INDEV_STATE_PRESSED;
    lv_indev_read(device);
    state = LV_INDEV_STATE_RELEASED;
    lv_indev_read(device);
  }
};
}  // namespace

int main() {
  lv_init();
  auto* display = lv_display_create(screen_size, screen_size);
  lv_timer_pause(lv_display_get_refr_timer(display));
  alignas(64) std::array<uint8_t, screen_size * 8 * 4> buffer{};
  lv_display_set_buffers(display, buffer.data(), nullptr, sizeof(buffer), LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(display, [](lv_display_t* d, const lv_area_t*, uint8_t*) { lv_display_flush_ready(d); });

  auto* dashboard = lv_button_create(lv_display_get_screen_active(display));
  lv_obj_set_size(dashboard, lv_pct(100), lv_pct(100));
  unsigned dashboard_draws = 0;
  unsigned dashboard_taps = 0;
  lv_obj_add_event_cb(dashboard, count_event, LV_EVENT_DRAW_MAIN, &dashboard_draws);
  lv_obj_add_event_cb(dashboard, count_event, LV_EVENT_CLICKED, &dashboard_taps);

  // The notification uses a persistent, transparent hit target with a clipped
  // panel inside it. Back and the margins both dismiss it.
  auto* overlay = lv_obj_create(lv_display_get_layer_top(display));
  lv_obj_remove_style_all(overlay);
  lv_obj_set_size(overlay, lv_pct(100), lv_pct(100));
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(overlay, true);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(overlay, false);
  lv_obj_add_event_cb(overlay, dismiss, LV_EVENT_CLICKED, overlay);
  auto* panel = lv_obj_create(overlay);
  lv_obj_remove_style_all(panel);
  lv_obj_set_pos(panel, 20, 20);
  lv_obj_set_size(panel, 60, 60);
  lv_obj_set_style_radius(panel, 16, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_clip_corner(panel, true, LV_PART_MAIN);
  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE>(panel, false);
  auto* back = lv_button_create(panel);
  lv_obj_set_pos(back, 12, 12);
  lv_obj_set_size(back, 10, 10);
  unsigned back_taps = 0;
  lv_obj_add_event_cb(back, count_event, LV_EVENT_CLICKED, &back_taps);
  lv_obj_add_event_cb(back, dismiss, LV_EVENT_CLICKED, overlay);
  espcontrol::modal_page_cover::attach(panel);

  auto draws_dashboard = [&](const lv_area_t& area) {
    lv_refr_now(display);  // Settle visibility, style and geometry first.
    dashboard_draws = 0;
    lv_obj_invalidate_area(dashboard, &area);
    lv_refr_now(display);
    return dashboard_draws != 0;
  };
  assert(!draws_dashboard(interior));
  assert(draws_dashboard(corner));
  assert(draws_dashboard(margin));
  assert(draws_dashboard(boundary));
  lv_obj_set_style_bg_opa(panel, LV_OPA_50, LV_PART_MAIN);
  assert(draws_dashboard(interior));
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, LV_PART_MAIN);

  Pointer pointer;
  auto* device = lv_indev_create();
  lv_indev_set_type(device, LV_INDEV_TYPE_POINTER);
  lv_indev_set_display(device, display);
  lv_indev_set_user_data(device, &pointer);
  lv_indev_set_read_cb(device, Pointer::read);
  lv_timer_pause(lv_indev_get_read_timer(device));

  pointer.tap(device, {36, 36});
  assert(back_taps == 1 && dashboard_taps == 0);
  assert(espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(overlay));
  dashboard_draws = 0;
  lv_refr_now(display);  // Hiding the notification must repair the dashboard immediately.
  assert(dashboard_draws > 0);
  assert(draws_dashboard(interior));
  pointer.tap(device, {50, 50});
  assert(dashboard_taps == 1);

  espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(overlay, false);
  assert(!draws_dashboard(interior));
  pointer.tap(device, {6, 48});
  assert(back_taps == 1 && dashboard_taps == 1);
  assert(espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(overlay));
  assert(draws_dashboard(interior));
  pointer.tap(device, {6, 48});
  assert(dashboard_taps == 2);

  lv_indev_delete(device);
  lv_obj_delete(overlay);
  lv_display_delete(display);
  lv_deinit();
}
