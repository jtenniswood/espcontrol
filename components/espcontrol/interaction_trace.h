// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace espcontrol {

class InteractionTrace {
 public:
  static constexpr std::string_view SWITCH = "switch.espcontrol_performance";
  static constexpr std::string_view SLIDER = "input_number.espcontrol_performance";
  static constexpr int32_t MISSING = -1;

  void clear_run() {
    const int state = switch_state;
    *this = {};
    switch_state = state;
  }

  void start(uint32_t now, uint32_t window, bool replay) {
    clear_run();
    armed_at = now;
    window_ms = window;
    synthetic = replay;
  }

  bool active(uint32_t now) const { return window_ms && now - armed_at < window_ms; }
  int32_t offset(uint32_t now) const { return static_cast<int32_t>(now - armed_at); }

  void input(uint32_t now, bool pressed, bool replay) {
    if (!active(now)) return;
    if (synthetic != replay) {
      if (pressed) interrupted = true;
      return;
    }
    auto &count = pressed ? presses : releases;
    auto &stamp = pressed ? down : up;
    if (count++ == 0) stamp = offset(now);
    if (!pressed && releases == 1 && drag_last != MISSING)
      drag_gap = std::max(drag_gap, up - drag_last);
  }

  void delivered(uint32_t now, bool pressed) {
    if (!active(now) || down == MISSING || interrupted) return;
    if (pressed && down_read == MISSING) down_read = offset(now);
    if (pressed != pointer_pressed) {
      pointer_pressed = pressed;
      if (pressed) ++delivered_presses;
      else if (++delivered_releases == 1) up_read = offset(now);
    }
  }

  void flushed(uint32_t now, bool in_region) {
    if (!active(now) || !in_region || down_read == MISSING) return;
    pending_flush = true;
    if (draw == MISSING) draw = offset(now);
    if (up_read != MISSING && release_draw == MISSING) release_draw = offset(now);
  }

  void refreshed(uint32_t now) {
    if (!pending_flush) return;
    pending_flush = false;
    if (!active(now)) return;
    const auto stamp = offset(now);
    if (first_frame == MISSING) first_frame = stamp;
    if (release_draw != MISSING && release_frame == MISSING) release_frame = stamp;
    if (presses == 1 && !releases) {
      drag_gap = std::max(drag_gap, stamp - (drag_last == MISSING ? down : drag_last));
      drag_last = stamp;
      ++drag_frames;
    }
    ++frames;
  }

  bool allow_action(uint32_t now, std::string_view service, std::string_view entity,
                    bool direct) {
    if (!active(now) || !synthetic) return true;
    const bool turn_on = service == "switch.turn_on" || service == "homeassistant.turn_on";
    const bool turn_off = service == "switch.turn_off" || service == "homeassistant.turn_off";
    const bool toggle = service == "switch.toggle" || service == "homeassistant.toggle";
    if (!direct ||
        !((entity == SWITCH && (turn_on || turn_off || toggle)) ||
          (entity == SLIDER && service == "input_number.set_value"))) {
      ++blocked_actions;
      return false;
    }
    if (dispatch == MISSING) dispatch = offset(now);
    ++dispatches;
    if (entity == SWITCH) {
      last_dispatch = offset(now);
      // Freeze the expected result at dispatch. An unchanged or replayed
      // state must not confirm a toggle, even before the first measured run.
      last_expected = turn_on ? 1 : turn_off ? 0 : switch_state == MISSING ? MISSING : 1 - switch_state;
    }
    return true;
  }

  void state(uint32_t now, std::string_view entity, std::string_view value) {
    if (entity != SWITCH) return;
    if (value != "on" && value != "off") {
      switch_state = MISSING;
      return;
    }
    switch_state = value == "on";
    if (active(now) && last_expected == switch_state) {
      if (confirmation == MISSING) confirmation = offset(now) - last_dispatch;
      last_expected = MISSING;
      ++confirmations;
    }
  }

  uint32_t armed_at{}, window_ms{};
  bool synthetic{}, interrupted{}, pointer_pressed{}, pending_flush{};
  int32_t down{MISSING}, up{MISSING}, down_read{MISSING}, up_read{MISSING};
  int32_t draw{MISSING}, release_draw{MISSING}, first_frame{MISSING}, release_frame{MISSING};
  int32_t drag_last{MISSING}, drag_gap{};
  int32_t dispatch{MISSING}, last_dispatch{MISSING}, confirmation{MISSING};
  int switch_state{MISSING}, last_expected{MISSING};
  unsigned presses{}, releases{}, delivered_presses{}, delivered_releases{}, frames{}, drag_frames{};
  unsigned dispatches{}, confirmations{}, blocked_actions{};
};

inline InteractionTrace &interaction_trace() {
  static InteractionTrace trace;
  return trace;
}

}  // namespace espcontrol
