#include "card_messages.h"
#include <cassert>
#include <string>

using namespace espcontrol::pages;
int main() {
  static_assert(sizeof(CardMessages) <= 800);
  CardMessages messages;
  const auto resolve = [](std::string_view id, CardId &card) -> const char * {
    if (id[0] != 'a') return "unknown_card";
    card = id.back() - '0';
    return nullptr;
  };
  auto send = [&](int card, std::string_view value, int seconds = 0, uint32_t now = 0) -> std::string_view {
    return messages.set("card_aaaaaaaaaaaaaaa" + std::to_string(card), value, seconds, now, resolve);
  };
  assert(send(1, "start", 1, UINT32_MAX - 100) == "ok");
  assert(send(1, "new", 2, 50) == "ok");
  assert(send(2, "保留", 0, 55) == "ok");
  assert(std::string_view(messages.set("card_aaaaaaaaaaaaaaa1", "Test message", 10, 60, resolve, true)) == "message_active");
  assert(!messages.expire(1000));
  assert(messages.get(1) == "new");
  assert(messages.expire(2050));
  assert(messages.get(1).empty() && messages.get(2) == "保留");
  assert(send(2, "bad", -1) == "invalid_duration");
  assert(send(2, "", 86401) == "invalid_duration");
  assert(send(2, "\xc3") == "invalid_text");
  assert(send(2, std::string(63, 'a') + "é") == "text_too_long");
  assert(messages.get(2) == "保留");
  assert(send(2, std::string(62, 'a') + "é") == "ok");
  assert(send(2, "") == "ok" && messages.get(2).empty());
  for (int i = 0; i < 8; ++i) assert(send(i, "saved") == "ok");
  assert(send(8, "extra") == "storage_full");
  for (int i = 0; i < 10000; ++i) assert(send(0, "updated") == "ok");
  assert(messages.get(7) == "saved");
  messages.reload([](std::string_view id, CardId &card) -> const char * {
    if (id.back() != '0') return "unknown_card";
    card = 7;
    return nullptr;
  });
  assert(messages.get(0).empty() && messages.get(7) == "updated");
  messages.reload([](auto, auto &) { return "unknown_card"; });
  assert(messages.get(7).empty());
}
