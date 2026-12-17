#pragma once
// Include after the firmware-lifetime internal relay registry helpers.
#include "page_local_relay_runtime.h"
namespace espcontrol::pages {
class PageInternalRelayProvider final : public PageLocalRelayProvider {
 public:
  PageLocalRelaySnapshot read(std::string_view key) const override {
    const auto* relay = find_internal_relay(key);
    return relay ? PageLocalRelaySnapshot{relay->is_on ? relay->is_on() : false, relay->label}
                 : PageLocalRelaySnapshot{};
  }
  bool can_control(std::string_view key, bool push) const {
    const auto* relay = find_internal_relay(key);
    return relay && (push ? static_cast<bool>(relay->pulse)
                          : relay->set_state && relay->is_on);
  }
};
inline PageLocalRelayProvider& internal_relay_provider() {
  static PageInternalRelayProvider provider;
  return provider;
}
}  // namespace espcontrol::pages
