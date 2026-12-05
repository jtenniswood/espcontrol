#pragma once

#include "remote_navigation_gate.h"

inline espcontrol::RemoteNavigationGate &remote_navigation_gate() {
  static espcontrol::RemoteNavigationGate gate;
  return gate;
}

inline espcontrol::RemoteNavigationStatus remote_navigation_check(
    espcontrol::RemoteNavigationIntent intent, const std::string &value,
    bool ui_ready) {
  using Intent = espcontrol::RemoteNavigationIntent;
  using Status = espcontrol::RemoteNavigationStatus;
  if (alarm_display_takeover_active()) return Status::ALARM_ACTIVE;
  if (screen_lock_enabled()) return Status::LOCKED;
  if (!ui_ready || !espcontrol_navigation_ready() || !ha_api_state_connected())
    return Status::NOT_READY;
  if (intent == Intent::SUBPAGE && !espcontrol_can_open_subpage(value, true))
    return Status::UNKNOWN_PAGE;
  if (intent == Intent::PAGE_KEY) {
    const auto *scene = espcontrol::application_scene_navigation();
    if (!scene || !scene->can_open_page_key(value)) return Status::UNKNOWN_PAGE;
  }
  if (intent == Intent::CONTROL && !espcontrol_can_open_modal(value, true))
    return Status::MISSING_CONTROL;
  return Status::READY;
}

inline bool espcontrol_begin_remote_navigation(
    espcontrol::RemoteNavigationIntent intent, const std::string &value,
    bool ui_ready) {
  return !remote_navigation_gate().busy() &&
      remote_navigation_check(intent, value, ui_ready) ==
          espcontrol::RemoteNavigationStatus::READY &&
      remote_navigation_gate().begin(ha_read_coordinator().connection_generation());
}

inline const char *espcontrol_rejected_remote_navigation(
    espcontrol::RemoteNavigationIntent intent, const std::string &value,
    bool ui_ready) {
  const auto status = remote_navigation_gate().busy()
      ? espcontrol::RemoteNavigationStatus::BUSY
      : remote_navigation_check(intent, value, ui_ready);
  return espcontrol::remote_navigation_status_name(status);
}

inline void espcontrol_apply_remote_navigation(
    espcontrol::RemoteNavigationIntent intent, const std::string &value,
    bool ui_ready, lv_obj_t *home) {
  using Intent = espcontrol::RemoteNavigationIntent;
  using Status = espcontrol::RemoteNavigationStatus;
  auto &gate = remote_navigation_gate();
  if (gate.cancelled(ha_read_coordinator().connection_generation()) ||
      !ha_api_state_connected()) {
    gate.result = Status::CANCELLED;
    return;
  }
  gate.result = remote_navigation_check(intent, value, ui_ready && home != nullptr);
  if (gate.result != Status::READY) return;
  bool accepted = false;
  switch (intent) {
    case Intent::SUBPAGE: accepted = espcontrol_open_subpage(value, true, home); break;
    case Intent::PAGE_KEY: {
      auto *scene = espcontrol::application_scene_navigation();
      accepted = scene && scene->open_page_key(value);
      break;
    }
    case Intent::CONTROL: accepted = espcontrol_open_modal(value, true); break;
    case Intent::HOME: accepted = espcontrol_navigate("home", home); break;
  }
  gate.result = accepted ? Status::ACCEPTED : Status::UNAVAILABLE;
}
