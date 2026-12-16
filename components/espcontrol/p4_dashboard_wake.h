#pragma once

namespace espcontrol {

#ifdef USE_ESP32_VARIANT_ESP32P4
struct P4DashboardWake {
  int rotation = -1;
  bool revealing = false;

  bool matches(int current_rotation) const { return rotation == current_rotation; }
};

inline P4DashboardWake &p4_dashboard_wake() {
  static P4DashboardWake state;
  return state;
}
#endif

}  // namespace espcontrol
