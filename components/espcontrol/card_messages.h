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

  template<class Changed>
  bool expire(uint32_t now, Changed changed_card) {
    // No slot scan on idle frames. A replacement can leave an early check
    // scheduled, but never a late one. Unsigned elapsed time handles wrap.
    if (!delay_ || now - scheduled_ < delay_) return false;
    delay_ = 0;
    bool changed = false;
    for (auto &entry : entries_) {
      if (!entry.duration) continue;
      const auto elapsed = now - entry.start;
      if (elapsed < entry.duration) {
        schedule(now, entry.duration - elapsed);
      } else {
        changed_card(entry.card);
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
  template<class Resolve, class Changed>
  const char *set(std::string_view id, std::string_view text, int seconds, uint32_t now, Resolve resolve,
                  Changed changed_card, bool preview = false) {
    if (seconds < 0 || seconds > 86400) return "invalid_duration";
    if (text.size() > max_bytes) return "text_too_long";
    for (size_t offset = 0; offset < text.size();) {
      uint32_t point;
      size_t length;
      if (decode_utf8_codepoint(text, offset, point, length) != Utf8DecodeStatus::VALID ||
          point < 32 || point == 127) return "invalid_text";
      offset += length;
    }
    if (id.size() != 21 || id.substr(0, 5) != "card_") return "unknown_card";
    const auto key = id.substr(5);
    expire(now, changed_card);
    Entry *slot = nullptr;
    const auto duration = uint32_t(seconds) * 1000;
    for (auto &entry : entries_) {
      if (entry.card == NO_CARD) {
        slot = &entry;
        continue;
      }
      // reload() revalidates every cached target on configuration activation.
      if (key != entry.id) continue;
      if (preview) return "message_active";
      if (text.empty()) {
        changed_card(entry.card);
        entry = {};
        return "ok";
      }
      slot = &entry;
      break;
    }
    if (!slot || slot->card == NO_CARD) {
      CardId card = NO_CARD;
      if (const auto *error = resolve(key, card)) return error;
      if (text.empty()) return "ok";
      if (!slot) return "storage_full";
      slot->card = card;
      std::memcpy(slot->id, key.data(), key.size());
    }
    if (text != slot->text) {
      std::memcpy(slot->text, text.data(), text.size());
      slot->text[text.size()] = '\0';
      changed_card(slot->card);
    }
    slot->start = now;
    slot->duration = duration;
    if (duration) schedule(now, duration);
    return "ok";
  }

 private:
  void schedule(uint32_t now, uint32_t remaining) {
    if (!delay_ || remaining < delay_ - (now - scheduled_)) {
      scheduled_ = now;
      delay_ = remaining;
    }
  }
  uint32_t scheduled_{}, delay_{};
  struct Entry {
    uint32_t start{}, duration{};
    CardId card{NO_CARD};
    char id[17]{}, text[max_bytes + 1]{};
  };
  std::array<Entry, capacity> entries_{};
};

}  // namespace espcontrol::pages
