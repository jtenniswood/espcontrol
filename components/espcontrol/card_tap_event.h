#pragma once

#include <charconv>

#include "page_card_tap.h"
#include "page_card_tap_id.h"

namespace espcontrol::pages {
// Match interactiveCard in the editor. A stored ID by itself never authorizes
// an informational card (including images and forecasts) to send events.
inline bool tap_card_type(std::string_view type, std::string_view mode, std::string_view precision) {
  if (type == "vacuum" || type == "lawn_mower") return mode != "status";
  if (type == "media")
    return mode == "now_playing" ? precision == "play_pause" : mode != "position" && mode != "cover_art";
  for (const auto *control : {"", "action", "alarm", "alarm_action", "climate", "climate_control",
        "cover", "fan_control", "fan_direction", "fan_oscillate", "fan_preset", "fan_switch",
        "fan_speed", "garage", "gate", "gpio_relay", "internal", "light_brightness", "light_control",
        "light_switch", "local", "lock", "option_select", "push", "screen_lock", "screensaver", "slider",
        "subpage", "timer", "webhook"})
    if (type == control) return true;
  return false;
}

inline void ha_send_card_tap(const PageStore &store, const PageCardTap &event, const char *display) {
  const auto &tap = event.origin;
  if (!store.card_tap_events() || tap.back || tap.remote || !ha_api_available()) return;
  const auto *page = store.page({tap.configuration, tap.page});
  if (!page || !page->includes_runtime_card(tap.card)) return;
  const auto *card = store.card(tap.card);
  const auto field = [&](CardField key) { return store.field(*card, key); };
  const auto type = field(CardField::TYPE);
  if (!tap_card_type(type, field(CardField::SENSOR), field(CardField::PRECISION))) return;
  PageCardTapId id;
  if (!id.parse(field(CardField::OPTIONS))) return;

  // Entity fields can also contain local identifiers, webhook URLs or trigger IDs.
  const auto entity = field(CardField::ENTITY);
  const auto dot = entity.find('.');
  const bool has_entity = type != "webhook" && type != "push" && type != "local" &&
      !(type == "action" && field(CardField::SENSOR) == "local") &&
      dot != std::string_view::npos && dot > 0 && dot + 1 < entity.size() &&
      entity.find('.', dot + 1) == std::string_view::npos &&
      entity.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.") == std::string_view::npos;
  esphome::api::HomeassistantActionRequest request;
  if (!ha_action_begin(request, "esphome.card_tapped", true, 7 + has_entity +
      (event.previous_state != nullptr) + (event.requested_state != nullptr))) return;
  char slot[5];  // Decimal uint16_t, passed with its explicit length.
  const auto end = std::to_chars(slot, slot + sizeof(slot), card->slot).ptr;
  const auto *owner = store.card(page->owner);
  const auto title = owner ? store.field(*owner, CardField::LABEL) : std::string_view("Main");
  ha_action_add_data(request, "display", display);
  ha_action_add_data(request, "card_id", id.view());
  ha_action_add_data(request, "card_type", type.empty() ? std::string_view("switch") : type);
  ha_action_add_data(request, "label", field(CardField::LABEL));
  ha_action_add_data(request, "page", title.empty() ? std::string_view("Subpage") : title);
  ha_action_add_data(request, "slot", std::string_view(slot, end - slot));
  ha_action_add_data(request, "interaction", event.interaction);
  if (event.previous_state) ha_action_add_data(request, "previous_state", event.previous_state);
  if (event.requested_state) ha_action_add_data(request, "requested_state", event.requested_state);
  if (has_entity) ha_action_add_data(request, "entity_id", entity);
  ha_action_send(request);
}
} // namespace espcontrol::pages
