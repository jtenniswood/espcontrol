#pragma once

#include "esphome/core/entity_base.h"
#include "esphome/core/version.h"

namespace espcontrol {

// Buffer for entity names stored in flash in recent ESPHome versions.
class EntityDisplayName {
 public:
  esphome::StringRef read(const esphome::EntityBase &entity) {
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 11, 0)
    return entity.get_name_to(this->buffer_);
#else
    return entity.get_name();
#endif
  }

 private:
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 11, 0)
  char buffer_[esphome::ENTITY_NAME_BUF_SIZE];
#endif
};

}  // namespace espcontrol
