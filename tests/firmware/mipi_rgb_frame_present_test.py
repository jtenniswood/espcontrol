"""Check the RGB driver presents once and waits before recycling its front buffer."""
import os
from pathlib import Path
import subprocess
import tempfile
ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / "components/mipi_rgb/mipi_rgb.cpp").read_text()
def function(signature):
    start = source.index(signature)
    return source[start:source.index("\n}", start) + 2]
code = r'''
#include <array>
#include <cassert>
#include "frame_buffer_pair.h"
#include "rgb_photo_blend.h"
#include <cstdlib>
#define ESP_LOGD(...) static_cast<void>(0)
#define ESP_LOGI(...)
#define ESP_LOGW(...)
using std::size_t;
constexpr int MALLOC_CAP_SPIRAM = 1, MALLOC_CAP_8BIT = 2;
uint32_t now = 0;
size_t heap_free = 1u << 20;
size_t heap_caps_get_free_size(int) { return heap_free; }
constexpr size_t test_chunk_pixels = 3;
int allocations_left = 100, allocations_live = 0;
void *large_allocation = nullptr;
void *heap_caps_malloc(size_t size, int) {
  const bool large = size > test_chunk_pixels * sizeof(uint16_t);
  if (allocations_left-- <= 0 || (large && large_allocation)) return nullptr;
  auto *block = std::malloc(size);
  assert(block);
  if (large) large_allocation = block;
  ++allocations_live;
  return block;
}
void *heap_caps_calloc(size_t count, size_t size, int) {
  if (allocations_left-- <= 0) return nullptr;
  auto *block = std::calloc(count, size);
  assert(block);
  ++allocations_live;
  return block;
}
void heap_caps_free(void *p) {
  if (!p) return;
  if (p == large_allocation) large_allocation = nullptr;
  --allocations_live;
  std::free(p);
}
uint32_t millis() { return now; }
#define LOG_STR(s) s
using esp_err_t = int;
constexpr int ESP_OK = 0, ESP_FAIL = -1, pdTRUE = 1;
#define pdMS_TO_TICKS(n) (n)
int submits = 0, waits = 0, result = ESP_OK, ipc_result = ESP_OK;
uint32_t core = 1, wait_core = 1, last_timeout = 0;
bool complete = true, old_signal = true;
uint32_t xPortGetCoreID() { return core; }
int esp_ipc_call_blocking(uint32_t target, void (*callback)(void *), void *context) {
  assert(target == 0 && core == 1);
  if (ipc_result != ESP_OK) return ipc_result;
  core = target;
  callback(context);
  core = 1;
  return ESP_OK;
}
const uint16_t *submitted = nullptr;
int esp_lcd_panel_draw_bitmap(void *, int, int, int, int, const void *pixels) {
  assert(core == 0);
  ++submits; submitted = static_cast<const uint16_t *>(pixels); return result;
}
int xSemaphoreTake(void *, uint32_t timeout) {
  if (!timeout) {
    if (core != 0) return complete;
    const bool signalled = old_signal;
    old_signal = false;
    return signalled;
  }
  assert(core == wait_core && !old_signal && submitted && submits > 0);
  last_timeout = timeout;
  ++waits;
  return complete;
}
namespace esphome::mipi_rgb {
struct MipiRgb {
  bool double_buffered_ = true, frame_active_ = false, failed = false;
  FrameBufferPair frames_, photo_target_;
  bool clock_frame_ = false, frame_pending_ = false;
  uint32_t frame_phase_started_ = 0;
  bool prepare_clock_frame();
  bool frame_ready();
  void finish_frame_(bool);
  static constexpr size_t PHOTO_CHUNK_PIXELS = test_chunk_pixels;
  size_t photo_chunk_count_() const { return (width_ * height_ + PHOTO_CHUNK_PIXELS - 1) / PHOTO_CHUNK_PIXELS; }
  uint16_t **photo_from_{};
  uint16_t *photo_to_{};
  uint16_t pending_photo_duration_ms_{}, photo_duration_ms_{};
  bool still_photo_visible_{};
  uint32_t photo_started_{}, photo_last_present_{}, photo_max_gap_{}, photo_frames_{};
  struct { void start() {} void stop() {} } photo_loop_;
  void present_frame_(bool = false);
  void screensaver_photo_ready(bool, bool, bool, uint16_t duration_ms = 1000);
  void reset_screensaver_photo();
  bool allocate_photo_snapshots_();
  void start_photo_fade_();
  void draw_photo_fade_();
  void release_photo_fade_();
  int width_ = 4, height_ = 2;
  int hsync_pulse_width_ = 10, hsync_back_porch_ = 10, hsync_front_porch_ = 20;
  int vsync_pulse_width_ = 10, vsync_back_porch_ = 10, vsync_front_porch_ = 10;
  uint32_t frame_isr_core_ = 0, pclk_frequency_ = 4000000;
  struct FrameSubmission { MipiRgb *display; const uint16_t *pixels; esp_err_t result{ESP_FAIL}; };
  static void submit_frame_(void *);
  uint32_t frame_completion_timeout_ms_() const;
  void *handle_ = nullptr, *frame_done_ = nullptr;
  bool is_failed() { return failed; }
  void mark_failed(const char *) { failed = true; }
  void begin_frame();
  void end_frame(bool = false);
  void loop();
};
'''
code += function("bool MipiRgb::prepare_clock_frame() {")
code += function("bool MipiRgb::frame_ready() {")
code += function("void MipiRgb::finish_frame_(bool block) {")
code += function("void MipiRgb::begin_frame() {")
code += function("void MipiRgb::submit_frame_(void *context) {")
code += function("uint32_t MipiRgb::frame_completion_timeout_ms_() const {")
code += function("void MipiRgb::end_frame(bool defer_wait) {")
code += "\n#define USE_MIPI_RGB_DOUBLE_BUFFER\n" + function("void MipiRgb::loop() {")
code += function("bool MipiRgb::allocate_photo_snapshots_() {")
for signature in ("present_frame_(bool defer_wait)", "screensaver_photo_ready(bool cached, bool animated, bool crossfade, uint16_t duration_ms)",
                  "start_photo_fade_()", "draw_photo_fade_()", "release_photo_fade_()", "reset_screensaver_photo()"):
    code += function("void MipiRgb::" + signature + " {")
