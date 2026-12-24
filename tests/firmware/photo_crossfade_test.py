#!/usr/bin/env python3
"""Drive the P4 compositor through LVGL flushes and the panel transfer callback."""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
header = (root / 'components/artwork_image/artwork_image.h').read_text()
support = re.search(r'constexpr bool supports_screensaver_photo_crossfade\(.*?^}', header, re.S | re.M)[0]
renderer = (root / 'components/artwork_image/photo_crossfade.cpp').read_text()
renderer = renderer[renderer.index('namespace esphome::artwork_image'):renderer.index('#elif')]
stubs = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>
#define ESP_LOGI(...)
constexpr int ESP_OK = 0, LV_COLOR_FORMAT_RGB565 = 1, LV_DISPLAY_RENDER_MODE_PARTIAL = 2;
constexpr int MALLOC_CAP_SPIRAM = 1, MALLOC_CAP_DMA = 2, PPA_OPERATION_BLEND = 0;
constexpr int PPA_DATA_BURST_LENGTH_32 = 32, PPA_BLEND_COLOR_MODE_RGB565 = 0, PPA_ALPHA_NO_CHANGE = 0;
constexpr int PPA_ALPHA_FIX_VALUE = 1, PPA_TRANS_MODE_BLOCKING = 0;
struct lv_area_t { int x1, y1, x2, y2; };
int lv_area_get_width(const lv_area_t *a) { return a->x2 - a->x1 + 1; }
int lv_area_get_height(const lv_area_t *a) { return a->y2 - a->y1 + 1; }
struct lv_display_t;
using lv_display_flush_cb_t = void (*)(lv_display_t *,const lv_area_t *,uint8_t *);
struct lv_display_t {
  lv_display_flush_cb_t flush{};
  struct { unsigned data_size=16; struct { unsigned stride=8; } header; } buf;
  bool last=true, full_dirty=false;
  int acknowledgments=0;
};
struct lv_timer_t { void (*tick)(lv_timer_t *); void *ctx; };
static lv_timer_t *timer;
static uint32_t now;
static int outputs, clients, full_transfers, tiny_draws;
static bool fail_alloc, fail_blend;
static std::array<uint16_t,8> scene{}, panel{};
uint32_t lv_tick_get() { return now; }
uint32_t lv_tick_elaps(uint32_t start) { return now-start; }
auto lv_display_get_flush_cb(lv_display_t *d) { return d->flush; }
void lv_display_set_flush_cb(lv_display_t *d, lv_display_flush_cb_t cb) { d->flush=cb; }
auto *lv_display_get_buf_active(lv_display_t *d) { return &d->buf; }
int lv_display_get_render_mode(lv_display_t *) { return LV_DISPLAY_RENDER_MODE_PARTIAL; }
int lv_display_get_color_format(lv_display_t *) { return LV_COLOR_FORMAT_RGB565; }
bool lv_display_flush_is_last(lv_display_t *d) { return d->last; }
void lv_display_flush_ready(lv_display_t *d) { ++d->acknowledgments; }
auto *lv_display_get_screen_active(lv_display_t *d) { return d; }
void lv_obj_invalidate(lv_display_t *d) { d->full_dirty=true; }
void lv_obj_invalidate_area(lv_display_t *, const lv_area_t *a) { assert(a->x2==0 && a->y2==0); }
void lv_refr_now(lv_display_t *d) {
  lv_area_t a{0,0,0,0};
  if (d->full_dirty) { a.x2=3; a.y2=1; d->full_dirty=false; } else ++tiny_draws;
  d->buf.header.stride = lv_area_get_width(&a)*2;
  d->flush(d,&a,reinterpret_cast<uint8_t *>(scene.data()));
}
void normal(lv_display_t *d,const lv_area_t *a,uint8_t *pixels) {
  if (lv_area_get_width(a)==4 && lv_area_get_height(a)==2) ++full_transfers;
  auto *p=reinterpret_cast<uint16_t *>(pixels);
  for(int y=a->y1;y<=a->y2;++y)
    for(int x=a->x1;x<=a->x2;++x) panel[4*y+x]=*p++;
  lv_display_flush_ready(d);
}
lv_timer_t *lv_timer_create(void (*tick)(lv_timer_t *), unsigned, void *ctx) {
  assert(!timer); return timer = new lv_timer_t{tick, ctx};
}
void lv_timer_delete(lv_timer_t *t) { assert(t==timer); delete timer; timer=nullptr; }
void *lv_timer_get_user_data(lv_timer_t *t) { return t->ctx; }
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
  auto *bg = static_cast<const uint16_t *>(c->in_bg.buffer);
  auto *fg = static_cast<const uint16_t *>(c->in_fg.buffer);
  auto *out = static_cast<uint16_t *>(c->out.buffer);
  for(unsigned i=0;i<c->out.pic_w*c->out.pic_h;++i) out[i]=(bg[i]*(255-alpha)+fg[i]*alpha)/255;
  return ESP_OK;
}
void *heap_caps_aligned_alloc(size_t, size_t n, int) { if (fail_alloc) return nullptr; ++outputs; return malloc(n); }
void heap_caps_free(void *p) { if (p) { --outputs; free(p); } }
namespace esphome {
struct HighFrequencyLoopRequester { void start() {} void stop() {} };
namespace lvgl {
struct LvglComponent {
  lv_display_t disp;
  int rotation=180;
  auto *get_disp() { return &disp; }
  int get_width() const { return 4; }
  int get_height() const { return 2; }
  int get_rotation() const { return rotation; }
  bool is_paused() const { return false; }
};
}}
'''
checks = r'''
using esphome::artwork_image::supports_screensaver_photo_crossfade;
#ifdef USE_ESP32_VARIANT_ESP32P4
static_assert(supports_screensaver_photo_crossfade("guition-esp32-p4-jc1060p470-v3"));
static_assert(supports_screensaver_photo_crossfade("guition-esp32-p4-jc4880p443-v3"));
#else
static_assert(supports_screensaver_photo_crossfade("guition-esp32-s3-4848s040"));
static_assert(!supports_screensaver_photo_crossfade("other"));
#endif

