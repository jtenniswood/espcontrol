#pragma once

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
  }
  return true;
}

}  // namespace espcontrol::configuration
