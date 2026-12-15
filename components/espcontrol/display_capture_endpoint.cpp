#include "display_capture_endpoint.h"

#ifdef USE_WEBSERVER
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string_view>

#include <esp_heap_caps.h>

#include "esphome/components/lvgl/lvgl_esphome.h"
#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
#include "esphome/components/mipi_rgb/mipi_rgb.h"
#endif
#include "esphome/components/web_server_idf/web_server_idf.h"
#include "esphome/core/application.h"
#include "panel_identity.h"

namespace espcontrol {
namespace {
using esphome::web_server_idf::AsyncWebHandler;
using esphome::web_server_idf::AsyncWebServerRequest;

constexpr char CAPTURE_PAGE[] = "/display-test";
constexpr char CAPTURE_FRAME[] = "/display-test/frame";
constexpr char DIAGNOSTICS_INFO[] = "/api/v1/diagnostics";
constexpr char DIAGNOSTICS_LOGS[] = "/api/v1/diagnostics/logs";

// Keep a bounded history in PSRAM. Export takes a copy so a slow HTTP client
// never holds the logger lock while transmitting.
constexpr size_t LOG_ENTRIES = 64;
constexpr size_t LOG_LINE_BYTES = 512;
constexpr size_t LOG_HISTORY_BYTES = LOG_ENTRIES * LOG_LINE_BYTES;
using LogBuffer = std::unique_ptr<char, decltype(&heap_caps_free)>;
LogBuffer log_history{nullptr, heap_caps_free};
std::mutex log_mutex;
std::atomic<bool> diagnostics_enabled{false};
size_t next_log_entry = 0;
size_t log_entry_count = 0;

void copy_log_line(std::string_view message, char *output) {
  size_t length = 0;
  bool secret = false;
  while (!message.empty() && length < LOG_LINE_BYTES - 1) {
    if (message.starts_with("\033[")) {
      message.remove_prefix(2);
      const auto end = message.find_first_not_of("0123456789;");
      if (end == std::string_view::npos) break;
      const auto sequence = message.substr(0, end + 1);
      // ESPHome wraps credentials with LOG_SECRET. Redact them before removing
      // color codes, including when a line ends mid-secret.
      if (sequence == "8m") {
        if (!secret) {
          for (char character : std::string_view("[redacted]")) {
            if (length == LOG_LINE_BYTES - 1) break;
            output[length++] = character;
          }
        }
        secret = true;
      } else if (sequence == "28m") {
        secret = false;
      }
      message.remove_prefix(end + 1);
      continue;
    }
    const auto character = static_cast<unsigned char>(message.front());
    if (!secret && (character >= 0x20 || character == '\n' || character == '\t'))
      output[length++] = static_cast<char>(character);
    message.remove_prefix(1);
  }
  output[length] = '\0';
}

// All source state is read and written on the ESPHome loop.
esphome::lvgl::LvglComponent *capture_lvgl = nullptr;
// Owned by the ESPHome loop, just like the physical LVGL pointer.
struct DiagnosticGesture {
  lv_indev_t *input{};
  lv_point_t start{}, end{};
  uint32_t started{}, duration{};
  bool release_next{};
} gesture;

void read_diagnostic_touch(lv_indev_t *input, lv_indev_data_t *data) {
  if (!gesture.duration) {
    data->state = LV_INDEV_STATE_RELEASED;
    return;
  }
  const int elapsed = std::min(lv_tick_elaps(gesture.started), gesture.duration);
  const int duration = gesture.duration;
  data->point.x = gesture.start.x + (gesture.end.x - gesture.start.x) * elapsed / duration;
  data->point.y = gesture.start.y + (gesture.end.y - gesture.start.y) * elapsed / duration;
  // LVGL rotates pointer input after this callback. Undo that transform so
  // callers can use logical coordinates measured directly on a capture.
  auto *display = lv_indev_get_display(input);
  const auto [x, y] = data->point;
  switch (lv_display_get_rotation(display)) {
    case LV_DISPLAY_ROTATION_90:
      data->point = {y, lv_display_get_horizontal_resolution(display) - 1 - x};
      break;
    case LV_DISPLAY_ROTATION_180:
      data->point = {lv_display_get_horizontal_resolution(display) - 1 - x,
                     lv_display_get_vertical_resolution(display) - 1 - y};
      break;
    case LV_DISPLAY_ROTATION_270:
      data->point = {lv_display_get_vertical_resolution(display) - 1 - y, x};
      break;
    default: break;
  }
  data->state = gesture.release_next ? LV_INDEV_STATE_RELEASED : LV_INDEV_STATE_PRESSED;
  if (gesture.release_next) {
    gesture.duration = 0;
    lv_timer_pause(lv_indev_get_read_timer(input));
  } else if (elapsed == duration) {
    gesture.release_next = true;
    data->continue_reading = true;
  }
}

#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
esphome::mipi_rgb::MipiRgb *capture_display = nullptr;
unsigned presented_rotation = 0;

void remember_presented_rotation(lv_event_t *) {
  if (!capture_lvgl->is_paused())
    presented_rotation = static_cast<unsigned>(capture_lvgl->get_rotation());
}

void track_presented_rotation(bool enabled) {
  if (!capture_lvgl) return;
  auto *display = capture_lvgl->get_disp();
  lv_display_remove_event_cb_with_user_data(display, remember_presented_rotation, nullptr);
  if (enabled) {
    presented_rotation = static_cast<unsigned>(capture_lvgl->get_rotation());
    lv_display_add_event_cb(display, remember_presented_rotation, LV_EVENT_REFR_READY, nullptr);
  }
}
#endif

struct FrameSnapshot {
  std::mutex mutex;
  std::condition_variable ready;
  bool done{false};
  bool cancelled{false};
  int width{0};
  int height{0};
  unsigned rotation{0};
  size_t size{0};
  std::unique_ptr<uint8_t, decltype(&heap_caps_free)> pixels{nullptr, heap_caps_free};
};

#ifndef ESPCONTROL_S3_SCREEN_CAPTURE
struct FlushCapture {
  FrameSnapshot &frame;
  int rows_copied{0};
};

void capture_flush(lv_event_t *event) {
  auto &capture = *static_cast<FlushCapture *>(lv_event_get_user_data(event));
  auto &frame = capture.frame;
  auto *display = static_cast<lv_display_t *>(lv_event_get_target(event));
  const auto &area = *static_cast<const lv_area_t *>(lv_event_get_param(event));
  const auto *buffer = lv_display_get_buf_active(display);
  const size_t row_bytes = static_cast<size_t>(frame.width) * sizeof(uint16_t);
  if (!buffer || area.x1 != 0 || area.x2 != frame.width - 1 || area.y1 != capture.rows_copied ||
      area.y2 < area.y1 || area.y2 >= frame.height || buffer->header.stride < row_bytes)
    return;
  const auto rows = static_cast<size_t>(area.y2 - area.y1 + 1);
  if ((rows - 1) * buffer->header.stride + row_bytes > buffer->data_size) return;

  const bool swapped = lv_display_get_color_format(display) == LV_COLOR_FORMAT_RGB565_SWAPPED;
  auto *destination = frame.pixels.get() + area.y1 * row_bytes;
  for (size_t y = 0; y < rows; ++y, destination += row_bytes) {
    const auto *source = buffer->data + y * buffer->header.stride;
    if (swapped) {
      std::memcpy(destination, source, row_bytes);
    } else {
      // ESPHome's P4 draw buffers use little-endian RGB565. Keep the frame
      // endpoint's existing big-endian format for browser and CLI clients.
      for (size_t x = 0; x < row_bytes; x += 2) {
        destination[x] = source[x + 1];
        destination[x + 1] = source[x];
      }
    }
  }
  capture.rows_copied = area.y2 + 1;
}
#endif

void copy_frame(FrameSnapshot &frame) {
  if (!diagnostics_enabled.load(std::memory_order_acquire) || !capture_lvgl || capture_lvgl->is_paused()) return;
#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
  if (!capture_display) return;
  frame.width = capture_display->get_width_internal();
  frame.height = capture_display->get_height_internal();
  frame.rotation = presented_rotation;
#else
  auto *display = capture_lvgl->get_disp();
  const auto format = lv_display_get_color_format(display);
  if (format != LV_COLOR_FORMAT_RGB565 && format != LV_COLOR_FORMAT_RGB565_SWAPPED) return;
  frame.width = lv_display_get_horizontal_resolution(display);
  frame.height = lv_display_get_vertical_resolution(display);
#endif
  frame.size = static_cast<size_t>(frame.width) * frame.height * sizeof(uint16_t);
  frame.pixels.reset(static_cast<uint8_t *>(heap_caps_malloc(frame.size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
  if (!frame.pixels) return;
#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
  if (!capture_display->copy_presented_frame(frame.pixels.get(), frame.size))
    frame.pixels.reset();
#else
  // Collect the actual LVGL output for one full refresh before the driver's
  // physical rotation. No DSI driver override or persistent frame buffer is
  // needed, and the active screen, modals and top layer compose as usual.
  FlushCapture capture{frame};
  if (lv_display_add_event_cb(display, capture_flush, LV_EVENT_FLUSH_START, &capture)) {
    lv_obj_invalidate(lv_display_get_screen_active(display));
    lv_refr_now(display);
    lv_display_remove_event_cb_with_user_data(display, capture_flush, &capture);
  }
  if (capture.rows_copied != frame.height) frame.pixels.reset();
#endif
}

void send_unavailable(httpd_req_t *request, const char *message) {
  httpd_resp_set_status(request, "503 Service Unavailable");
  httpd_resp_set_type(request, "text/plain");
  httpd_resp_send(request, message, HTTPD_RESP_USE_STRLEN);
}

void send_device_logs(httpd_req_t *request) {
  LogBuffer snapshot{static_cast<char *>(heap_caps_malloc(LOG_HISTORY_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)),
                     heap_caps_free};
  if (!snapshot) {
    send_unavailable(request, "Not enough memory to export device logs. Try again shortly.");
    return;
  }
  size_t length = 0;
  {
    std::lock_guard<std::mutex> lock(log_mutex);
    const size_t first = (next_log_entry + LOG_ENTRIES - log_entry_count) % LOG_ENTRIES;
    for (size_t i = 0; i < log_entry_count; i++) {
      const char *entry = log_history.get() + ((first + i) % LOG_ENTRIES) * LOG_LINE_BYTES;
      const size_t size = std::strlen(entry);
      std::memcpy(snapshot.get() + length, entry, size);
      length += size;
      snapshot.get()[length++] = '\n';
    }
  }
  if (length == 0) {
    send_unavailable(request, "No device logs are available yet.");
    return;
  }
  httpd_resp_set_type(request, "text/plain; charset=utf-8");
  httpd_resp_set_hdr(request, "Content-Disposition", "attachment; filename=\"espcontrol-device-logs.txt\"");
  httpd_resp_send(request, snapshot.get(), length);
}

class DisplayCaptureHandler final : public AsyncWebHandler {
 public:
  bool canHandle(AsyncWebServerRequest *request) const override {
    if (request->method() != HTTP_GET) return false;
    char path[AsyncWebServerRequest::URL_BUF_SIZE];
    const auto url = request->url_to(path);
    return url == CAPTURE_PAGE || url == CAPTURE_FRAME || url == DIAGNOSTICS_INFO || url == DIAGNOSTICS_LOGS;
  }

  void handleRequest(AsyncWebServerRequest *request) override {
    httpd_req_t *raw = *request;
    httpd_resp_set_hdr(raw, "Cache-Control", "no-store");
#ifdef USE_WEBSERVER_AUTH
    if (panel_identity == nullptr || !panel_identity->ready()) {
      send_unavailable(raw, "The panel is starting. Try again shortly.");
      return;
    }
    if (!request->authenticate(panel_identity->username(), panel_identity->password())) {
      request->requestAuthentication();
      return;
    }
#endif

    char path[AsyncWebServerRequest::URL_BUF_SIZE];
    const auto url = request->url_to(path);
    if (url == CAPTURE_PAGE) {
      request->redirect("/#diagnostics");
      return;
    }
    if (url == DIAGNOSTICS_INFO) {
      request->send(200, "application/json", diagnostics_enabled.load(std::memory_order_acquire)
          ? "{\"screen_capture\":true,\"log_export\":true,\"enabled\":true}"
          : "{\"screen_capture\":true,\"log_export\":true,\"enabled\":false}");
      return;
    }
    if (!diagnostics_enabled.load(std::memory_order_acquire)) {
      httpd_resp_set_status(raw, "409 Conflict");
      httpd_resp_set_type(raw, "text/plain");
      httpd_resp_send(raw, "Enable Diagnostics in the System tab first.", HTTPD_RESP_USE_STRLEN);
      return;
    }
    if (url == DIAGNOSTICS_LOGS) {
      send_device_logs(raw);
      return;
    }

    // Copy on the same loop that presents frames so drawing cannot reuse the
    // front buffer while it is being read. Send the PSRAM copy on the HTTP task.
    auto frame = std::make_shared<FrameSnapshot>();
    esphome::App.scheduler.set_timeout(nullptr, static_cast<const char *>(nullptr), 0, [frame]() {
      std::unique_lock<std::mutex> lock(frame->mutex);
      if (frame->cancelled) return;
      copy_frame(*frame);
      frame->done = true;
      lock.unlock();
      frame->ready.notify_one();
    });
    std::unique_lock<std::mutex> lock(frame->mutex);
    if (!frame->ready.wait_for(lock, std::chrono::seconds(2), [&]() { return frame->done; })) {
      frame->cancelled = true;
      lock.unlock();
      send_unavailable(raw, "The panel is busy. Try capturing again.");
      return;
    }
    lock.unlock();
    if (!frame->pixels) {
      send_unavailable(raw, "The panel could not capture a frame. Wake it and try again.");
      return;
    }

    char geometry[32];
    std::snprintf(geometry, sizeof(geometry), "%d,%d,%u", frame->width, frame->height, frame->rotation);
    httpd_resp_set_hdr(raw, "X-Frame-Geometry", geometry);
    httpd_resp_set_type(raw, "application/octet-stream");
    httpd_resp_send(raw, reinterpret_cast<const char *>(frame->pixels.get()), frame->size);
  }
};
}  // namespace

void record_diagnostic_log(const char *message) {
  if (!diagnostics_enabled.load(std::memory_order_acquire)) return;
  std::lock_guard<std::mutex> lock(log_mutex);
  if (!diagnostics_enabled.load(std::memory_order_relaxed)) return;
  if (!log_history)
    log_history.reset(static_cast<char *>(heap_caps_malloc(LOG_HISTORY_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
  if (!log_history) return;
  copy_log_line(message, log_history.get() + next_log_entry * LOG_LINE_BYTES);
  next_log_entry = (next_log_entry + 1) % LOG_ENTRIES;
  if (log_entry_count < LOG_ENTRIES) ++log_entry_count;
}

const char *emulate_touch(int x, int y, int end_x, int end_y, int duration_ms) {
  if (!diagnostics_enabled.load()) return "disabled";
  if (!capture_lvgl || capture_lvgl->is_paused()) return "not_ready";
  if (gesture.duration) return "busy";
  auto *display = capture_lvgl->get_disp();
  if (lv_display_get_screen_prev(display)) return "not_ready";
  const auto width = lv_display_get_horizontal_resolution(display);
  const auto height = lv_display_get_vertical_resolution(display);
  if (x < 0 || x >= width || end_x < 0 || end_x >= width ||
      y < 0 || y >= height || end_y < 0 || end_y >= height ||
      duration_ms < 1 || duration_ms > 5000) return "invalid";
  if (!gesture.input) {
    gesture.input = lv_indev_create();
    if (!gesture.input) return "not_ready";
    lv_indev_set_type(gesture.input, LV_INDEV_TYPE_POINTER);
    // Match the touchscreen settings used by the panel profiles.
    lv_indev_set_long_press_time(gesture.input, 3000);
    lv_indev_set_long_press_repeat_time(gesture.input, 100);
    lv_indev_set_display(gesture.input, display);
    lv_indev_set_read_cb(gesture.input, read_diagnostic_touch);
  }
  gesture.start = {x, y};
  gesture.end = {end_x, end_y};
  gesture.release_next = false;
  gesture.started = lv_tick_get();
  gesture.duration = duration_ms;
  lv_timer_resume(lv_indev_get_read_timer(gesture.input));
  lv_indev_read(gesture.input);
  return "accepted";
}

void set_diagnostics_enabled(bool enabled) {
  diagnostics_enabled.store(enabled, std::memory_order_release);
#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
  track_presented_rotation(enabled);
#endif
  if (!enabled) {
    if (gesture.input) {
      lv_indev_reset(gesture.input, nullptr);
      lv_indev_delete(gesture.input);
      gesture = {};
    }
    std::lock_guard<std::mutex> lock(log_mutex);
    log_history.reset();
    log_entry_count = 0;
    next_log_entry = 0;
  }
}

void configure_display_capture(esphome::display::Display *display, esphome::lvgl::LvglComponent *lvgl) {
  if (lvgl->get_disp() == nullptr || lvgl->is_failed()) return;
  capture_lvgl = lvgl;
#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
  capture_display = static_cast<esphome::mipi_rgb::MipiRgb *>(display);
  track_presented_rotation(diagnostics_enabled.load(std::memory_order_acquire));
#else
  (void) display;
#endif
}

void register_display_capture_endpoint(esphome::web_server_idf::AsyncWebServer &server) {
  static DisplayCaptureHandler handler;
  static bool registered = false;
  if (registered) return;
  server.addHandler(&handler);
  registered = true;
}
}  // namespace espcontrol
#endif
