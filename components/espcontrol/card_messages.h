#pragma once

#include <array>
#include <cstring>
#include "display_utf8_case.h"
#include "page_store.h"

namespace espcontrol::pages {

// Keep the identity across layout generations. The resolved index is only a
// cache for paint, rebuilt synchronously when the active page store changes.
class CardMessages {
 public:
  static constexpr size_t max_bytes = 64;
  static constexpr size_t capacity = 8;
  static std::string_view identity(std::string_view options) {
    while (!options.empty()) {
      const auto end = options.find(',');
      auto token = options.substr(0, end);
      if (token.substr(0, 4) == "tid=") {
        token.remove_prefix(4);
        if (token.size() == 16 &&
            token.find_first_not_of("0123456789abcdef") == std::string_view::npos)
          return token;
        return {};
      }
      if (end == std::string_view::npos) break;
      options.remove_prefix(end + 1);
    }
    return {};
  }

  bool expire(uint32_t now) {
    bool changed = false;
    for (auto &entry : entries_) {
      if (entry.card != NO_CARD && entry.duration && now - entry.start >= entry.duration) {
        entry = {};
        changed = true;
      }
    }
    return changed;
  }

  std::string_view get(CardId card) const {
    if (card != NO_CARD)
      for (const auto &entry : entries_)
        if (entry.card == card) return entry.text;
    return {};
  }

  template<class Resolve> void reload(Resolve resolve) {
    for (auto &entry : entries_)
      if (entry.card != NO_CARD && resolve(entry.id, entry.card)) entry = {};
  }

  // Resolve returns nullptr on success or a static error string.
  template<class Resolve>
  const char *set(std::string_view id, std::string_view text, int seconds, uint32_t now, Resolve resolve,
                  bool preview = false) {
    if (seconds < 0 || seconds > 86400) return "invalid_duration";
    if (text.size() > max_bytes) return "text_too_long";
    for (size_t offset = 0; offset < text.size();) {
      uint32_t point;
      size_t length;
      if (decode_utf8_codepoint(text, offset, point, length) != Utf8DecodeStatus::VALID ||
          point < 32 || point == 127) return "invalid_text";
      offset += length;
    }
    CardId card = NO_CARD;
    if (id.size() != 21 || id.substr(0, 5) != "card_") return "unknown_card";
    if (const auto *error = resolve(id.substr(5), card)) return error;
    expire(now);
    Entry *slot = nullptr;
    for (auto &entry : entries_) {
      if (entry.card == card) {
        if (preview) return "message_active";
        slot = &entry;
        break;
      }
      if (entry.card == NO_CARD) slot = &entry;
    }
    if (!slot) return text.empty() ? "ok" : "storage_full";
    *slot = {};
    if (!text.empty()) {
      std::memcpy(slot->id, id.data() + 5, 16);
      std::memcpy(slot->text, text.data(), text.size());
      slot->card = card;
      slot->start = now;
      slot->duration = uint32_t(seconds) * 1000;
    }
    return "ok";
  }

 private:
  struct Entry {
    uint32_t start{}, duration{};
    CardId card{NO_CARD};
    char id[17]{}, text[max_bytes + 1]{};
  };
  std::array<Entry, capacity> entries_{};
};

}  // namespace espcontrol::pages
