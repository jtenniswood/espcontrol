#pragma once

#include <string>

#include "trigger_card_id.h"

// Included after the Home Assistant event transport is declared.
inline void ha_send_trigger_card(const std::string &label, const std::string &card_id,
                                 int slot = 0) {
  const bool has_id = valid_trigger_card_id(card_id);
  esphome::api::HomeassistantActionRequest request;
  if (!ha_action_begin(request, "esphome.push_button_pressed", true,
                       1 + (slot > 0) + has_id)) return;
  ha_action_add_data(request, "label", label.c_str());
  // The outgoing request borrows field bytes until ha_action_send returns.
  const std::string slot_value = slot > 0 ? std::to_string(slot) : std::string{};
  if (slot > 0) ha_action_add_data(request, "slot", slot_value.c_str());
  if (has_id) ha_action_add_data(request, "card_id", card_id.c_str());
  ha_action_send(request);
}
