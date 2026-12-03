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
  /* Match the dashboard palette in src/webserver/application/styles.ts. */
  :root {
    color-scheme: dark;
    --bg: #1b1b1f;
    --surface: #202127;
    --surface2: #2e2e32;
    --border: #3c3f44;
    --text: #dfdfd6;
    --text2: #98989f;
    --accent: #5c73e7;
    --accent-hover: #a8b1ff;
    --radius: 12px;
    font: 16px/1.5 -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif;
    background: var(--bg);
    color: var(--text);
  }
  * { box-sizing: border-box; }
  [hidden] { display: none !important; }
  body { margin: 0; }
  .header { border-bottom: 1px solid var(--border); }
  .header-inner {
    max-width: 1080px;
    height: 56px;
    margin: 0 auto;
    padding: 0 20px;
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 16px;
  }
  .brand { font-weight: 600; letter-spacing: -.01em; }
  .dashboard-link { color: var(--text2); font-size: .875rem; font-weight: 500; text-decoration: none; }
  .dashboard-link:hover { color: var(--text); }
  main {
    max-width: 1080px;
    margin: 0 auto;
    padding: 32px 20px;
    display: grid;
    grid-template-columns: minmax(0, 1fr);
    gap: 16px;
  }
  .card { background: var(--surface); border: 1px solid var(--border); border-radius: var(--radius); padding: 24px; }
  h1, h2, p { margin: 0; }
  h1 { font-size: 1.2rem; font-weight: 600; letter-spacing: -.02em; }
  h2 { font-size: .875rem; font-weight: 600; }
  .instructions { margin-top: 8px; color: var(--text2); font-size: .875rem; }
  .actions { display: flex; flex-wrap: wrap; gap: 8px; margin-top: 20px; }
  .action {
    display: inline-flex;
    align-items: center;
    justify-content: center;
    min-height: 44px;
    padding: 8px 16px;
    border: 1px solid var(--border);
    border-radius: 9999px;
    background: var(--surface2);
    color: var(--text);
    font: inherit;
    font-size: .875rem;
    font-weight: 500;
    text-decoration: none;
    cursor: pointer;
  }
  .action:hover { background: var(--border); }
  .primary { background: #4f63cc; border-color: transparent; color: #fff; }
  .primary:not(:disabled):hover { background: var(--accent-hover); color: var(--bg); }
  .primary:disabled { opacity: .6; cursor: wait; }
  a:focus-visible, button:focus-visible { outline: 2px solid var(--accent); outline-offset: 3px; }
  .status { margin-top: 12px; color: var(--text2); font-size: .8rem; overflow-wrap: anywhere; }
  .status:empty { margin: 0; }
  .status[data-error] { color: #ff8b9b; }
  .preview-header { display: flex; justify-content: space-between; gap: 12px; margin-bottom: 16px; }
  .dimensions { color: var(--text2); font-size: .8rem; }
  .preview-stage {
    container-type: inline-size;
    display: grid;
    place-items: center;
    width: min(100%, 482px);
    margin: 0 auto;
    overflow: hidden;
    border: 1px solid var(--border);
    border-radius: var(--radius);
    background: var(--bg);
  }
  .preview-empty {
    display: grid;
    place-items: center;
    width: 100%;
    aspect-ratio: 1;
    padding: 16px;
    color: var(--text2);
    font-size: .875rem;
    text-align: center;
  }
  canvas { display: block; max-width: 100%; height: auto; }
  /* Keep native preview pixels sharp on high-density displays. */
  @container (min-width: 480px) {
    canvas { image-rendering: pixelated; }
  }
  @media (max-width: 720px) {
    main { max-width: 570px; padding: 16px; }
    .card { padding: 16px; }
  }
</style>
<header class="header">
  <div class="header-inner">
    <span class="brand">EspControl</span>
    <a class="dashboard-link" href="/">Dashboard</a>
  </div>
</header>
<main>
  <section class="card" aria-labelledby="capture-title">
    <h1 id="capture-title">Screen capture</h1>
    <p class="instructions">Wake the panel and open the page or modal you want to capture.</p>
    <div class="actions">
      <button id="capture" class="action primary" type="button">Capture current frame</button>
      <a id="download" class="action" download="espcontrol-screen.png" hidden>Download capture</a>
    </div>
    <p id="status" class="status" role="status"></p>
  </section>
  <section class="card" aria-labelledby="preview-title">
    <div class="preview-header">
      <h2 id="preview-title">Preview</h2>
      <span id="dimensions" class="dimensions" role="status"></span>
    </div>
    <div class="preview-stage">
      <p id="preview-empty" class="preview-empty">Capture a frame to preview it.</p>
      <canvas id="preview" role="img" aria-label="Captured panel screen" hidden></canvas>
    </div>
  </section>
</main>
<script>
  const capture = document.getElementById('capture');
  const download = document.getElementById('download');
  const status = document.getElementById('status');
  const canvas = document.getElementById('preview');
  const emptyPreview = document.getElementById('preview-empty');
  const dimensions = document.getElementById('dimensions');

  capture.addEventListener('click', async () => {
    capture.disabled = true;
    download.hidden = true;
    canvas.hidden = true;
    emptyPreview.hidden = false;
    dimensions.textContent = '';
    if (download.hasAttribute('href')) {
      URL.revokeObjectURL(download.href);
      download.removeAttribute('href');
    }
    status.removeAttribute('data-error');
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
      emptyPreview.hidden = true;
      canvas.hidden = false;
      status.textContent = '';
      dimensions.textContent = canvas.width + ' × ' + canvas.height + ' pixels';
    } catch (error) {
      status.setAttribute('data-error', '');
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
