#pragma once

#include <cstdint>
#include <string>

struct NotificationPopup {
  std::string title, message, message_id;
  uint32_t timeout_ms{0};
  bool fit{false};

  // Returns true when the caller must acquire the display hold. Replacing a
  // pending or visible popup transfers its existing hold to the new message.
  bool begin(const std::string &heading, const std::string &body, const std::string &id,
             int seconds, bool image) {
    const bool acquire = phase_ == Phase::IDLE;
    title = heading;
    message = body;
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

inline std::string notification_image_url(const std::string &origin, const std::string &path) {
  if (path.empty()) return {};
  if (path.rfind("http://", 0) == 0 || path.rfind("https://", 0) == 0) return path;
  if (origin.empty() || path.find("://") != std::string::npos) return {};
  return origin + (path.front() == '/' ? "" : "/") + path;
}
