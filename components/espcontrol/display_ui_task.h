#pragma once

#ifdef USE_ESPCONTROL_UI_TASK
#include <cstdint>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#ifdef USE_ESPCONTROL_UI_TASK_DEADLINE
#include "display_ui_deadline.h"
#endif

namespace espcontrol {

// The ESPHome caller waits for each UI operation. Existing component and
// automation callbacks can still access LVGL between handoffs.
class DisplayUiTask {
 public:
  using Work = uint32_t (*)(void *);
  static constexpr uint32_t STACK_BYTES = 12 * 1024;

  static DisplayUiTask &instance();
  bool start();
  void stop();
  uint32_t run(Work work, void *context = nullptr);
  uint32_t timer_handler();

  TaskHandle_t worker() const { return worker_; }
  bool is_worker() const { return worker_ && xTaskGetCurrentTaskHandle() == worker_; }
  uint32_t timer_runs() const { return timer_runs_; }
  uint32_t command_runs() const { return command_runs_; }
  uint32_t skipped_timer_runs() const {
#ifdef USE_ESPCONTROL_UI_TASK_DEADLINE
    return skipped_timer_runs_;
#else
    return 0;
#endif
  }

 private:
  static void worker_loop(void *context);
  static uint32_t timer_work(void *);

  TaskHandle_t caller_{nullptr};
  TaskHandle_t worker_{nullptr};
  SemaphoreHandle_t finished_{nullptr};
  Work work_{nullptr};
  void *context_{nullptr};
  uint32_t result_{0};
  uint32_t timer_runs_{0};
  uint32_t command_runs_{0};
#ifdef USE_ESPCONTROL_UI_TASK_DEADLINE
  DisplayUiDeadline deadline_;
  uint32_t skipped_timer_runs_{0};
#endif
};

}  // namespace espcontrol
#endif
