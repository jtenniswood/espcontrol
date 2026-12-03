#pragma once

#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
namespace esphome::lvgl {
class LvglComponent;
}
namespace esphome::mipi_rgb {
class MipiRgb;
}
namespace esphome::web_server_idf {
class AsyncWebServer;
}

namespace espcontrol {
void configure_display_capture(esphome::mipi_rgb::MipiRgb *display, esphome::lvgl::LvglComponent *lvgl);
void record_diagnostic_log(const char *message);
void register_display_capture_endpoint(esphome::web_server_idf::AsyncWebServer &server);
}  // namespace espcontrol
#endif
