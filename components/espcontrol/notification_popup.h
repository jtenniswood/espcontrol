#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

#include "display_mode_controller.h"

constexpr int QUIET_NOTIFICATION_SECONDS = 8;

inline bool valid_notification_text(const std::string &title, const std::string &message) {
  return title.size() <= 96 && message.size() <= 384 &&
      message.find_first_not_of(" \t\r\n\f\v") != std::string::npos;
}

inline bool valid_tracked_notification(const std::string &title, const std::string &message,
    const std::string &id, int timeout_sec) {
  return valid_notification_text(title, message) &&
      id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos &&
      timeout_sec > 0 && timeout_sec <= 3600;
}

inline bool notification_display_allowed(const espcontrol::DisplayModeController &display,
    bool wake, bool locked, bool alarm, bool setup, bool loading) {
  using namespace espcontrol;
  return !locked && !alarm && !setup && !loading &&
      !display.takeover_active(DisplayTakeoverKind::CRITICAL) &&
      !display.target_schedule_inactive() &&
      (wake || (display.current_mode_is(DisplayMode::ACTIVE) &&
                display.target_mode_is(DisplayMode::ACTIVE)));
}

struct NotificationPopup {
  std::string title, message, message_id;
  uint32_t timeout_ms{0};
  bool fit{false};

  bool tracked() const { return tracked_ && phase_ != Phase::IDLE; }
  bool guarded() const { return guarded_ && phase_ != Phase::IDLE; }

  void track(uint32_t now) {
    tracked_ = true;
    guarded_ = true;
    started_ = now;
  }

  uint32_t remaining_ms(uint32_t now) const {
    if (!tracked_) return timeout_ms;
    const uint32_t elapsed = now - started_;
    return elapsed < timeout_ms ? timeout_ms - elapsed : 0;
  }

  bool take_displayed() {
    if (!tracked() || displayed_) return false;
    displayed_ = true;
    return true;
  }

  // Returns true when the caller must acquire the display hold. Replacing a
  // pending or visible popup transfers its existing hold to the new message.
  bool begin(const std::string &heading, const std::string &body, const std::string &id,
             int seconds, bool image, bool guarded = false) {
    const bool acquire = phase_ == Phase::IDLE;
    tracked_ = false;
    guarded_ = guarded;
    displayed_ = false;
    title = heading;
    message = body.find_first_not_of(" \t\r\n\f\v") == std::string::npos ? "" : body;
    message_id = id;
    timeout_ms = seconds <= 0 ? 0 : seconds > INT32_MAX / 1000 ? INT32_MAX : seconds * 1000;
    phase_ = image ? Phase::LOADING : Phase::TEXT;
    return acquire;
  }

  bool loading_image() const { return phase_ == Phase::LOADING; }
  bool image_ready() const { return phase_ == Phase::IMAGE; }
  bool has_image() const { return loading_image() || image_ready(); }
  bool image_failed() const { return phase_ == Phase::FALLBACK; }

  bool show_image() { return finish_loading(Phase::IMAGE); }
  bool fallback() { return finish_loading(Phase::FALLBACK); }

  bool dismiss() {
    if (phase_ == Phase::IDLE) return false;
    phase_ = Phase::IDLE;
    return true;
  }

 private:
  enum class Phase { IDLE, LOADING, TEXT, IMAGE, FALLBACK };
  Phase phase_{Phase::IDLE};
  bool tracked_{false};
  bool guarded_{false};
  bool displayed_{false};
  uint32_t started_{0};

  bool finish_loading(Phase next) {
    if (phase_ != Phase::LOADING) return false;
    phase_ = next;
    return true;
  }
};

inline NotificationPopup &notification_popup() {
  static NotificationPopup popup;
  return popup;
}

struct NotificationImageSize {
  int width;
  int height;
};

// Preserve the modal's aspect ratio within the image budget for its orientation.
constexpr NotificationImageSize notification_image_target_size(int width, int height) {
  width = std::max(1, width);
  height = std::max(1, height);
  const bool landscape = width >= height;
  const int max_width = landscape ? 640 : 360;
  const int max_height = landscape ? 360 : 640;
  if (width <= max_width && height <= max_height) return {width, height};
  if (int64_t{width} * max_height >= int64_t{height} * max_width) {
    return {max_width, std::max(1, static_cast<int>(int64_t{height} * max_width / width))};
  }
  return {std::max(1, static_cast<int>(int64_t{width} * max_height / height)), max_height};
}

inline std::string notification_image_url(const std::string &origin, const std::string &path) {
  if (path.empty()) return {};
  if (path.rfind("http://", 0) == 0 || path.rfind("https://", 0) == 0) return path;
  if (origin.empty() || path.find("://") != std::string::npos) return {};
  return origin + (path.front() == '/' ? "" : "/") + path;
}
