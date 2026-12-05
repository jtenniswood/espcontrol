#pragma once

#include "button_grid_card_runtime.h"
#include "button_grid_config_options.h"
#include "button_grid_contract_generated.h"
#include "panel_backup_stream.h"
#include "panel_config_document_v2.h"

namespace espcontrol::configuration {

inline bool is_ha_reference(std::string_view entity) {
  const auto dot = entity.find('.');
  return entity.size() <= 255 && dot != 0 && dot != std::string_view::npos &&
      dot + 1 < entity.size() &&
      entity.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == dot &&
      entity.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_", dot + 1) == std::string_view::npos;
}

struct PanelEntityReferenceLocation {
  std::string_view label;
  uint16_t slot;
};

struct PanelEntityReferencePath {
  // Stored leaf first so the HTTP response can write ancestors in reverse order.
  std::array<PanelEntityReferenceLocation, PANEL_CONFIG_V2_MAX_DEPTH> folders{};
  size_t folder_count{0};
};

inline PanelEntityReferencePath panel_entity_reference_path(
    const PanelConfigV2Reader &reader, uint16_t page) {
  PanelEntityReferencePath path;
  while (page != 0 && path.folder_count < path.folders.size()) {
    PanelConfigV2Record parent, folder;
    if (!reader.record(PanelConfigV2Kind::PAGE, page, &parent) ||
        !reader.record(PanelConfigV2Kind::CARD, parent.second, &folder)) break;
    path.folders[path.folder_count++] = {
        reader.string(folder.fields[size_t(PanelConfigV2Field::LABEL)]), folder.second};
    page = parent.first;
  }
  return path;
}

template<typename Emit>
bool visit_panel_entity_references(const PanelConfigV2Reader &reader, Emit emit) {
  using Field = PanelConfigV2Field;
  for (size_t i = 0; i < reader.record_count(); ++i) {
    PanelConfigV2Record card;
    if (!reader.record(i, &card)) return false;
    if (card.kind != PanelConfigV2Kind::CARD || (card.flags & PANEL_CONFIG_V2_ABSENT_IMPORT))
      continue;
    const auto label = reader.string(card.fields[size_t(Field::LABEL)]);
    const bool action_card = reader.string(card.fields[size_t(Field::TYPE)]) == "action";
    for (const auto field : {Field::ENTITY, Field::SENSOR}) {
      // Action cards use the sensor field for a service name such as script.turn_on.
      if (action_card && field == Field::SENSOR) continue;
      const auto entity = reader.entity(card.fields[size_t(field)]);
      if (is_ha_reference(entity) && !emit(card.first, card.id, card.second,
          label, field == Field::ENTITY ? "entity" : "sensor", entity))
        return false;
    }
    if (!action_card) continue;
    const std::string action(reader.entity(card.fields[size_t(Field::SENSOR)]));
    if (action == "local" || card_runtime_option_select_action(action)) continue;
    const auto state = cfg_option_value(std::string(reader.string(card.fields[size_t(Field::OPTIONS)])),
        CARD_CONTRACT_OPTION_NAME_STATE_ENTITY);
    if (is_ha_reference(state) && !emit(card.first, card.id, card.second, label, "action_state", state))
      return false;
  }
  return true;
}

}  // namespace espcontrol::configuration
