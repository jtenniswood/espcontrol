#pragma once
#include <cstdint>

namespace espcontrol {
// A subscribed HA client is required; a diagnostic API connection is not enough.
class HaConnectionWarning {
 public:
  bool update(uint32_t now, bool network_connected, bool configured,
              bool ha_subscribed, bool local_relay_available = false) {
    if (!network_connected || !configured || ha_subscribed) {
      waiting_ = false;
      dismissed_ = false;
      return false;
    }
    if (!local_relay_available) dismissed_ = false;
    if (!waiting_) {
      waiting_ = true;
      disconnected_at_ = now;
    }
    return !dismissed_ && static_cast<uint32_t>(now - disconnected_at_) >= 60000;
  }
  void dismiss() { dismissed_ = true; }
 private:
  bool waiting_{false};
  bool dismissed_{false};
  uint32_t disconnected_at_{0};
};
}  // namespace espcontrol
