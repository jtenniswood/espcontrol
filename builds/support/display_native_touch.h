#pragma once

#include "display_touch_samples.h"

#include "esphome/components/lvgl/lvgl_esphome.h"
#include "esphome/components/touchscreen/touchscreen.h"

namespace espcontrol::display_runtime {

class NativeTouchInput final : public esphome::touchscreen::TouchListener {
 public:
  bool attach(esphome::lvgl::LvglComponent &display, esphome::lvgl::LVTouchListener &binding,
              esphome::touchscreen::Touchscreen &touchscreen) {
    auto *device = binding.get_drv();
    if (!device || !lv_indev_get_read_timer(device) || lv_indev_get_driver_data(device)) return false;

    // Retain the ESPHome pointer's display, built-in timers, long-press
    // settings, and wake listener. EspControl owns the samples LVGL reads.
    display_ = &display;
    timer_ = lv_indev_get_read_timer(device);
    lv_indev_set_driver_data(device, this);
    lv_indev_set_read_cb(device, read_);
#ifdef USE_ESPCONTROL_TOUCH_PAUSE_WHEN_IDLE
    lv_timer_pause(timer_);
#endif
    touchscreen.register_listener(this);
    return true;
  }

  void update(const esphome::touchscreen::TouchPoints_t &points) override {
    if (display_->is_paused()) {
      samples_.reset();
      return;
    }
    for (const auto &point : points) {
      // ESPHome includes outgoing contact records during the release event.
      if (point.state == esphome::touchscreen::STATE_PRESSED ||
          point.state == esphome::touchscreen::STATE_UPDATED) {
        publish_({point.x, point.y, true});
        return;
      }
    }
    publish_({});
  }

  void release() override { publish_({}); }

 private:
  void publish_(PointerSample sample) {
    // Make the LVGL timer due without running widget callbacks from the
    // touchscreen listener. The two paths are serialized by the UI profile.
    if (!samples_.push(sample)) return;
#ifdef USE_ESPCONTROL_TOUCH_PAUSE_WHEN_IDLE
    if (lv_timer_get_paused(timer_)) lv_timer_resume(timer_);
#endif
    lv_timer_ready(timer_);
  }

  static void read_(lv_indev_t *device, lv_indev_data_t *data) {
    auto &input = *static_cast<NativeTouchInput *>(lv_indev_get_driver_data(device));
    if (input.display_->is_paused()) input.samples_.reset();
    const auto sample = input.samples_.read();
    data->state = sample.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    if (sample.pressed) {
      data->point.x = sample.x;
      data->point.y = sample.y;
      input.display_->rotate_coordinates(data->point.x, data->point.y);
    }
    data->continue_reading = input.samples_.pending();
#ifdef USE_ESPCONTROL_TOUCH_PAUSE_WHEN_IDLE
    // Keep periodic reads during a hold for LVGL's long-press timing. In
    // timer mode LVGL also consumes every buffered edge in this pass.
    if (!sample.pressed && !data->continue_reading) lv_timer_pause(input.timer_);
#endif
  }

  PointerSamples samples_;
  esphome::lvgl::LvglComponent *display_{nullptr};
  lv_timer_t *timer_{nullptr};
};

}  // namespace espcontrol::display_runtime
