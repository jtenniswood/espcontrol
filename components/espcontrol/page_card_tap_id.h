#pragma once

#include "page_modal_admission.h"

namespace espcontrol::pages {
// The transport borrows the caller's buffer until ha_action_send returns.
// Existing backups may use %HH escapes even for valid lowercase hex digits.
struct PageCardTapId {
  char bytes[21] = "card_";

  bool parse(std::string_view options) {
    auto key = admission::encoded_option(options, "tid");
    if (key.size() < 16 || key.size() > 48) return false;
    for (size_t i = 5; i < sizeof(bytes); ++i) {
      if (key.empty()) return false;
      char ch = key.front();
      key.remove_prefix(1);
      if (ch == '%') {
        if (key.size() < 2) return false;
        const int hi = admission::hex_digit(key[0]), lo = admission::hex_digit(key[1]);
        if (hi < 0 || lo < 0) return false;
        ch = static_cast<char>(hi * 16 + lo);
        key.remove_prefix(2);
      }
      if (!(ch >= '0' && ch <= '9') && !(ch >= 'a' && ch <= 'f')) return false;
      bytes[i] = ch;
    }
    return key.empty();
  }

  std::string_view view() const { return {bytes, sizeof(bytes)}; }
};
}  // namespace espcontrol::pages
