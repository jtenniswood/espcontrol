#pragma once

#include "esphome/core/defines.h"

#ifdef USE_WEBSERVER
#include <ArduinoJson.h>
namespace esphome::lvgl {
class LvglComponent;
}
namespace esphome::display {
class Display;
}
namespace esphome::web_server_idf {
class AsyncWebServer;
}

namespace espcontrol {
void configure_display_capture(esphome::display::Display *display, esphome::lvgl::LvglComponent *lvgl);
void set_diagnostics_enabled(bool enabled);
const char *emulate_touch(int x, int y, int end_x, int end_y, int duration_ms);
const char *begin_performance_trace(int token, int x, int y, int end_x, int end_y,
                                    int duration, int count, int gap, int window,
                                    int left, int top, int right, int bottom);
void read_performance_trace(JsonObject root, int token, bool cancel);
void record_diagnostic_log(const char *message);
void register_display_capture_endpoint(esphome::web_server_idf::AsyncWebServer &server);
}  // namespace espcontrol
#endif
