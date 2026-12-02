#include "display_capture_endpoint.h"

#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <memory>
#include <mutex>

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
constexpr char CAPTURE_HTML[] = R"HTML(<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>EspControl screen capture</title>
<style>
  :root { color-scheme: light dark; font: 16px system-ui, sans-serif; }
  main { max-width: 34rem; margin: 2rem auto; padding: 0 1rem; }
  button { font: inherit; padding: .5rem .75rem; margin-right: .75rem; }
  canvas { display: block; max-width: 100%; height: auto; }
  canvas[hidden] { display: none; }
</style>
<main>
  <h1>EspControl screen capture</h1>
  <p>Wake the panel and open the page or modal you want to capture.</p>
  <button id="capture" type="button">Capture current frame</button>
  <a id="download" download="espcontrol-screen.png" hidden>Download capture</a>
  <p id="status" role="status"></p>
  <canvas id="preview" aria-label="Captured panel screen" hidden></canvas>
</main>
<script>
  const capture = document.getElementById('capture');
  const download = document.getElementById('download');
  const status = document.getElementById('status');
  const canvas = document.getElementById('preview');

  capture.addEventListener('click', async () => {
    capture.disabled = true;
    download.hidden = true;
    canvas.hidden = true;
    if (download.hasAttribute('href')) {
      URL.revokeObjectURL(download.href);
      download.removeAttribute('href');
    }
    status.textContent = 'Capturing…';
    try {
      const response = await fetch('/display-test/frame', { cache: 'no-store' });
      if (!response.ok) throw new Error(await response.text());
      const [width, height, rotation] = (response.headers.get('X-Frame-Geometry') || '').split(',').map(Number);
      const pixels = new DataView(await response.arrayBuffer());
      const layout = {
        0: [0, 1, width],
        90: [width - 1, width, -1],
        180: [width * height - 1, -1, -width],
        270: [width * (height - 1), -width, 1],
      }[rotation];
      if (!Number.isInteger(width) || !Number.isInteger(height) || width < 1 || height < 1 ||
          width * height > 4096 * 4096 || !layout || pixels.byteLength !== width * height * 2) {
        throw new Error('The panel returned an invalid frame. Try capturing again.');
      }

      // Reverse the rotation applied by LVGL so the PNG is upright.
      const [first, across, down] = layout;
      const swap = rotation === 90 || rotation === 270;
      canvas.width = swap ? height : width;
      canvas.height = swap ? width : height;
      const context = canvas.getContext('2d');
      const image = context.createImageData(canvas.width, canvas.height);
      let offset = 0;
      for (let y = 0; y < canvas.height; y++) {
        let index = first + y * down;
        for (let x = 0; x < canvas.width; x++, index += across) {
          const color = pixels.getUint16(index * 2);
          image.data[offset++] = Math.round((color >> 11) * 255 / 31);
          image.data[offset++] = Math.round(((color >> 5) & 63) * 255 / 63);
          image.data[offset++] = Math.round((color & 31) * 255 / 31);
          image.data[offset++] = 255;
        }
      }
      context.putImageData(image, 0, 0);
      const png = await new Promise(resolve => canvas.toBlob(resolve, 'image/png'));
      if (!png) throw new Error('The browser could not create a PNG. Try capturing again.');
      download.href = URL.createObjectURL(png);
      download.hidden = false;
      canvas.hidden = false;
      status.textContent = canvas.width + ' × ' + canvas.height + ' pixels';
    } catch (error) {
      status.textContent = error.message || 'Capture failed. Try again.';
    } finally {
      capture.disabled = false;
    }
  });
</script>
</html>)HTML";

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

class DisplayCaptureHandler final : public AsyncWebHandler {
 public:
  bool canHandle(AsyncWebServerRequest *request) const override {
    if (request->method() != HTTP_GET) return false;
    char path[AsyncWebServerRequest::URL_BUF_SIZE];
    const auto url = request->url_to(path);
    return url == CAPTURE_PAGE || url == CAPTURE_FRAME;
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
    if (request->url_to(path) == CAPTURE_PAGE) {
      httpd_resp_set_type(raw, "text/html; charset=utf-8");
      httpd_resp_send(raw, CAPTURE_HTML, sizeof(CAPTURE_HTML) - 1);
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