int main() {
  using namespace esphome::artwork_image;
  esphome::lvgl::LvglComponent host;
  auto *d=host.get_disp(); d->flush=normal;
  auto deliver=[&](int value,bool enabled=true,uint16_t duration_ms=1000) {
    scene.fill(value); d->full_dirty=true;
    present_screensaver_photo(&host,false,false,enabled,duration_ms);
    lv_refr_now(d);
  };
  auto step=[&](unsigned ms) { now+=ms; assert(timer); timer->tick(timer); };
  deliver(0); assert(!timer && outputs==1 && panel[3]==0);
  deliver(255); assert(timer && panel[3]==0);
  step(500); assert(panel[3]==127 && tiny_draws==1);
  present_screensaver_photo(&host,true,false,true,500);  // Keep the active one-second fade.
  // A partial overlay update with padded source rows belongs to the incoming photo.
  lv_area_t patch{1,0,2,1}; uint16_t changed[]={100,90,0,60,50,0};
  d->buf.header.stride=6; d->last=false; int count=full_transfers;
  d->flush(d,&patch,reinterpret_cast<uint8_t *>(changed)); d->last=true;
  assert(full_transfers==count);
  step(500); assert(!timer && outputs==1 && panel[1]==100 && panel[6]==50 && panel[3]==255);
  for (uint16_t duration : {500, 1000, 2000}) {
    deliver(0,false);
    deliver(255,true,duration);
    step(duration / 2); assert(timer && panel[3]==127);
    step(duration / 2 - 1); assert(timer && panel[3]<255);
    step(1); assert(!timer && panel[3]==255);
  }
  deliver(5,false); assert(!timer && panel[3]==5);
  deliver(205); step(500); uint16_t visible=panel[3];
  deliver(0); assert(timer && panel[3]==visible);
  step(500); assert(panel[3]==(visible*128/255));
  fail_blend=true; step(40); assert(!timer && panel[3]==0); fail_blend=false;
  fail_alloc=true; deliver(13); assert(!timer && panel[3]==13); fail_alloc=false;
  deliver(140); step(400); deliver(20,false); assert(!timer && panel[3]==20);
  deliver(40); host.rotation=0; step(200); assert(!timer && d->flush==normal && !outputs);
  present_screensaver_photo(&host,false,true,true,1000); assert(d->flush==normal && !clients);
  d->buf.data_size=8; deliver(14); assert(!timer && !outputs && panel[3]==14);
  reset_screensaver_photo(); assert(!outputs && !clients && d->flush==normal);
}
'''
with tempfile.TemporaryDirectory() as directory:
    source = Path(directory) / 'test.cpp'
    source.write_text(stubs + 'namespace esphome::artwork_image {\n' + support + '\n}\n' + renderer + checks)
    binary = source.with_suffix('')
    compiler = ['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror']
    subprocess.run([*compiler, '-DUSE_ESP32_VARIANT_ESP32P4', '-fsyntax-only', str(source)], check=True)
    subprocess.run([*compiler, str(source), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print('Photo crossfade timing, ownership, interruption and fallback checks passed.')
