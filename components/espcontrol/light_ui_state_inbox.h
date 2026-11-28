#pragma once

#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace espcontrol {

struct LightUiPower {
  bool available;
  bool on;
};

struct LightUiState {
  std::optional<LightUiPower> power;
  std::optional<int> brightness;
  std::optional<int> kelvin;
  std::optional<bool> rgb_palette;
  std::optional<std::string> friendly_name;
};

// Each live card keeps the latest accepted value for each field. Publishing
// does not access the widget or its context.
class LightUiStateInbox {
 public:
  template<typename T>
  void publish(std::optional<T> LightUiState::*field, T value) {
    const std::lock_guard lock(mutex_);
    pending_.*field = std::move(value);
    dirty_.store(true, std::memory_order_release);
  }

  LightUiState take() {
    if (!dirty_.load(std::memory_order_acquire)) return {};
    const std::lock_guard lock(mutex_);
    dirty_.store(false, std::memory_order_release);
    return std::exchange(pending_, {});
  }

 private:
  std::mutex mutex_;
  std::atomic<bool> dirty_{false};
  LightUiState pending_{};
};

#ifdef USE_ESPCONTROL_LIGHT_UI_INBOX
inline std::atomic<bool> &light_ui_work_pending() {
  static std::atomic<bool> pending{false};
  return pending;
}

using LightUiPump = void (*)();

inline LightUiPump &light_ui_pump() {
  static LightUiPump pump = nullptr;
  return pump;
}
#endif

}  // namespace espcontrol
