#pragma once

#include "panel_config_service_validator.h"

namespace espcontrol::configuration::test {

// Model the earlier readers independently of the current release policy.
template<uint16_t WriteVersion>
class DepthOnePanelConfigPolicy final : public ConfigurationDocumentValidator {
 public:
  DepthOnePanelConfigPolicy(ConfigurationBuffer::Allocate allocate,
                            ConfigurationBuffer::Release release)
      : content_(allocate, release) {}

  bool supports_version(uint16_t version) const override { return content_.supports_version(version); }
  bool supports_write_version(uint16_t version) const override {
    return version == 1 || version == WriteVersion;
  }
  uint16_t write_version() const override { return WriteVersion; }

  bool validate(uint16_t version, const uint8_t *data, size_t size) const override {
    return content_.validate(version, data, size);
  }
  ServiceStatus validation_status(uint16_t version, const uint8_t *data, size_t size) const override {
    return content_.validation_status(version, data, size);
  }
  ServiceStatus write_validation_status(uint16_t version, const uint8_t *data, size_t size) const override {
    if (version == 2) return content_.replacement_status(2, data, size, 1);
    return content_.validation_status(version, data, size);
  }

  bool checks_replacements(uint16_t incoming) const override { return content_.checks_replacements(incoming); }
  bool replacement_needs_document(uint16_t current, uint16_t incoming) const override {
    return content_.replacement_needs_document(current, incoming);
  }
  ServiceStatus replacement_status(uint16_t current, const uint8_t *data, size_t size,
                                   uint16_t incoming) const override {
    return content_.replacement_status(current, data, size, incoming);
  }

 private:
  PanelConfigDocumentValidator content_;
};

}  // namespace espcontrol::configuration::test
