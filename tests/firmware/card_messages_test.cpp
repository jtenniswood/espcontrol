#include "card_messages.h"
#include <cassert>
#include <string>

using namespace espcontrol::pages;
int main() {
  static_assert(sizeof(CardMessages) <= 800);
  CardMessages messages;
  int resolutions = 0;
  std::array<unsigned, 9> changes{};
  const auto changed = [&](CardId card) { ++changes.at(card); };
  const auto resolve = [&](std::string_view id, CardId &card) -> const char * {
    ++resolutions;
    if (id[0] != 'a') return "unknown_card";
    card = id.back() - '0';
    return nullptr;
  };
  auto send = [&](int card, std::string_view value, int seconds = 0, uint32_t now = 0) -> std::string_view {
    return messages.set("card_aaaaaaaaaaaaaaa" + std::to_string(card), value, seconds, now, resolve, changed);
  };
  assert(send(1, "start", 1, UINT32_MAX - 100) == "ok");
  assert(send(1, "new", 2, 50) == "ok");
  assert(send(2, "保留", 0, 55) == "ok");
  assert(std::string_view(messages.set("card_aaaaaaaaaaaaaaa1", "Test message", 10, 60, resolve, changed, true)) == "message_active");
  assert(!messages.expire(1000, changed));
  assert(messages.get(1) == "new");
  assert(messages.expire(2050, changed));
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
  const auto before = resolutions;
  changes.fill(0);
  for (int i = 0; i < 10000; ++i) assert(send(0, "updated") == "ok");
  assert(resolutions == before && changes[0] == 1);
  assert(messages.get(7) == "saved");
  messages.reload([](std::string_view id, CardId &card) -> const char * {
    if (id.back() != '0') return "unknown_card";
    card = 7;
    return nullptr;
  });
  assert(messages.get(0).empty() && messages.get(7) == "updated");
  messages.reload([](auto, auto &) { return "unknown_card"; });
  assert(messages.get(7).empty());
  changes.fill(0);
  assert(send(0, "short", 1, UINT32_MAX - 500) == "ok");
  assert(send(1, "long", 3, UINT32_MAX - 500) == "ok");
  assert(send(1, "long", 2, 0) == "ok");
  assert(!messages.expire(498, changed));
  // Even a refused preview must publish other cards expiring in this call.
  assert(std::string_view(messages.set("card_aaaaaaaaaaaaaaa1", "Test", 10, 499,
                                       resolve, changed, true)) == "message_active");
  assert(changes[0] == 2 && changes[1] == 1);
  assert(!messages.expire(1999, changed));
  assert(messages.expire(2000, changed) && changes[1] == 2);
  assert(send(1, "", 0, 2001) == "ok" && changes[1] == 2);
  assert(send(1, "long message", 1, 2002) == "ok");
  assert(send(1, "new", 0, 2010) == "ok");
  assert(!messages.expire(3002, changed) && messages.get(1) == "new");
}
