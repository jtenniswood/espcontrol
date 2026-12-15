#pragma once

#include <cstdint>

namespace espcontrol {

enum class RemoteNavigationIntent { SUBPAGE, PAGE_KEY, CONTROL, HOME };
enum class RemoteNavigationStatus {
  READY, ACCEPTED, LOCKED, ALARM_ACTIVE, UNKNOWN_PAGE, MISSING_CONTROL,
  NOT_READY, BUSY, CANCELLED, UNAVAILABLE,
};

inline const char *remote_navigation_status_name(RemoteNavigationStatus status) {
  switch (status) {
    case RemoteNavigationStatus::ACCEPTED: return "accepted";
    case RemoteNavigationStatus::LOCKED: return "locked";
    case RemoteNavigationStatus::ALARM_ACTIVE: return "alarm_active";
    case RemoteNavigationStatus::UNKNOWN_PAGE: return "unknown_page";
    case RemoteNavigationStatus::MISSING_CONTROL: return "missing_control";
    case RemoteNavigationStatus::NOT_READY: return "not_ready";
    case RemoteNavigationStatus::BUSY: return "busy";
    case RemoteNavigationStatus::CANCELLED: return "cancelled";
    case RemoteNavigationStatus::READY:
    case RemoteNavigationStatus::UNAVAILABLE: return "unavailable";
  }
  return "unavailable";
}

// Native API automations run on the main loop. The owner holds this slot
// through any asynchronous wake and until ESPHome has emitted its response.
class RemoteNavigationGate {
 public:
  bool begin(uint32_t connection) {
    if (busy_) return false;
    busy_ = true;
    cancelled_ = false;
    connection_ = connection;
    result = RemoteNavigationStatus::UNAVAILABLE;
    return true;
  }
  bool busy() const { return busy_; }
  bool cancelled(uint32_t connection) const {
    return cancelled_ || connection != connection_;
  }
  void cancel() { cancelled_ = true; }
  void release() { busy_ = false; }

  RemoteNavigationStatus result{RemoteNavigationStatus::UNAVAILABLE};

 private:
  bool busy_{false};
  bool cancelled_{false};
  uint32_t connection_{0};
};

}  // namespace espcontrol
