#include "display_capture_endpoint.h"

#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string_view>

#include <esp_heap_caps.h>

#include "esphome/components/lvgl/lvgl_esphome.h"
#include "esphome/components/mipi_rgb/mipi_rgb.h"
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
struct CaptureSource {
  esphome::mipi_rgb::MipiRgb *display{nullptr};
  esphome::lvgl::LvglComponent *lvgl{nullptr};
  unsigned presented_rotation{0};
};

CaptureSource source;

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

void copy_frame(FrameSnapshot &frame) {
  if (!source.display || source.lvgl->is_paused()) return;
  frame.width = source.display->get_width_internal();
  frame.height = source.display->get_height_internal();
  frame.rotation = source.presented_rotation;
  frame.size = static_cast<size_t>(frame.width) * frame.height * sizeof(uint16_t);
  frame.pixels.reset(static_cast<uint8_t *>(heap_caps_malloc(frame.size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
  if (frame.pixels && !source.display->copy_presented_frame(frame.pixels.get(), frame.size))
    frame.pixels.reset();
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
      request->send(200, "application/json", "{\"screen_capture\":true,\"log_export\":true}");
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
  std::lock_guard<std::mutex> lock(log_mutex);
  if (!log_history)
    log_history.reset(static_cast<char *>(heap_caps_malloc(LOG_HISTORY_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
  if (!log_history) return;
  copy_log_line(message, log_history.get() + next_log_entry * LOG_LINE_BYTES);
  next_log_entry = (next_log_entry + 1) % LOG_ENTRIES;
  if (log_entry_count < LOG_ENTRIES) ++log_entry_count;
}

void configure_display_capture(esphome::mipi_rgb::MipiRgb *display, esphome::lvgl::LvglComponent *lvgl) {
  if (lvgl->get_disp() == nullptr || lvgl->is_failed()) return;
  source = {display, lvgl, static_cast<unsigned>(lvgl->get_rotation())};

  // ESPHome registers its frame-presenting callback during LVGL setup. This
  // boot-time callback follows it and records the rotation applied to the frame.
  lv_display_add_event_cb(lvgl->get_disp(), [](lv_event_t *) {
    if (!source.lvgl->is_paused())
      source.presented_rotation = static_cast<unsigned>(source.lvgl->get_rotation());
  }, LV_EVENT_REFR_READY, nullptr);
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
