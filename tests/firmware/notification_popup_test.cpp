#include "notification_popup.h"

#include <cassert>
#include <climits>

int main() {
  NotificationPopup popup;
  assert(!popup.dismiss());
  assert(popup.begin("", "A", "a", 3, false));
  assert(popup.timeout_ms == 3000);
  assert(!popup.begin("", "B", "b", 0, true));
  assert(popup.has_image() && popup.loading_image() && !popup.image_ready());
  assert(popup.timeout_ms == 0);
  assert(!popup.begin("", "C", "c", INT_MAX, false));
  assert(!popup.show_image() && !popup.fallback());
  assert(popup.timeout_ms == INT32_MAX);
  assert(popup.message_id == "c" && popup.dismiss());
  assert(!popup.dismiss());

  assert(popup.begin("", "", "d", 3, true));
  assert(popup.dismiss());
  assert(!popup.has_image() && !popup.show_image() && !popup.fallback());

  assert(popup.begin("", "", "d", 3, true));
  assert(popup.show_image() && !popup.show_image());
  assert(popup.has_image() && popup.image_ready() && !popup.loading_image());
  assert(!popup.begin("Door", "Visitor", "e", 4, true));
  assert(popup.fallback() && popup.image_failed());
  assert(!popup.has_image() && !popup.show_image());
  assert(popup.title == "Door" && popup.message == "Visitor");
  assert(popup.message_id == "e" && popup.timeout_ms == 4000);
  assert(popup.dismiss() && !popup.dismiss());

  assert(popup.begin("Title only", " \n\t", "", 0, true));
  assert(popup.title == "Title only" && popup.message.empty());
  assert(!popup.begin("Title", " Message with spaces ", "", 0, false));
  assert(popup.message == " Message with spaces " && popup.dismiss());

  assert(valid_notification_text("", "洗濯完了"));
  assert(!valid_notification_text("", " \n\t"));
  assert(!valid_notification_text(std::string(97, 'x'), "Laundry"));
  assert(!valid_notification_text("", std::string(385, 'x')));
  assert(popup.begin("", "Quiet notice", "", QUIET_NOTIFICATION_SECONDS, false, true));
  assert(popup.timeout_ms == 8000 && popup.guarded() && !popup.tracked());
  assert(popup.dismiss() && !popup.guarded());
  const std::string delivery_id = "0123456789abcdef0123456789abcdef";
  assert(valid_tracked_notification("", "Laundry", delivery_id, 1));
  assert(!valid_tracked_notification("", "Laundry", delivery_id, 0));
  assert(!valid_tracked_notification("", "Laundry", "untracked", 1));
  assert(!valid_tracked_notification("", std::string(385, 'x'), delivery_id, 1));
  assert(popup.begin("Laundry", "Finished", delivery_id, 2, false));
  popup.track(UINT32_MAX - 99);
  assert(popup.tracked() && popup.take_displayed() && !popup.take_displayed());
  assert(popup.remaining_ms(100) == 1800);
  assert(popup.remaining_ms(2300) == 0);
  assert(!popup.begin("New", "Message", "", 1, false));
  assert(!popup.tracked() && !popup.take_displayed() && popup.dismiss());

  espcontrol::DisplayModeController display;
  assert(notification_display_allowed(display, false, false, false, false, false));
  assert(!notification_display_allowed(display, true, true, false, false, false));
  assert(!notification_display_allowed(display, true, false, true, false, false));
  assert(!notification_display_allowed(display, true, false, false, false, true));
  display.begin_takeover(espcontrol::DisplayTakeoverKind::CRITICAL);
  assert(!notification_display_allowed(display, true, false, false, false, false));
  display.end_takeover(espcontrol::DisplayTakeoverKind::CRITICAL);
  assert(display.request(espcontrol::DisplayRequestSource::MANUAL_SLEEP, espcontrol::DisplayMode::DISPLAY_OFF));
  assert(!notification_display_allowed(display, false, false, false, false, false));
  assert(display.clear(espcontrol::DisplayRequestSource::MANUAL_SLEEP));
  assert(display.request(espcontrol::DisplayRequestSource::SCREEN_SCHEDULE, espcontrol::DisplayMode::DISPLAY_OFF));
  assert(!notification_display_allowed(display, false, false, false, false, false));
  assert(!notification_display_allowed(display, true, false, false, false, false));

  const auto check_image_size = [](int width, int height, int expected_width, int expected_height) {
    const auto size = notification_image_target_size(width, height);
    assert(size.width == expected_width && size.height == expected_height);
  };
  check_image_size(1280, 720, 640, 360);
  check_image_size(720, 1280, 360, 640);
  check_image_size(790, 425, 640, 344);
  check_image_size(425, 790, 344, 640);
  check_image_size(800, 480, 600, 360);
  check_image_size(480, 480, 360, 360);
  check_image_size(320, 240, 320, 240);
  check_image_size(0, 0, 1, 1);

  const std::string origin = "http://ha.local:8123";
  assert(notification_image_url(origin, "").empty());
  assert(notification_image_url("", "/local/door.jpg").empty());
  assert(notification_image_url(origin, "ftp://ha.local/door.jpg").empty());
  assert(notification_image_url(origin, "/local/door.jpg") == origin + "/local/door.jpg");
  assert(notification_image_url(origin, "local/door.jpg") == origin + "/local/door.jpg");
  assert(notification_image_url("", "https://example.com/door.jpg") == "https://example.com/door.jpg");
}
