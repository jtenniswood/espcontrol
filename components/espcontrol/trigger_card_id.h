#pragma once

#include <string_view>

// The same key is carried by native and flat saved layouts. No runtime slot or
// graph index is exposed as a stable identity.
inline bool valid_trigger_card_id(std::string_view value) {
  constexpr std::string_view prefix = "trigger_";
  return value.size() == prefix.size() + 32 &&
      value.substr(0, prefix.size()) == prefix &&
      value.find_first_not_of("0123456789abcdef", prefix.size()) == std::string_view::npos;
}

// Existing entity-based push cards keep their entity-specific presentation.
inline bool uses_trigger_card_visuals(std::string_view type, std::string_view entity) {
  return type == "push" && (entity.empty() || valid_trigger_card_id(entity));
}
