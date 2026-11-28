#include "display_ui_task.h"

#ifdef USE_ESPCONTROL_UI_TASK
#include "lvgl.h"

extern "C" uint32_t __real_lv_timer_handler();

namespace espcontrol {

DisplayUiTask &DisplayUiTask::instance() {
  static DisplayUiTask task;
  return task;
}

bool DisplayUiTask::start() {
  if (worker_) return true;
  caller_ = xTaskGetCurrentTaskHandle();
#ifdef USE_ESPCONTROL_UI_TASK_DEADLINE
  deadline_ = {};
#endif
  finished_ = xSemaphoreCreateBinary();
  if (!finished_) return false;
  if (xTaskCreatePinnedToCore(worker_loop, "v3_ui", STACK_BYTES, this, uxTaskPriorityGet(caller_),
                             &worker_, 1 - xPortGetCoreID()) == pdPASS) return true;
  vSemaphoreDelete(finished_);
  finished_ = nullptr;
  worker_ = nullptr;
  return false;
}

void DisplayUiTask::stop() {
  if (!worker_ || xTaskGetCurrentTaskHandle() != caller_) return;
  // A shutdown initiated by a widget callback can already be on the worker.
  // In that case leave the handoff intact until the framework resets.
  vTaskDelete(worker_);
  worker_ = nullptr;
  vSemaphoreDelete(finished_);
  finished_ = nullptr;
}

uint32_t DisplayUiTask::run(Work work, void *context) {
  if (!worker_) return work(context);
  const auto current = xTaskGetCurrentTaskHandle();
  if (current == worker_) return work(context);
  configASSERT(current == caller_);
  work_ = work;
  context_ = context;
  xTaskNotifyGive(worker_);
  xSemaphoreTake(finished_, portMAX_DELAY);
  if (work == timer_work) ++timer_runs_;
  else ++command_runs_;
  return result_;
}

uint32_t DisplayUiTask::timer_work(void *) { return __real_lv_timer_handler(); }

uint32_t DisplayUiTask::timer_handler() {
#ifdef USE_ESPCONTROL_UI_TASK_DEADLINE
  if (worker_ && xTaskGetCurrentTaskHandle() == caller_) {
    const uint32_t now = lv_tick_get();
    // LVGL invalidates this cache when a timer is created, made ready,
    // reset or resumed. Both tasks access LVGL serially in this profile.
    const uint32_t remaining = deadline_.remaining(now, lv_timer_get_time_until_next());
    if (remaining != 0) {
      ++skipped_timer_runs_;
      return remaining;
    }
    deadline_.record_pass(now);
  }
#endif
  return run(timer_work);
}

void DisplayUiTask::worker_loop(void *context) {
  auto &task = *static_cast<DisplayUiTask *>(context);
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    task.result_ = task.work_(task.context_);
    xSemaphoreGive(task.finished_);
  }
}

}  // namespace espcontrol

extern "C" __attribute__((used)) uint32_t __wrap_lv_timer_handler() {
  return espcontrol::DisplayUiTask::instance().timer_handler();
}
#endif
