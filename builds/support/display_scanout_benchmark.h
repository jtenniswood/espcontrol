#pragma once

#include "esp_timer.h"
#include "esphome/components/mipi_dsi/mipi_dsi.h"
#include "lvgl.h"

namespace espcontrol::display_benchmark {

// One outstanding sample, armed only after a refresh that rendered pixels.
class ScanoutProbe {
 public:
  void attach(lv_display_t *display, esphome::mipi_dsi::MipiDsi &panel) {
    if (display == nullptr || panel.is_failed()) return;
    this->panel_ = &panel;
    lv_display_add_event_cb(display, display_event_, LV_EVENT_ALL, this);
  }

  void poll() {
    uint32_t edge_us;
    if (!this->pending_ || !this->panel_->take_scanout_sample(edge_us)) return;
    const uint32_t until_vsync = edge_us - this->refresh_ready_us_;
    this->pending_ = false;
    ESP_LOGI("scanout_benchmark", "render_us=%lu to_vsync_us=%lu dropped=%lu",
             static_cast<unsigned long>(this->render_duration_us_),
             static_cast<unsigned long>(until_vsync), static_cast<unsigned long>(this->skipped_));
  }

 private:
  static void display_event_(lv_event_t *event) {
    auto &probe = *static_cast<ScanoutProbe *>(lv_event_get_user_data(event));
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_RENDER_START) {
      probe.render_start_us_ = static_cast<uint32_t>(esp_timer_get_time());
      probe.render_seen_ = true;
    } else if (code == LV_EVENT_REFR_READY && probe.render_seen_) {
      probe.render_seen_ = false;
      probe.poll();
      if (probe.pending_) {
        ++probe.skipped_;
        return;
      }
      probe.refresh_ready_us_ = static_cast<uint32_t>(esp_timer_get_time());
      probe.render_duration_us_ = probe.refresh_ready_us_ - probe.render_start_us_;
      probe.pending_ = true;
      probe.panel_->arm_scanout_sample();
    }
  }

  esphome::mipi_dsi::MipiDsi *panel_{nullptr};
  uint32_t render_start_us_{0};
  uint32_t refresh_ready_us_{0};
  uint32_t render_duration_us_{0};
  uint32_t skipped_{0};
  bool render_seen_{false};
  bool pending_{false};
};

inline ScanoutProbe &scanout_probe() {
  static ScanoutProbe probe;
  return probe;
}

}  // namespace espcontrol::display_benchmark
