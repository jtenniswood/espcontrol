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
    assert(core == 0);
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
  FrameBufferPair frames_;
  int width_ = 4, height_ = 2;
  int hsync_pulse_width_ = 10, hsync_back_porch_ = 10, hsync_front_porch_ = 20;
  int vsync_pulse_width_ = 10, vsync_back_porch_ = 10, vsync_front_porch_ = 10;
  uint32_t frame_isr_core_ = 0, pclk_frequency_ = 4000000;
  struct FrameSubmission { MipiRgb *display; esp_err_t result{ESP_FAIL}; };
  static void submit_frame_(void *);
  uint32_t frame_completion_timeout_ms_() const;
  void *handle_ = nullptr, *frame_done_ = nullptr;
  bool is_failed() { return failed; }
  void mark_failed(const char *) { failed = true; }
  void begin_frame();
  void end_frame();
};
'''
code += function("void MipiRgb::begin_frame() {")
code += function("void MipiRgb::submit_frame_(void *context) {")
code += function("uint32_t MipiRgb::frame_completion_timeout_ms_() const {")
code += function("void MipiRgb::end_frame() {")
code += r'''
}
int main() {
  using namespace esphome::mipi_rgb;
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
  assert(submits == 1 && waits == 1 && front == back && !driver.failed);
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
  assert(!driver.failed && submits == 4 && waits == 3 && front == back);
}
'''
with tempfile.TemporaryDirectory(prefix="rgb-frame-present-") as directory:
    temp = Path(directory)
    (temp / "test.cpp").write_text(code)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-I", str(ROOT / "components/mipi_rgb"), str(temp / "test.cpp"),
                    "-o", str(temp / "test")], check=True)
    subprocess.run([str(temp / "test")], check=True)
print("RGB presents once per refresh and never recycles a frame before completion.")
