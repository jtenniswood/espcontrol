// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#include "interaction_trace.h"

#include <cassert>
#include <cstdint>

int main() {
  using espcontrol::InteractionTrace;
  InteractionTrace trace;
  trace.start(UINT32_MAX - 5, 100, true);
  assert(trace.active(5));
  trace.input(1, true, true);
  trace.flushed(2, true);  // It precedes delivery.
  trace.refreshed(3);
  assert(trace.first_frame == InteractionTrace::MISSING);
  trace.delivered(4, true);
  trace.flushed(5, false);  // Outside the expected region.
  trace.refreshed(6);
  assert(trace.first_frame == InteractionTrace::MISSING);
  trace.flushed(7, true);
  trace.flushed(8, true);  // A second tile of the same refresh.
  trace.refreshed(9);
  assert(trace.down == 7 && trace.down_read == 10 && trace.draw == 13);
  assert(trace.first_frame == 15 && trace.frames == 1);
  trace.input(12, false, true);
  trace.delivered(13, false);
  trace.flushed(14, true);
  trace.refreshed(15);
  assert(trace.release_frame == 21 && trace.delivered_presses == 1 && trace.delivered_releases == 1);
  assert(trace.drag_frames == 1 && trace.drag_gap == 8);

  assert(!trace.allow_action(16, "switch.turn_on", "switch.real_relay", true));
  assert(!trace.allow_action(17, "switch.turn_on", InteractionTrace::SWITCH, false));
  assert(trace.allow_action(20, "homeassistant.turn_on", InteractionTrace::SWITCH, true));
  trace.state(21, InteractionTrace::SWITCH, "off");
  assert(trace.confirmation == InteractionTrace::MISSING);
  trace.state(24, InteractionTrace::SWITCH, "on");
  trace.state(25, InteractionTrace::SWITCH, "on");
  assert(trace.confirmation == 4 && trace.confirmations == 1 && trace.blocked_actions == 2);
  assert(trace.allow_action(26, "input_number.set_value", InteractionTrace::SLIDER, true));
  trace.input(27, true, false);
  assert(trace.interrupted && trace.presses == 1);
  assert(!trace.active(100));
  assert(trace.allow_action(100, "switch.turn_on", "switch.real_relay", true));

  // State before Diagnostics starts and between gestures seeds the toggle.
  trace.state(105, InteractionTrace::SWITCH, "off");
  trace.start(120, 150, true);
  assert(trace.allow_action(132, "homeassistant.toggle", InteractionTrace::SWITCH, true));
  trace.state(140, InteractionTrace::SWITCH, "off");
  assert(trace.confirmation == InteractionTrace::MISSING);
  trace.state(220, InteractionTrace::SWITCH, "on");
  trace.state(221, InteractionTrace::SWITCH, "on");
  assert(trace.confirmation == 88 && trace.confirmations == 1);

  trace.clear_run();
  trace.start(300, 150, true);
  assert(trace.allow_action(310, "switch.toggle", InteractionTrace::SWITCH, true));
  trace.state(312, InteractionTrace::SWITCH, "on");
  assert(trace.confirmation == InteractionTrace::MISSING);
  trace.state(330, InteractionTrace::SWITCH, "off");
  assert(trace.confirmation == 20);

  trace.state(475, InteractionTrace::SWITCH, "unavailable");
  trace.start(500, 150, true);
  assert(trace.allow_action(510, "switch.toggle", InteractionTrace::SWITCH, true));
  trace.state(530, InteractionTrace::SWITCH, "on");
  assert(trace.confirmation == InteractionTrace::MISSING);
}
