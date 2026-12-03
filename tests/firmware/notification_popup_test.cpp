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

  const std::string origin = "http://ha.local:8123";
  assert(notification_image_url(origin, "").empty());
  assert(notification_image_url("", "/local/door.jpg").empty());
  assert(notification_image_url(origin, "ftp://ha.local/door.jpg").empty());
  assert(notification_image_url(origin, "/local/door.jpg") == origin + "/local/door.jpg");
  assert(notification_image_url(origin, "local/door.jpg") == origin + "/local/door.jpg");
  assert(notification_image_url("", "https://example.com/door.jpg") == "https://example.com/door.jpg");
}