code += r'''
}
static void check_rotated_strips() {
  using namespace esphome::mipi_rgb;
  constexpr int panel_width = 7, panel_height = 5;
  constexpr int x = 1, y = 2, width = 3, height = 2;
  constexpr int source_x = 1, source_y = 1, pad = 2;
  constexpr int stride = source_x + width + pad;
  const std::array<uint16_t, width * height> values = {10, 20, 30, 40, 50, 60};
  std::array<uint8_t, 1 + stride * (source_y + height) * sizeof(uint16_t)> storage{};
  auto *pixels = storage.data() + 1; // Exercise unaligned, padded source rows.
  for (int row = 0; row < height; ++row)
    std::memcpy(pixels + ((source_y + row) * stride + source_x) * sizeof(uint16_t),
                values.data() + row * width, width * sizeof(uint16_t));

  for (auto rotation : {FrameRotation::NONE, FrameRotation::RIGHT, FrameRotation::HALF, FrameRotation::LEFT}) {
    std::array<uint16_t, panel_width * panel_height> front{}, back{}, expected{};
    for (int row = 0; row < height; ++row) {
      for (int column = 0; column < width; ++column) {
        const int sx = x + column, sy = y + row;
        int dx = sx, dy = sy;
        switch (rotation) {
          case FrameRotation::RIGHT: dx = panel_width - 1 - sy; dy = sx; break;
          case FrameRotation::HALF: dx = panel_width - 1 - sx; dy = panel_height - 1 - sy; break;
          case FrameRotation::LEFT: dx = sy; dy = panel_height - 1 - sx; break;
          case FrameRotation::NONE: break;
        }
        expected[dy * panel_width + dx] = values[row * width + column];
      }
    }
    FrameBufferPair frames;
    frames.reset(front.data(), back.data(), panel_width, panel_height);
    assert(frames.write(x, y, width, height, pixels, source_x, source_y, pad, rotation));
    assert(front != expected && back == expected);
    assert(frames.prepare_present() == back.data());
    frames.complete();
    assert(back == expected && front != expected);
  }

  std::array<uint16_t, panel_width * panel_height> front{}, back{};
  FrameBufferPair frames;
  frames.reset(front.data(), back.data(), panel_width, panel_height);
  assert(!frames.write(4, y, width, height, pixels, source_x, source_y, pad, FrameRotation::RIGHT));
  assert(!frames.dirty());
}

static void check_partial_frames() {
  using namespace esphome::mipi_rgb;
  constexpr int w = 16, h = 12;
  std::array<uint16_t, w*h> a{}, b{}, expected{};
  FrameBufferPair frames;
  frames.reset(a.data(), b.data(), w, h);
  uint32_t seed = 42;
  auto next = [&]() { seed = seed * 1664525 + 1013904223; return seed >> 8; };
  for (int frame = 1; frame <= 300; ++frame) {
    const auto before = expected;
    for (int part = 0; part < 4; ++part) {
      const bool scrolling = frame % 8 < 4;
      const int x = scrolling ? 2 : next() % w;
      const int y = scrolling ? (3 - part) * 3 : next() % h;
      const int width = scrolling ? w - 4 : 1 + next() % (w - x);
      const int height = scrolling ? 3 : 1 + next() % (h - y);
      std::array<uint16_t, w*h> pixels;
      pixels.fill(frame * 4 + part);
      assert(frames.write(x,y,width,height,reinterpret_cast<uint8_t*>(pixels.data()),0,0,0));
      for (int row = y; row < y + height; ++row)
        std::fill_n(expected.data() + row * w + x, width, pixels[0]);
    }
    const auto *pending = frames.prepare_present();
    assert(std::equal(before.begin(), before.end(), frames.front()));
    assert(std::equal(expected.begin(), expected.end(), pending));
    frames.complete();
    assert(frames.front() == pending);
  }
}

static void check_blend_colors() {
  using namespace esphome::mipi_rgb;
  // Cross two block boundaries with independent red, green and blue changes.
  std::array<uint16_t, 257> from{}, to{}, out{};
  for (size_t i = 0; i < from.size(); ++i) {
    from[i] = __builtin_bswap16(static_cast<uint16_t>(i * 5189 + 54773));
    to[i] = __builtin_bswap16(static_cast<uint16_t>(i * 3121 + 12345));
  }
  for (unsigned weight = 0; weight <= 32; ++weight) {
    blend_photo_frame(from.data(), to.data(), out.data(), out.size(), weight);
    for (size_t i = 0; i < out.size(); ++i) {
      const auto a = __builtin_bswap16(from[i]), b = __builtin_bswap16(to[i]);
      auto component = [&](unsigned shift, unsigned mask) {
        return ((((a >> shift) & mask) * (32 - weight) + ((b >> shift) & mask) * weight) / 32) << shift;
      };
      const uint16_t expected = component(11, 31) | component(5, 63) | component(0, 31);
      assert(__builtin_bswap16(out[i]) == expected);
    }
  }
}

static void check_photo_fade(uint16_t duration_ms) {
  now = 0;
  heap_free = 1u << 20;
  allocations_left = 100;
  using namespace esphome::mipi_rgb;
  MipiRgb driver;
  std::array<uint16_t, 8> front{}, back{}, white;
  white.fill(0xffff);
  driver.frames_.reset(front.data(),back.data(),4,2);
  driver.screensaver_photo_ready(false, false, true); assert(!driver.pending_photo_duration_ms_);
  driver.screensaver_photo_ready(true, false, true); assert(!driver.pending_photo_duration_ms_);
  driver.screensaver_photo_ready(false, false, false); assert(!driver.pending_photo_duration_ms_);
  driver.screensaver_photo_ready(false, false, true, duration_ms); assert(driver.pending_photo_duration_ms_ == duration_ms);
  driver.begin_frame();
  driver.frames_.write(0,0,4,2,reinterpret_cast<const uint8_t *>(white.data()),0,0,0);
  driver.end_frame(); assert(driver.photo_to_ && driver.frames_.front()[0] == 0);
  driver.screensaver_photo_ready(true, false, true, 500); // A cached delivery cannot retime this fade.
  now = duration_ms / 2; driver.draw_photo_fade_();
  // Only one full-sized allocation is available. Verify each block blends,
  // including the shorter final block.
  for (size_t i = 0; i < white.size(); ++i)
    assert(driver.frames_.front()[i] == __builtin_bswap16(0x7bef));
  uint16_t red = __builtin_bswap16(0xf800);
  driver.begin_frame();
  driver.photo_target_.write(2,0,1,1,reinterpret_cast<const uint8_t *>(&red),0,0,0);
  driver.end_frame();
  now = duration_ms; driver.draw_photo_fade_();
  assert(!driver.photo_to_ && driver.frames_.front()[2] == red && driver.frames_.front()[1] == 0xffff);
  driver.screensaver_photo_ready(false, false, true);
  driver.begin_frame();
  driver.frames_.write(0,0,1,1,reinterpret_cast<const uint8_t *>(&red),0,0,0);
  driver.end_frame(); assert(driver.photo_to_);
  now += 400; driver.draw_photo_fade_();
  const uint16_t visible = driver.frames_.front()[0];
  driver.screensaver_photo_ready(false, false, true);
  driver.begin_frame();
  driver.photo_target_.write(0,0,1,1,reinterpret_cast<const uint8_t *>(white.data()),0,0,0);
  driver.end_frame(); assert(driver.photo_from_[0][0] == visible);
  driver.reset_screensaver_photo(); assert(!driver.photo_to_ && driver.frames_.front()[0] == 0xffff);
  driver.screensaver_photo_ready(false, false, true);
  driver.screensaver_photo_ready(false, false, true);
  heap_free = 0;
  driver.begin_frame();
  driver.frames_.write(0,0,1,1,reinterpret_cast<const uint8_t *>(&red),0,0,0);
  driver.end_frame(); assert(!driver.photo_to_ && driver.frames_.front()[0] == red);
  assert(allocations_live == 0);

  heap_free = 1u << 20;
  allocations_left = 3;  // Destination, block table and first source block.
  driver.screensaver_photo_ready(false, false, true);
  driver.begin_frame();
  driver.frames_.write(0,0,4,2,reinterpret_cast<const uint8_t *>(white.data()),0,0,0);
  driver.end_frame();
  assert(!driver.photo_to_ && !driver.photo_from_ && allocations_live == 0);
  assert(driver.frames_.front()[0] == 0xffff);
}

static void check_clock_frame() {
  using namespace esphome::mipi_rgb;
  MipiRgb driver;
  core = wait_core = 1;
  ipc_result = ESP_OK;
  std::array<uint16_t, 8> front, back;
  front.fill(1);
  back.fill(2);
  driver.frames_.reset(front.data(), back.data(), 4, 2);
  driver.double_buffered_ = false;
  assert(!driver.prepare_clock_frame());
  driver.double_buffered_ = true;
  // A wake can arrive between clearing the background and drawing labels.
  // An ordinary partial update must preserve all other dashboard pixels.
  const uint16_t pixel = 7;
  assert(driver.prepare_clock_frame());
  assert(std::all_of(back.begin(), back.end(), [](uint16_t v) { return v == 0; }));
  assert(!driver.frames_.dirty());
  driver.clock_frame_ = false;
  driver.begin_frame();
  assert(driver.frames_.write(1, 1, 1, 1, reinterpret_cast<const uint8_t *>(&pixel), 0, 0, 0));
  driver.end_frame();
  for (size_t i = 0; i < back.size(); ++i) assert(back[i] == (i == 5 ? 7 : 1));
  driver.frames_.reset(front.data(), back.data(), 4, 2);
  const auto prior_waits = waits;
  complete = false;
  assert(driver.prepare_clock_frame());
  driver.begin_frame();
  assert(driver.frames_.write(1, 1, 1, 1, reinterpret_cast<const uint8_t *>(&pixel), 0, 0, 0));
  driver.begin_frame();
  driver.end_frame();
  assert(waits == prior_waits && submitted == back.data() && !driver.frame_ready());
  assert(driver.frames_.front() == front.data() && !driver.prepare_clock_frame());
  for (size_t i = 0; i < back.size(); ++i) assert(back[i] == (i == 5 ? 7 : 0));
  complete = true;
  assert(driver.frame_ready() && driver.frames_.front() == back.data() && waits == prior_waits);

  // Even when a wake cancels the script, wait before reusing either LCD buffer.
  assert(driver.prepare_clock_frame());
  driver.begin_frame();
  driver.end_frame();
  assert(driver.frame_pending_);
  driver.begin_frame();
  assert(driver.frame_ready() && waits == prior_waits + 1 && driver.frames_.front() == front.data());
  driver.end_frame();

  // A missing interrupt must not allow a pending frame to be recycled.
  complete = false;
  now = UINT32_MAX - 3;
  assert(driver.prepare_clock_frame());
  driver.begin_frame();
  driver.end_frame();
  now += driver.frame_completion_timeout_ms_();
  assert(driver.frame_ready() && driver.failed && driver.frames_.front() == front.data());
}

static void check_drag_frames() {
  using namespace esphome::mipi_rgb;
  MipiRgb driver;
  std::array<uint16_t, 8> front{}, back{};
  driver.frames_.reset(front.data(), back.data(), 4, 2);
  core = wait_core = 1;
  const auto prior_waits = waits;
  const uint16_t pixel = 42;
  auto drag = [&] {
    driver.begin_frame();
    assert(driver.frames_.write(1, 0, 1, 1, reinterpret_cast<const uint8_t *>(&pixel), 0, 0, 0));
    driver.end_frame(true);
  };
  complete = false;
  drag();
  driver.loop();
  assert(driver.frame_pending_ && driver.frames_.front() == front.data() && waits == prior_waits);
  complete = true;
  driver.loop();
  assert(!driver.frame_pending_ && driver.frames_.front() == back.data() && waits == prior_waits);
  assert(driver.frames_.front()[1] == pixel);

  // A second drag frame arrives before loop() observes the interrupt.
  drag();
  assert(driver.frame_pending_);
  driver.begin_frame();
  assert(!driver.frame_pending_ && driver.frames_.front() == front.data() && waits == prior_waits + 1);
  driver.end_frame();
}

int main() {
  using namespace esphome::mipi_rgb;
  check_rotated_strips();
  check_partial_frames();
  check_blend_colors();
  std::array<uint16_t, 8> front{}, back{};
  std::array<uint16_t, 4> strip{1, 2, 3, 4};
  MipiRgb driver;
  driver.width_ = 1024; driver.height_ = 600;
  assert(driver.frame_completion_timeout_ms_() == 356);
  driver.width_ = 4; driver.height_ = 2;
  driver.frames_.reset(front.data(), back.data(), 4, 2);
  driver.begin_frame();
  driver.frames_.write(0, 0, 4, 1, reinterpret_cast<const uint8_t *>(strip.data()), 0, 0, 0);
  driver.begin_frame(); // Multiple render-start events must not discard earlier strips.
  driver.frames_.write(0, 1, 4, 1, reinterpret_cast<const uint8_t *>(strip.data()), 0, 0, 0);
  assert(submits == 0 && front[0] == 0);
  driver.end_frame();
  assert(submits == 1 && waits == 1 && submitted == back.data() && back[4] == 1 && !driver.failed);
  assert(last_timeout == driver.frame_completion_timeout_ms_());
  driver.end_frame();
  driver.begin_frame(); driver.end_frame();
  assert(submits == 1); // Empty refreshes do not present or wait.
  const uint16_t *scanned = submitted;
  // Failed submission must not recycle/mirror the buffer.
  driver.begin_frame();
  strip[0] = 99;
  driver.frames_.write(0, 0, 4, 1, reinterpret_cast<const uint8_t *>(strip.data()), 0, 0, 0);
  result = -1;
  driver.end_frame();
  assert(driver.failed && scanned[0] == 1 && waits == 1);
  driver.failed = false; result = ESP_OK; complete = false;
  driver.begin_frame(); driver.end_frame();
  assert(driver.failed && scanned[0] == 1 && waits == 2);
  // A failed cross-core submission must not wait for a stale notification.
  driver.failed = false; ipc_result = ESP_FAIL; old_signal = true;
  driver.begin_frame(); driver.end_frame();
  assert(driver.failed && submits == 3 && waits == 2 && old_signal);
  // The opt-out/single-buffer path does not begin a buffered refresh.
  driver.failed = false; driver.double_buffered_ = false;
  driver.begin_frame(); driver.end_frame();
  assert(!driver.frame_active_ && submits == 3);
  // A task already on the interrupt core submits directly.
  driver.double_buffered_ = true; core = wait_core = 0; complete = true;
  driver.begin_frame(); driver.end_frame();
  assert(!driver.failed && submits == 4 && waits == 3 && submitted[0] == 99 && submitted[4] == 1);
  for (uint16_t duration : {500, 1000, 2000}) check_photo_fade(duration);
  check_clock_frame();
  check_drag_frames();
}
'''
with tempfile.TemporaryDirectory(prefix="rgb-frame-present-") as directory:
    temp = Path(directory)
    (temp / "test.cpp").write_text(code)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-I", str(ROOT / "components/mipi_rgb"), str(temp / "test.cpp"),
                    "-o", str(temp / "test")], check=True)
    subprocess.run([str(temp / "test")], check=True)
print("RGB stages rotated strips and presents once without recycling before completion.")
