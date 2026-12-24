#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LVGL_TOUCHSCREEN
#include "display_touch_samples.h"
#include "interaction_trace.h"
#include "esphome/components/lvgl/lvgl_esphome.h"
#include "esphome/components/touchscreen/touchscreen.h"

namespace espcontrol {

// Keep ESPHome's wake listener and LVGL's existing pointer, including rotation,
// hold and repeat settings. Both listener and read callback run on the UI loop.
class BufferedTouchInput final : public esphome::touchscreen::TouchListener {
 public:
  bool attach(esphome::lvgl::LvglComponent &display, esphome::lvgl::LVTouchListener &binding,
              esphome::touchscreen::Touchscreen &touchscreen) {
    auto *pointer = binding.get_drv();
    if (display_ || !pointer || !lv_indev_get_read_timer(pointer) || lv_indev_get_driver_data(pointer))
      return false;
    display_ = &display;
    pointer_ = pointer;
    lv_indev_set_driver_data(pointer, this);
    lv_indev_set_read_cb(pointer, read);
    touchscreen.register_listener(this);
    return true;
  }

  bool idle() const {
    return pointer_ && !touching_ && !samples_.pending() &&
           lv_indev_get_state(pointer_) == LV_INDEV_STATE_RELEASED;
  }

  bool moving() const {
    if (!pointer_ || lv_indev_get_state(pointer_) != LV_INDEV_STATE_PRESSED) return false;
    lv_point_t delta;
    lv_indev_get_vect(pointer_, &delta);
    return delta.x || delta.y;
  }

  // Coordinates are already expressed in unrotated LVGL input space.
  void replay(int x, int y, bool pressed) { publish({x, y, pressed, true}); }

  void cancel_replay() {
    if (!pointer_) return;
    // Drop queued synthetic samples. An aborted press must not click on release.
    pause();
    lv_timer_ready(lv_indev_get_read_timer(pointer_));
  }

  void pause() {
    if (!pointer_) return;
    samples_.reset();
    ignore_until_release_ = touching_;
    if (lv_indev_get_state(pointer_) == LV_INDEV_STATE_PRESSED) lv_indev_wait_release(pointer_);
  }

  void update(const esphome::touchscreen::TouchPoints_t &points) override {
    // A contact that wakes the panel must stay ignored even if it moves after resume.
    if (!touching_) interaction_trace().input(lv_tick_get(), true, false);
    touching_ = true;
    if (display_->is_paused()) {
      samples_.reset();
      ignore_until_release_ = true;
    }
    if (ignore_until_release_) return;
    // The release notification also includes outgoing contact records.
    for (const auto &point : points) {
      if (point.state == esphome::touchscreen::STATE_PRESSED ||
          point.state == esphome::touchscreen::STATE_UPDATED) {
        publish({point.x, point.y, true});
        return;
      }
    }
  }

  void release() override {
    if (touching_) interaction_trace().input(lv_tick_get(), false, false);
    touching_ = false;
    ignore_until_release_ = false;
    publish({});
  }

 private:
  void publish(PointerSample sample) {
    // Schedule an early read without dispatching widget events in a touch callback.
    if (samples_.push(sample)) lv_timer_ready(lv_indev_get_read_timer(pointer_));
  }

  static void read(lv_indev_t *pointer, lv_indev_data_t *data) {
    auto &input = *static_cast<BufferedTouchInput *>(lv_indev_get_driver_data(pointer));
    const auto sample = input.samples_.read();
    data->state = sample.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    if (sample.pressed) {
      data->point.x = sample.x;
      data->point.y = sample.y;
      if (!sample.replay) input.display_->rotate_coordinates(data->point.x, data->point.y);
    }
    interaction_trace().delivered(lv_tick_get(), sample.pressed);
    data->continue_reading = input.samples_.pending();
  }

  PointerSamples samples_;
  esphome::lvgl::LvglComponent *display_{nullptr};
  lv_indev_t *pointer_{nullptr};
  bool touching_{false};
  bool ignore_until_release_{false};
};

inline BufferedTouchInput &display_touch_input() {
  static BufferedTouchInput input;
  return input;
}

}  // namespace espcontrol
#endif
