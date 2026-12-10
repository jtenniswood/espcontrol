#pragma once

#include <cstdio>
#include <string>

#include "family_calendar_response.h"

namespace espcontrol::family_calendar {

constexpr size_t MAX_PAGE_HEADER_BYTES = 22;
constexpr size_t MAX_PAGE_RESPONSE_BYTES = MAX_RESPONSE_BYTES + MAX_PAGE_HEADER_BYTES;
constexpr size_t MAX_DAY_PAGES = 32;
enum class AgendaPageState : uint8_t { LOADING, READY, UNAVAILABLE, CHANGED };

struct AgendaPager {
  std::array<uint16_t, MAX_DAY_PAGES> offsets{};
  uint64_t revision{0};
  int previous_scroll{0};
  uint8_t source{0}, source_mask{0}, index{0};
  AgendaPageState state{AgendaPageState::LOADING};
  bool has_revision{false}, more{false};

  bool active() const { return source_mask != 0; }
  bool can_advance() const { return state == AgendaPageState::READY && more && index + 1u < offsets.size(); }
  bool at_limit() const { return state == AgendaPageState::READY && more && index + 1u == offsets.size(); }
  uint16_t offset() const { return offsets[index]; }

  void restart(uint8_t selected_source) {
    source = selected_source;
    index = 0;
    offsets[0] = 0;
    has_revision = more = false;
    state = AgendaPageState::LOADING;
  }

  template<typename Snapshot>
  AgendaPageState accept(std::string_view payload, uint8_t profiles, Snapshot &scratch) {
    if (payload.size() <= MAX_PAGE_HEADER_BYTES || payload.size() > MAX_PAGE_RESPONSE_BYTES ||
        payload.substr(0, 5) != "FCP1 " || payload[21] != '\n') return AgendaPageState::UNAVAILABLE;
    uint64_t incoming = 0;
    for (const char hex : payload.substr(5, 16)) {
      uint8_t digit;
      if (hex >= '0' && hex <= '9') digit = hex - '0';
      else if (hex >= 'a' && hex <= 'f') digit = hex - 'a' + 10;
      else return AgendaPageState::UNAVAILABLE;
      incoming = (incoming << 4) | digit;
    }
    if (has_revision && revision != incoming) return AgendaPageState::CHANGED;
    scratch.clear();
    const auto decoded = decode_response(payload.substr(MAX_PAGE_HEADER_BYTES), source, profiles, scratch);
    if (decoded == Coverage::MALFORMED || (decoded == Coverage::PARTIAL && !scratch.count()))
      return AgendaPageState::UNAVAILABLE;
    scratch.sort();
    revision = incoming;
    has_revision = true;
    more = decoded == Coverage::PARTIAL;
    if (more && index + 1u < offsets.size()) offsets[index + 1] = offset() + scratch.count();
    return AgendaPageState::READY;
  }
};

inline std::string agenda_page_template(uint16_t offset) {
  char prefix[28];
  std::snprintf(prefix, sizeof(prefix), "{%% set offset=%u %%}", static_cast<unsigned>(offset));
  std::string projection(prefix);
  projection += RESPONSE_TEMPLATE;
  return projection;
}

}  // namespace espcontrol::family_calendar
