#!/usr/bin/env python3
"""Exercise the production screensaver compositor with a clock, P4 accelerator stub and S3 RGB565 pixels."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
renderer = (root / 'components/artwork_image/photo_crossfade.cpp').read_text()
renderer = renderer[renderer.index('namespace esphome::artwork_image'):renderer.index('#elif')]
stubs = r'''
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#define ESP_LOGW(...)
inline constexpr int ESP_OK = 0, LV_COLOR_FORMAT_RGB565 = 1, MALLOC_CAP_SPIRAM = 1, MALLOC_CAP_DMA = 2;
inline constexpr int PPA_OPERATION_BLEND = 0, PPA_DATA_BURST_LENGTH_32 = 32, PPA_BLEND_COLOR_MODE_RGB565 = 0;
inline constexpr int PPA_ALPHA_NO_CHANGE = 0, PPA_ALPHA_FIX_VALUE = 1, PPA_TRANS_MODE_BLOCKING = 0;
struct lv_image_dsc_t {
  struct { unsigned w=1, h=1, cf=LV_COLOR_FORMAT_RGB565, stride=2; } header;
  const uint8_t *data{}; unsigned data_size=2;
};
struct lv_obj_t { const lv_image_dsc_t *bound{}; };
struct lv_timer_t { void (*tick)(lv_timer_t *); void *ctx; };
static lv_timer_t *timer;
static uint32_t now;
static int held, outputs, clients;
static bool fail_alloc, fail_blend;
void lv_image_set_src(lv_obj_t *w, const lv_image_dsc_t *src) { w->bound = src; }
void lv_image_cache_drop(const lv_image_dsc_t *) {}
void lv_obj_invalidate(lv_obj_t *) {}
lv_timer_t *lv_timer_create(void (*tick)(lv_timer_t *), unsigned, void *ctx) {
  assert(!timer); return timer = new lv_timer_t{tick, ctx};
}
void lv_timer_delete(lv_timer_t *t) { assert(t == timer); delete timer; timer = nullptr; }
void *lv_timer_get_user_data(lv_timer_t *t) { return t->ctx; }
uint32_t lv_tick_get() { return now; }
uint32_t lv_tick_elaps(uint32_t start) { return now - start; }
using ppa_client_handle_t = void *;
struct ppa_client_config_t { int oper_type, data_burst_length; };
struct ppa_blend_oper_config_t {
  struct { const void *buffer; unsigned pic_w, pic_h, block_w, block_h, blend_cm; } in_bg, in_fg;
  struct { void *buffer; size_t buffer_size; unsigned pic_w, pic_h, blend_cm; } out;
  unsigned mode, bg_alpha_update_mode, fg_alpha_update_mode, fg_alpha_fix_val;
};
int ppa_register_client(ppa_client_config_t *, void **client) { ++clients; *client = &clients; return ESP_OK; }
void ppa_unregister_client(void *) { --clients; }
int ppa_do_blend(void *, ppa_blend_oper_config_t *c) {
  if (fail_blend) return -1;
  auto alpha = c->fg_alpha_fix_val;
  auto bg = *static_cast<const uint8_t *>(c->in_bg.buffer);
  auto fg = *static_cast<const uint8_t *>(c->in_fg.buffer);
  *static_cast<uint8_t *>(c->out.buffer) = (bg * (255 - alpha) + fg * alpha) / 255;
  return ESP_OK;
}
void *heap_caps_aligned_alloc(size_t, size_t n, int) { if (fail_alloc) return nullptr; ++outputs; return malloc(n); }
inline constexpr int MALLOC_CAP_8BIT = 4;
size_t heap_caps_get_free_size(int) { return 2 * 1024 * 1024; }
void *heap_caps_malloc(size_t n, int caps) { return heap_caps_aligned_alloc(0, n, caps); }
void heap_caps_free(void *p) { if (p) { --outputs; free(p); } }
namespace esphome {
template<class T> struct RAMAllocator { void deallocate(T *p, size_t) { if (p) { --held; free(p); } } };
namespace artwork_image {
struct ArtworkImage {
  lv_image_dsc_t descriptor; uint8_t *retired{}; bool animated{};
  auto *get_lv_image_dsc() { return &descriptor; }
  bool image_is_animated() { return animated; }
  uint8_t *take_retired_pixels(const uint8_t *p) {
    if (!p || retired != p) return nullptr;
    auto *owned = retired; retired = nullptr; ++held; return owned;
  }
};
}}
'''
checks = r'''
int main() {
  using namespace esphome::artwork_image;
  ArtworkImage img;
  lv_obj_t widget;
  auto deliver = [&](int value) {
    free(img.retired);
    img.retired = const_cast<uint8_t *>(img.descriptor.data);
    auto *pixels = static_cast<uint8_t *>(malloc(2)); *reinterpret_cast<uint16_t *>(pixels) = value;
    img.descriptor.data = pixels;
    lv_image_set_src(&widget, &img.descriptor);
    present_screensaver_photo(&widget, img);
  };
  auto idle = [&]() { assert(!timer && held == 0 && outputs == 0 && clients == 0); };
  deliver(0); idle();
#if defined(CONFIG_IDF_TARGET_ESP32S3)
  deliver(0xffff); // White over black: each component must land at its own midpoint.
#else
  deliver(255);
#endif
  assert(timer && held == 1 && widget.bound->data[0] == 0);
  now += 500; timer->tick(timer);
#if defined(CONFIG_IDF_TARGET_ESP32S3)
  const uint16_t expected = (15u << 11) | (31u << 5) | 15u;
  assert(*reinterpret_cast<const uint16_t *>(widget.bound->data) == expected);
#else
  const uint8_t expected = 127;
#endif
  lv_image_set_src(&widget, &img.descriptor); // Cached delivery while blending.
  present_screensaver_photo(&widget, img); assert(widget.bound->data[0] == (expected & 255));
  now += 700; timer->tick(timer); idle(); assert(widget.bound == &img.descriptor);
  deliver(64); assert(timer);
  deliver(128); assert(timer && held == 1 && widget.bound->data[0] == 64);
  reset_screensaver_photo(); idle(); assert(widget.bound->data[0] == 128);
  deliver(8); idle(); // First photo after wake or source change.
  fail_alloc = true; deliver(55); idle(); assert(widget.bound->data[0] == 55);
  fail_alloc = false; deliver(99); assert(timer);
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  fail_blend = true; now += 33; timer->tick(timer); idle(); assert(widget.bound->data[0] == 99);
#else
  now += 1000; timer->tick(timer); idle(); assert(widget.bound->data[0] == 99);
#endif
  fail_blend = false; img.animated = true; deliver(12); idle();
  img.animated = false; deliver(44); idle();
  reset_screensaver_photo();
  free(img.retired); free(const_cast<uint8_t *>(img.descriptor.data));
}
'''
with tempfile.TemporaryDirectory() as directory:
    source = Path(directory) / 'test.cpp'
    source.write_text('#include "image_pipeline_policy.h"\n' + stubs + renderer + checks)
    binary = source.with_suffix('')
    for target in ('ESP32P4', 'ESP32S3'):
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror', f'-DCONFIG_IDF_TARGET_{target}',
                        '-I', str(root / 'components/artwork_image'), str(source), '-o', str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
print('Photo crossfade timing, ownership, interruption and fallback checks passed.')
