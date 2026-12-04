#pragma once

#include "display_benchmark.h"
#include "esphome/components/espcontrol/display_ui_task.h"

namespace espcontrol::display_benchmark {

inline void start_ui_task() {
  auto &task = DisplayUiTask::instance();
  if (task.start()) {
    probe().set_ui_worker(task.worker());
    ESP_LOGI("display_ui_task", "Started V3 UI task with a %lu-byte stack",
             static_cast<unsigned long>(DisplayUiTask::STACK_BYTES));
  } else {
    ESP_LOGW("display_ui_task", "Could not start UI task; using ESPHome loop");
  }
}

inline void report_ui_task() {
  auto &task = DisplayUiTask::instance();
  if (!task.worker()) return;
  ESP_LOGI("display_ui_task", "timer_runs=%lu command_runs=%lu stack_free=%lu skipped_timer_runs=%lu",
           static_cast<unsigned long>(task.timer_runs()),
           static_cast<unsigned long>(task.command_runs()),
           static_cast<unsigned long>(uxTaskGetStackHighWaterMark(task.worker())),
           static_cast<unsigned long>(task.skipped_timer_runs()));
}

}  // namespace espcontrol::display_benchmark
