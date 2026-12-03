#include <cassert>
#include <cstdlib>

#include "lvgl.h"
#include "modal_page_cover.h"

extern "C" {
void lv_mem_init() {}
void lv_mem_deinit() {}
lv_mem_pool_t lv_mem_add_pool(void *, size_t) { return nullptr; }
void lv_mem_remove_pool(lv_mem_pool_t) {}
void *lv_malloc_core(size_t size) { return std::malloc(size); }
void lv_free_core(void *ptr) { std::free(ptr); }
void *lv_realloc_core(void *ptr, size_t size) { return std::realloc(ptr, size); }
void lv_mem_monitor_core(lv_mem_monitor_t *monitor) { *monitor = {}; }
lv_result_t lv_mem_test_core() { return LV_RESULT_OK; }
}

int main() {
  lv_init();
  auto *display = lv_display_create(480, 480);
  static uint16_t pixels[480 * 16];
  lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
  lv_display_set_buffers(display, pixels, nullptr, sizeof(pixels), LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(display, [](lv_display_t *d, const lv_area_t *, uint8_t *) { lv_display_flush_ready(d); });

  auto *screen = lv_display_get_screen_active(display);
  auto *dashboard = lv_obj_create(screen);
  lv_obj_remove_style_all(dashboard);
  lv_obj_set_size(dashboard, 480, 480);
  unsigned background_draws = 0;
  lv_obj_add_event_cb(dashboard, [](lv_event_t *event) {
    ++*static_cast<unsigned *>(lv_event_get_user_data(event));
  }, LV_EVENT_DRAW_MAIN, &background_draws);

  auto *overlay = lv_obj_create(lv_display_get_layer_top(display));
  lv_obj_remove_style_all(overlay);
  lv_obj_set_size(overlay, 480, 480);
  lv_obj_remove_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
  auto *panel = lv_obj_create(overlay);
  lv_obj_remove_style_all(panel);
  lv_obj_set_pos(panel, 20, 40);
  lv_obj_set_size(panel, 440, 400);
  lv_obj_set_style_bg_color(panel, lv_color_black(), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(panel, 24, LV_PART_MAIN);
  espcontrol::modal_page_cover::attach(panel);
  lv_refr_now(display);

  auto draws = [&](const lv_area_t &area) {
    background_draws = 0;
    lv_obj_invalidate_area(dashboard, &area);
    lv_refr_now(display);
    return background_draws > 0;
  };
  constexpr lv_area_t interior{100, 100, 119, 119};
  constexpr lv_area_t corner{20, 40, 24, 44};
  constexpr lv_area_t clock_bar{100, 0, 119, 19};
  assert(lv_obj_is_visible(screen));
  assert(!draws(interior));
  assert(draws(corner));
  assert(draws(clock_bar));
  lv_obj_set_style_bg_opa(panel, LV_OPA_50, LV_PART_MAIN);
  lv_refr_now(display);
  assert(draws(interior));
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, LV_PART_MAIN);
  lv_refr_now(display);
  assert(!draws(interior));

  auto *marker = lv_obj_get_child(screen, -1);
  assert(marker != dashboard && !lv_obj_has_flag(marker, LV_OBJ_FLAG_CLICKABLE));

  unsigned panel_presses = 0;
  unsigned dashboard_presses = 0;
  const auto count_press = [](lv_event_t *event) {
    ++*static_cast<unsigned *>(lv_event_get_user_data(event));
  };
  lv_obj_add_event_cb(panel, count_press, LV_EVENT_PRESSED, &panel_presses);
  lv_obj_add_event_cb(dashboard, count_press, LV_EVENT_PRESSED, &dashboard_presses);
  lv_indev_data_t pointer{};
  pointer.point = {110, 110};
  auto *input = lv_indev_create();
  lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
  lv_indev_set_display(input, display);
  lv_indev_set_mode(input, LV_INDEV_MODE_EVENT);
  lv_indev_set_user_data(input, &pointer);
  lv_indev_set_read_cb(input, [](lv_indev_t *device, lv_indev_data_t *data) {
    *data = *static_cast<lv_indev_data_t *>(lv_indev_get_user_data(device));
  });
  const auto tap = [&] {
    pointer.state = LV_INDEV_STATE_PRESSED;
    lv_indev_read(input);
    pointer.state = LV_INDEV_STATE_RELEASED;
    lv_indev_read(input);
  };
  tap();
  assert(panel_presses == 1 && dashboard_presses == 0);

  lv_obj_add_flag(overlay, LV_OBJ_FLAG_HIDDEN);
  lv_refr_now(display);
  assert(draws(interior));
  lv_obj_delete(overlay);
  assert(lv_obj_get_child_count(screen) == 1);
  assert(draws(interior));
  tap();
  assert(dashboard_presses == 1);
  lv_indev_delete(input);
  lv_display_delete(display);
  lv_deinit();
}
