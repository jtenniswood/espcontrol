#include "display_ui_deadline.h"

#include <cassert>
#include <limits>

int main() {
  espcontrol::DisplayUiDeadline deadline;
  assert(deadline.remaining(900, 16) == 0);
  deadline.record_pass(900);
  assert(deadline.remaining(908, 16) == 8);
  assert(deadline.remaining(916, 16) == 0);
  assert(deadline.remaining(917, 16) == 0);
  // A ready timer invalidates LVGL's previous wait.
  assert(deadline.remaining(905, 0) == 0);
  constexpr uint32_t no_timer = std::numeric_limits<uint32_t>::max();
  assert(deadline.remaining(955, no_timer) == no_timer);
  assert(deadline.remaining(956, 0) == 0);
  deadline.record_pass(no_timer - 3);
  assert(deadline.remaining(2, 10) == 4);
  assert(deadline.remaining(6, 10) == 0);
}
