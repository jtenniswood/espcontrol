#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <future>
#include <string>
#include <vector>

#include "configuration_service.h"
#include "panel_config_service_validator.h"
#include "panel_config_asset_references.h"

namespace {

using namespace espcontrol::configuration;

class MemoryBackend final : public StorageBackend {
 public:
  explicit MemoryBackend(size_t capacity)
      : slots_{std::vector<uint8_t>(capacity, 0xFF),
               std::vector<uint8_t>(capacity, 0xFF)} {}

  size_t slot_capacity() const override { return slots_[0].size(); }
  bool read(uint8_t slot, size_t offset, uint8_t *output,
            size_t size) override {
    if (slot >= slots_.size() || offset > slots_[slot].size() ||
        size > slots_[slot].size() - offset) {
      return false;
    }
    if (size > 0) std::memcpy(output, slots_[slot].data() + offset, size);
    return true;
  }
  bool write(uint8_t slot, size_t offset, const uint8_t *data,
             size_t size) override {
    ++write_calls;
    if (fail_writes_ || slot >= slots_.size() ||
        offset > slots_[slot].size() ||
        size > slots_[slot].size() - offset) {
      return false;
    }
    if (size > 0) std::memcpy(slots_[slot].data() + offset, data, size);
    return true;
  }
  bool sync() override { return !fail_sync_; }
  StoreStatus sync_failure() const override { return sync_failure_; }
  void fail_sync(StoreStatus value) { fail_sync_ = true; sync_failure_ = value; }
  void allow_sync() { fail_sync_ = false; }
  void fail_writes(bool value) { fail_writes_ = value; }
  size_t write_calls{0};

private:
  std::array<std::vector<uint8_t>, CONFIGURATION_SLOT_COUNT> slots_;
  bool fail_writes_{false}, fail_sync_{false};
  StoreStatus sync_failure_{StoreStatus::SYNC_FAILED};
};

class FakeLegacy final : public LegacyConfigurationAdapter {
 public:
  LegacyLoadResult load(uint8_t *output, size_t output_capacity) override {
    ++load_calls;
    if (read_failed) return {LegacyStatus::READ_FAILED, version, value.size()};
    if (value.empty()) return {LegacyStatus::EMPTY, version, 0};
    if (value.size() > output_capacity) {
      return {LegacyStatus::BUFFER_TOO_SMALL, version, value.size()};
    }
    std::copy(value.begin(), value.end(), output);
    return {LegacyStatus::OK, version, value.size()};
  }

  LegacyLoadResult merge(uint16_t document_version, const uint8_t *native,
                         size_t size, uint8_t *output, size_t capacity,
                         bool *changed) override {
    if (read_failed || version != document_version)
      return {LegacyStatus::READ_FAILED, version, 0};
    if (value.size() > capacity)
      return {LegacyStatus::BUFFER_TOO_SMALL, version, value.size()};
    *changed = value.size() != size ||
               (size && std::memcmp(value.data(), native, size) != 0);
    std::copy(value.begin(), value.end(), output);
    return {LegacyStatus::OK, version, value.size()};
  }

  bool publish(uint16_t document_version, const uint8_t *document,
               size_t size) override {
    ++publish_calls;
    published.assign(document, document + size);
    published_version = document_version;
    if (on_publish)
      on_publish();
    return !publish_failed;
  }

  bool mirror(uint16_t document_version, const uint8_t *document,
              size_t document_size) override {
    ++mirror_calls;
    if(on_mirror)on_mirror();
    mirrored_version = document_version;
    mirrored.assign(document, document + document_size);
    return !mirror_failed;
  }

  std::vector<uint8_t> value;
  std::vector<uint8_t> mirrored, published;
  std::function<void()> on_publish,on_mirror;
  size_t publish_calls{0};
  uint16_t published_version{0};
  bool publish_failed{false};
  uint16_t version{CURRENT_CONFIGURATION_DOCUMENT_VERSION};
  uint16_t mirrored_version{0};
  size_t load_calls{0};
  size_t mirror_calls{0};
  bool read_failed{false};
  bool mirror_failed{false};
};

class FakeRuntime final : public ConfigurationRuntimeAdapter {
 public:
  bool prepare(uint16_t, const uint8_t *, size_t) override {
    ++prepare_calls;
    has_prepared = true;
    return !prepare_failed;
  }
  void discard_prepared() override {
    ++discard_calls;
    has_prepared = false;
  }
  bool activate_prepared(uint32_t generation, uint16_t version,
                         const uint8_t *document, size_t size) override {
    if (!has_prepared) return false;
    applied_generation = generation;
    return apply(version, document, size);
  }
  bool apply(uint16_t document_version, const uint8_t *document,
             size_t document_size) override {
    ++apply_calls;
    applied_version = document_version;
    applied.assign(document, document + document_size);
    return !apply_failed;
  }

  std::vector<uint8_t> applied;
  uint16_t applied_version{0};
  size_t apply_calls{0};
  bool apply_failed{false};
  bool prepare_failed{false};
  bool has_prepared{false};
  size_t prepare_calls{0};
  size_t discard_calls{0};
  uint32_t applied_generation{0};
};

std::vector<uint8_t> bytes(const char *value) {
  return std::vector<uint8_t>(value, value + std::strlen(value));
}

std::vector<uint8_t> panel_config_document(bool include_button = true) {
  std::array<uint8_t, 128> buffer{};
  PanelConfigWriter writer(buffer.data(), buffer.size());
  if (writer.begin() != PanelConfigStatus::OK ||
      writer.append_device_profile(
          reinterpret_cast<const uint8_t *>("esp32-p4-86"), 11) !=
          PanelConfigStatus::OK ||
      (include_button &&
       writer.append_button(1, reinterpret_cast<const uint8_t *>("light.kitchen"),
                            13) != PanelConfigStatus::OK)) {
    return {};
  }
  size_t document_size = 0;
  if (writer.finish(&document_size) != PanelConfigStatus::OK) return {};
  return {buffer.begin(), buffer.begin() + document_size};
}

bool legacy_is_imported_once() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  legacy.value = bytes("legacy-document");
  ConfigurationService service(store, legacy);
  std::array<uint8_t, 64> output{};
  const ServiceLoadResult imported = service.load(output.data(), output.size());
  if (!imported.ok() || !imported.imported_legacy() ||
      imported.generation != 1 || legacy.load_calls != 1 ||
      !std::equal(legacy.value.begin(), legacy.value.end(), output.begin())) {
    return false;
  }

  legacy.value.clear();
  output.fill(0);
  const ServiceLoadResult loaded = service.load(output.data(), output.size());
  const std::vector<uint8_t> expected = bytes("legacy-document");
  return loaded.status == ServiceStatus::OK && loaded.generation == 1 &&
         legacy.load_calls == 1 &&
         std::equal(expected.begin(), expected.end(), output.begin());
}

bool partial_migration_refreshes_the_native_shadow() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  legacy.value = bytes("initial-editor-document");
  ConfigurationService service(store, legacy);
  std::array<uint8_t, 64> output{};
  if (!service.load(output.data(), output.size()).imported_legacy()) {
    return false;
  }

  legacy.value = bytes("updated-editor-document");
  const ServiceLoadResult refreshed =
      service.refresh_legacy_shadow(output.data(), output.size());
  if (refreshed.status != ServiceStatus::SYNCED_LEGACY ||
      refreshed.generation != 2 || legacy.mirror_calls != 0) {
    return false;
  }

  output.fill(0);
  const ServiceLoadResult loaded = service.load(output.data(), output.size());
  return loaded.status == ServiceStatus::OK && loaded.generation == 2 &&
         std::equal(legacy.value.begin(), legacy.value.end(), output.begin());
}

bool failed_legacy_mirror_keeps_the_native_save_durable() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  legacy.mirror_failed = true;
  ConfigurationService service(store, legacy);
  const std::vector<uint8_t> expected = bytes("new-document");
  const ServiceSaveResult saved =
      service.save_current(expected.data(), expected.size());
  if (saved.status != ServiceStatus::LEGACY_MIRROR_FAILED ||
      !saved.durable() || saved.generation != 1 || legacy.mirror_calls != 1) {
    return false;
  }

  std::array<uint8_t, 64> output{};
  const ServiceLoadResult loaded = service.load(output.data(), output.size());
  return loaded.ok() && loaded.generation == 1 &&
         std::equal(expected.begin(), expected.end(), output.begin());
}

bool failed_durable_save_never_updates_legacy() {
  MemoryBackend backend(256);
  backend.fail_writes(true);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  ConfigurationService service(store, legacy);
  const std::vector<uint8_t> expected = bytes("must-not-mirror");
  const ServiceSaveResult saved =
      service.save_current(expected.data(), expected.size());
  return saved.status == ServiceStatus::STORE_FAILED && !saved.durable() &&
         legacy.mirror_calls == 0;
}

bool storage_capacity_rejection_discards_prepared_runtime_without_publishing() {
  for (const bool conditional : {false, true}) {
    for (const auto failure : {StoreStatus::STORAGE_FULL, StoreStatus::SYNC_FAILED}) {
      MemoryBackend backend(256); ConfigurationStore store(backend);
      FakeLegacy legacy; FakeRuntime runtime;
      ConfigurationService service(store, legacy); service.set_runtime_adapter(&runtime);
      const auto old = bytes("accepted"), next = bytes("larger-candidate");
      if (!service.save_current(old.data(), old.size()).ok()) return false;
      backend.fail_sync(failure);
      const auto rejected = conditional
          ? service.save_if_generation(1, CURRENT_CONFIGURATION_DOCUMENT_VERSION, next.data(), next.size())
          : service.save_current(next.data(), next.size());
      if (rejected.status != (failure == StoreStatus::STORAGE_FULL
                                 ? ServiceStatus::CAPACITY_EXCEEDED : ServiceStatus::STORE_FAILED) ||
          rejected.store_status != failure || rejected.durable() ||
          runtime.apply_calls != 1 || runtime.applied != old || runtime.has_prepared ||
          legacy.mirror_calls != 1 || legacy.publish_calls != 1 || legacy.mirrored != old)
        return false;
      std::array<uint8_t, 64> loaded{};
      const auto current = service.load(loaded.data(), loaded.size());
      if (!current.ok() || current.generation != 1 ||
          !std::equal(old.begin(), old.end(), loaded.begin())) return false;
      backend.allow_sync();
      const auto retried = service.save_if_generation(1, CURRENT_CONFIGURATION_DOCUMENT_VERSION,
                                                      next.data(), next.size());
      if (!retried.ok() || retried.generation != 2 || runtime.applied != next ||
          legacy.mirrored != next) return false;
    }
  }
  return true;
}

bool successful_save_dual_writes() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  ConfigurationService service(store, legacy);
  const std::vector<uint8_t> expected = bytes("dual-write");
  const ServiceSaveResult saved =
      service.save_current(expected.data(), expected.size());
  return saved.ok() && saved.generation == 1 && legacy.mirror_calls == 1 &&
         legacy.mirrored_version == CURRENT_CONFIGURATION_DOCUMENT_VERSION &&
         legacy.mirrored == expected;
}

bool successful_save_updates_the_native_runtime() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  FakeRuntime runtime;
  ConfigurationService service(store, legacy);
  service.set_runtime_adapter(&runtime);
  const std::vector<uint8_t> expected = bytes("live-native-document");
  const ServiceSaveResult saved =
      service.save_current(expected.data(), expected.size());
  return saved.ok() && runtime.apply_calls == 1 &&
         runtime.applied_version == CURRENT_CONFIGURATION_DOCUMENT_VERSION &&
         runtime.applied == expected;
}

bool stored_document_can_be_applied_to_the_runtime_atomically() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  FakeRuntime runtime;
  ConfigurationService service(store, legacy);
  service.set_runtime_adapter(&runtime);
  const std::vector<uint8_t> expected = bytes("boot-native-document");
  if (!service.save_current(expected.data(), expected.size()).ok()) {
    return false;
  }

  std::array<uint8_t, 64> output{};
  const ServiceLoadResult loaded =
      service.load_and_apply_runtime(output.data(), output.size());
  return loaded.ok() && loaded.generation == 1 && runtime.apply_calls == 2 &&
         runtime.applied_version == CURRENT_CONFIGURATION_DOCUMENT_VERSION &&
         runtime.applied == expected &&
         std::equal(expected.begin(), expected.end(), output.begin());
}

bool runtime_is_updated_even_if_the_legacy_mirror_fails() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  legacy.mirror_failed = true;
  FakeRuntime runtime;
  ConfigurationService service(store, legacy);
  service.set_runtime_adapter(&runtime);
  const std::vector<uint8_t> expected = bytes("durable-native-document");
  const ServiceSaveResult saved =
      service.save_current(expected.data(), expected.size());
  return saved.status == ServiceStatus::LEGACY_MIRROR_FAILED &&
         saved.durable() && runtime.apply_calls == 1 &&
         runtime.applied == expected;
}

bool read_import_only_preserves_upgrade_import_without_legacy_writes() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  FakeRuntime runtime;
  ConfigurationService service(
      store, legacy, nullptr, nullptr, 0,
      LegacyConfigurationMode::READ_IMPORT_ONLY);
  service.set_runtime_adapter(&runtime);
  const std::vector<uint8_t> expected = bytes("native-only-save");
  if (!service.save_current(expected.data(), expected.size()).ok() ||
      service.legacy_writes_enabled() || legacy.mirror_calls != 0 ||
      runtime.apply_calls != 1 || runtime.applied != expected) {
    return false;
  }
  legacy.value = bytes("older-legacy-value");
  std::array<uint8_t, 64> output{};
  const ServiceLoadResult native = service.load(output.data(), output.size());
  if (!native.ok() || native.document_size != expected.size() ||
      !std::equal(expected.begin(), expected.end(), output.begin())) {
    return false;
  }

  MemoryBackend upgrade_backend(256);
  ConfigurationStore upgrade_store(upgrade_backend);
  FakeLegacy upgrade_legacy;
  upgrade_legacy.value = bytes("upgrade-legacy-value");
  ConfigurationService upgrade_service(
      upgrade_store, upgrade_legacy, nullptr, nullptr, 0,
      LegacyConfigurationMode::READ_IMPORT_ONLY);
  output.fill(0);
  const ServiceLoadResult imported =
      upgrade_service.load(output.data(), output.size());
  return imported.imported_legacy() && upgrade_legacy.mirror_calls == 0;
}

bool native_only_ignores_legacy_storage_and_preserves_native_rollback() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  legacy.value = bytes("old-layout");
  FakeRuntime runtime;
  PanelConfigDocumentValidator validator;
  ConfigurationService native(store, legacy, &validator, nullptr, 0,
                              LegacyConfigurationMode::NATIVE_ONLY);

  std::array<uint8_t, 64> output{};
  if (native.load(output.data(), output.size()).status != ServiceStatus::EMPTY ||
      native.refresh_legacy_shadow(output.data(), output.size()).status != ServiceStatus::EMPTY ||
      legacy.load_calls != 0) return false;

  const auto defaults = panel_config_document(false);
  if (defaults.empty() ||
      !native.save_if_generation(0, PANEL_CONFIG_DOCUMENT_VERSION,
                                 defaults.data(), defaults.size()).ok()) return false;
  const auto initial = native.load(output.data(), output.size());
  if (!initial.ok() || initial.generation != 1 ||
      initial.document_size != defaults.size() ||
      !std::equal(defaults.begin(), defaults.end(), output.begin())) return false;

  native.set_runtime_adapter(&runtime);
  const auto layout = panel_config_document();
  if (!native.save_if_generation(initial.generation, PANEL_CONFIG_DOCUMENT_VERSION,
                                 layout.data(), layout.size()).ok() ||
      runtime.applied != layout || legacy.mirror_calls != 0) return false;

  ConfigurationService rollback(store, legacy, nullptr, nullptr, 0,
                                LegacyConfigurationMode::READ_IMPORT_ONLY);
  const auto loaded = rollback.load(output.data(), output.size());
  return loaded.status == ServiceStatus::OK && loaded.generation == 2 &&
         loaded.document_size == layout.size() &&
         std::equal(layout.begin(), layout.end(), output.begin()) &&
         legacy.load_calls == 0;
}

bool conditional_save_rejects_a_stale_generation() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  ConfigurationService service(store, legacy);
  const std::vector<uint8_t> first = bytes("first-document");
  const std::vector<uint8_t> second = bytes("second-document");
  if (!service.save_current(first.data(), first.size()).ok()) return false;

  const ServiceSaveResult rejected = service.save_if_generation(
      0, CURRENT_CONFIGURATION_DOCUMENT_VERSION, second.data(), second.size());
  if (rejected.status != ServiceStatus::GENERATION_CONFLICT ||
      rejected.store_status != StoreStatus::GENERATION_CONFLICT ||
      rejected.generation != 1 || legacy.mirror_calls != 1) {
    return false;
  }

  const ServiceSaveResult saved = service.save_if_generation(
      1, CURRENT_CONFIGURATION_DOCUMENT_VERSION, second.data(), second.size());
  std::array<uint8_t, 64> output{};
  const ServiceLoadResult loaded = service.load(output.data(), output.size());
  return saved.ok() && saved.generation == 2 && legacy.mirror_calls == 2 &&
         loaded.ok() && loaded.generation == 2 &&
         std::equal(second.begin(), second.end(), output.begin());
}

bool version_and_buffer_failures_are_explicit() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  ConfigurationService service(store, legacy);
  const std::vector<uint8_t> expected = bytes("versioned-document");
  if (service.save(CURRENT_CONFIGURATION_DOCUMENT_VERSION + 1,
                   expected.data(), expected.size()).status !=
      ServiceStatus::UNSUPPORTED_VERSION) {
    return false;
  }
  if (!service.save_current(expected.data(), expected.size()).ok()) return false;
  std::array<uint8_t, 2> output{};
  const ServiceLoadResult loaded = service.load(output.data(), output.size());
  return loaded.status == ServiceStatus::BUFFER_TOO_SMALL &&
         loaded.document_size == expected.size();
}

bool malformed_store_document_is_not_treated_as_legacy() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  legacy.value = bytes("legacy-fallback");
  const std::vector<uint8_t> malformed = bytes("not-a-versioned-document");
  if (!store.commit(malformed.data(), malformed.size()).ok()) return false;
  ConfigurationService service(store, legacy);
  std::array<uint8_t, 64> output{};
  const ServiceLoadResult loaded = service.load(output.data(), output.size());
  return loaded.status == ServiceStatus::INVALID_DOCUMENT &&
         legacy.load_calls == 0;
}

bool panel_config_validator_protects_the_atomic_store() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  PanelConfigDocumentValidator validator;
  ConfigurationService service(store, legacy, &validator);
  const std::vector<uint8_t> invalid = bytes("not-a-panel-config");
  const ServiceSaveResult rejected =
      service.save_current(invalid.data(), invalid.size());
  if (rejected.status != ServiceStatus::INVALID_DOCUMENT ||
      legacy.mirror_calls != 0) {
    return false;
  }

  const std::vector<uint8_t> expected = panel_config_document();
  if (expected.empty()) return false;
  const ServiceSaveResult saved =
      service.save_current(expected.data(), expected.size());
  if (!saved.ok() || legacy.mirrored != expected) return false;

  std::array<uint8_t, 128> output{};
  const ServiceLoadResult loaded = service.load(output.data(), output.size());
  return loaded.ok() && loaded.document_size == expected.size() &&
         std::equal(expected.begin(), expected.end(), output.begin());
}

bool panel_config_validator_rejects_invalid_stored_documents() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  const std::vector<uint8_t> invalid = bytes("not-a-panel-config");
  ConfigurationService compatibility_service(store, legacy);
  if (!compatibility_service.save_current(invalid.data(), invalid.size()).ok()) {
    return false;
  }

  PanelConfigDocumentValidator validator;
  ConfigurationService service(store, legacy, &validator);
  std::array<uint8_t, 64> output{};
  const ServiceLoadResult loaded = service.load(output.data(), output.size());
  return loaded.status == ServiceStatus::INVALID_DOCUMENT &&
         loaded.generation == 1 && legacy.load_calls == 0;
}

bool panel_config_validator_rejects_invalid_legacy_imports() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  legacy.value = bytes("not-a-panel-config");
  PanelConfigDocumentValidator validator;
  ConfigurationService service(store, legacy, &validator);
  std::array<uint8_t, 64> output{};
  if (service.load(output.data(), output.size()).status !=
      ServiceStatus::INVALID_DOCUMENT) {
    return false;
  }

  ConfigurationService compatibility_service(store, legacy);
  return compatibility_service.load(output.data(), output.size()).status ==
         ServiceStatus::IMPORTED_LEGACY;
}

bool failed_preparation_does_not_publish_or_mirror() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  FakeRuntime runtime;
  ConfigurationService service(store, legacy);
  service.set_runtime_adapter(&runtime);
  const auto original = bytes("original");
  if (!service.save_current(original.data(), original.size()).ok()) return false;
  runtime.prepare_failed = true;
  const auto replacement = bytes("replacement");
  const auto rejected = service.save_if_generation(1, 1,
      replacement.data(), replacement.size());
  if (rejected.status != ServiceStatus::RUNTIME_PREPARE_FAILED ||
      rejected.durable() || runtime.applied != original ||
      runtime.applied_generation != 1 || legacy.mirror_calls != 1 ||
      runtime.has_prepared || runtime.discard_calls != 2) return false;
  std::array<uint8_t, 64> output{};
  const auto loaded = service.load(output.data(), output.size());
  if (!loaded.ok() || loaded.generation != 1 || loaded.document_size != original.size() ||
      !std::equal(original.begin(), original.end(), output.begin())) return false;
  const auto unconditional = service.save_current(replacement.data(), replacement.size());
  if (unconditional.status != ServiceStatus::RUNTIME_PREPARE_FAILED ||
      unconditional.durable() || runtime.apply_calls != 1 || legacy.mirror_calls != 1 ||
      runtime.has_prepared || runtime.discard_calls != 3) return false;
  const auto boot = service.load_and_apply_runtime(output.data(), output.size());
  return boot.status == ServiceStatus::RUNTIME_PREPARE_FAILED &&
      runtime.apply_calls == 1 && !runtime.has_prepared;
}

bool failed_commit_and_conflict_discard_staged_resources() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  FakeRuntime runtime;
  ConfigurationService service(store, legacy);
  service.set_runtime_adapter(&runtime);
  const auto original = bytes("original");
  if (!service.save_current(original.data(), original.size()).ok()) return false;
  const auto replacement = bytes("replacement");
  auto rejected = service.save_if_generation(0, 1, replacement.data(), replacement.size());
  if (rejected.status != ServiceStatus::GENERATION_CONFLICT ||
      runtime.applied != original || runtime.apply_calls != 1 ||
      runtime.has_prepared || runtime.discard_calls != 2) return false;
  backend.fail_writes(true);
  rejected = service.save_current(replacement.data(), replacement.size());
  return rejected.status == ServiceStatus::STORE_FAILED && !rejected.durable() &&
      runtime.applied == original && runtime.apply_calls == 1 &&
      !runtime.has_prepared && runtime.discard_calls == 3 && legacy.mirror_calls == 1;
}

bool activation_failure_remains_durable() {
  MemoryBackend backend(256);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  FakeRuntime runtime;
  runtime.apply_failed = true;
  ConfigurationService service(store, legacy);
  service.set_runtime_adapter(&runtime);
  const auto replacement = bytes("replacement");
  const auto saved = service.save_current(replacement.data(), replacement.size());
  if (saved.status != ServiceStatus::RUNTIME_APPLY_FAILED || !saved.durable() ||
      runtime.has_prepared || legacy.mirror_calls != 1) return false;
  runtime.apply_failed = false;
  std::array<uint8_t, 64> output{};
  return service.load_and_apply_runtime(output.data(), output.size()).ok() &&
      runtime.applied_generation == saved.generation && runtime.applied == replacement;
}

bool compatibility_edits_use_prepared_runtime_transaction() {
  MemoryBackend backend(512);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  FakeRuntime runtime;
  std::array<uint8_t, 512> scratch{}, output{};
  ConfigurationService service(store, legacy, nullptr, scratch.data(),
                               scratch.size());
  service.set_runtime_adapter(&runtime);
  legacy.value = bytes("original");
  auto loaded = service.load_and_apply_runtime(output.data(), output.size());
  if (!loaded.ok() || runtime.apply_calls != 1)
    return false;
  const auto original_generation = loaded.generation;
  // Repeated theme/orientation refreshes are no-ops, including storage writes.
  loaded = service.synchronize_legacy_runtime(output.data(), output.size());
  if (!loaded.ok() || loaded.generation != original_generation ||
      runtime.prepare_calls != 1)
    return false;
  legacy.value = bytes("edited");
  runtime.prepare_failed = true;
  loaded = service.synchronize_legacy_runtime(output.data(), output.size());
  if (loaded.status != ServiceStatus::RUNTIME_PREPARE_FAILED ||
      runtime.applied != bytes("original") || runtime.has_prepared ||
      legacy.mirror_calls)
    return false;
  const auto unchanged = service.load(output.data(), output.size());
  if (!unchanged.ok() || unchanged.generation != original_generation ||
      output[0] != 'o')
    return false;
  runtime.prepare_failed = false;
  backend.fail_writes(true);
  loaded = service.synchronize_legacy_runtime(output.data(), output.size());
  if (loaded.status != ServiceStatus::STORE_FAILED ||
      runtime.applied != bytes("original") || legacy.mirror_calls)
    return false;
  backend.fail_writes(false);
  loaded = service.synchronize_legacy_runtime(output.data(), output.size());
  if (!loaded.ok() || loaded.generation != original_generation + 1 ||
      runtime.applied != legacy.value || legacy.mirror_calls != 1 ||
      runtime.apply_calls != 2)
    return false;
  // A subsequent native save wins before the next queued edit refresh.
  const auto browser = bytes("new browser save");
  if (!service.save_current(browser.data(), browser.size()).ok())
    return false;
  legacy.value = browser; // Production publication updates text before mirror.
  const auto prepared = runtime.prepare_calls;
  loaded = service.synchronize_legacy_runtime(output.data(), output.size());
  if (!loaded.ok() || runtime.prepare_calls != prepared ||
      runtime.applied != browser)
    return false;
  legacy.read_failed = true;
  if (service.synchronize_legacy_runtime(output.data(), output.size()).status !=
      ServiceStatus::LEGACY_READ_FAILED)
    return false;
  return service.synchronize_legacy_runtime(scratch.data(), scratch.size())
             .status == ServiceStatus::INVALID_ARGUMENT;
}

bool compatibility_publication_is_separate_from_runtime_activation() {
  MemoryBackend backend(512);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  FakeRuntime runtime;
  ConfigurationService service(store, legacy);
  service.set_runtime_adapter(&runtime);
  const auto document = bytes("committed native document");
  bool published_after_activation = false;
  legacy.on_publish = [&] {
    published_after_activation =
        runtime.apply_calls == 1 && runtime.applied == document;
  };
  legacy.publish_failed = true;
  legacy.mirror_failed = true;
  const auto saved =
      service.save_if_generation(0, 1, document.data(), document.size());
  if (saved.status != ServiceStatus::LEGACY_MIRROR_FAILED || !saved.durable() ||
      !published_after_activation || legacy.publish_calls != 1 ||
      legacy.mirror_calls != 1 || runtime.has_prepared ||
      legacy.published != document)
    return false;
  legacy.on_publish = {};
  std::array<uint8_t, 512> output{};
  auto loaded = service.load(output.data(), output.size());
  if (!loaded.ok() || loaded.generation != saved.generation ||
      legacy.publish_calls != 1)
    return false;
  // Startup publication failure is a compatibility failure, after the same
  // durable generation has been activated. Reboot must not import old text.
  legacy.value = bytes("partially published/stale compatibility value");
  const auto blocked =
      service.synchronize_legacy_runtime(output.data(), output.size());
  if (blocked.status != ServiceStatus::LEGACY_MIRROR_FAILED ||
      blocked.generation != saved.generation || runtime.apply_calls != 1 ||
      runtime.applied != document || legacy.publish_calls != 1)
    return false;
  loaded = service.load_and_apply_runtime(output.data(), output.size());
  if (loaded.status != ServiceStatus::LEGACY_MIRROR_FAILED ||
      loaded.generation != saved.generation || runtime.apply_calls != 2 ||
      runtime.applied != document || legacy.published != document)
    return false;
  legacy.publish_failed = false;
  if (!service.load_and_apply_runtime(output.data(), output.size()).ok() ||
      legacy.publish_calls != 3)
    return false;
  runtime.prepare_failed = true;
  const auto replacement = bytes("replacement");
  auto rejected = service.save_current(replacement.data(), replacement.size());
  if (rejected.status != ServiceStatus::RUNTIME_PREPARE_FAILED ||
      legacy.publish_calls != 3 || legacy.mirror_calls != 1)
    return false;
  runtime.prepare_failed = false;
  backend.fail_writes(true);
  rejected = service.save_current(replacement.data(), replacement.size());
  if (rejected.status != ServiceStatus::STORE_FAILED ||
      legacy.publish_calls != 3 || legacy.mirror_calls != 1)
    return false;
  backend.fail_writes(false);
  rejected =
      service.save_if_generation(0, 1, replacement.data(), replacement.size());
  return rejected.status == ServiceStatus::GENERATION_CONFLICT &&
         legacy.publish_calls == 3 && legacy.mirror_calls == 1 &&
         runtime.applied == document;
}

bool import_only_still_publishes_live_compatibility_values() {
  MemoryBackend backend(512);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  FakeRuntime runtime;
  ConfigurationService service(store, legacy, nullptr, nullptr, 0,
                               LegacyConfigurationMode::READ_IMPORT_ONLY);
  service.set_runtime_adapter(&runtime);
  const auto value = bytes("native-only persistence");
  const auto saved = service.save_current(value.data(), value.size());
  return saved.ok() && legacy.publish_calls == 1 && legacy.mirror_calls == 0 &&
         legacy.published == value && runtime.applied == value;
}

struct BufferProbe {
  size_t calls{0}, releases{0}, live{0}, peak{0}, fail_on{0};
  static BufferProbe state;
  static uint8_t *allocate(size_t size) {
    auto &s = state;
    if (++s.calls == s.fail_on)
      return nullptr;
    auto *memory = static_cast<uint8_t *>(std::malloc(size));
    if (memory) {
      ++s.live;
      s.peak = std::max(s.peak, s.live);
    }
    return memory;
  }
  static void release(uint8_t *memory) {
    ++state.releases;
    --state.live;
    std::free(memory);
  }
};
BufferProbe BufferProbe::state{};

bool transient_service_buffers_release_and_fail_before_publication() {
  BufferProbe::state = {};
  auto &buffers = BufferProbe::state;
  MemoryBackend backend(40960);
  ConfigurationStore store(backend);
  FakeLegacy legacy;
  FakeRuntime runtime;
  ConfigurationService service(store, legacy);
  service.set_buffer_allocator(BufferProbe::allocate, BufferProbe::release);
  service.set_runtime_adapter(&runtime);
  std::array<uint8_t, 40960> output{};
  legacy.value = bytes("original");
  auto loaded = service.load_and_apply_runtime(output.data(), output.size());
  if (!loaded.ok() || buffers.live || buffers.peak != 1 ||
      runtime.applied != legacy.value)
    return false;
  auto generation = loaded.generation;
  auto writes = backend.write_calls;
  auto publications = legacy.publish_calls;
  auto mirrors = legacy.mirror_calls;
  const auto replacement = bytes("replacement");

  // Loading, encoding a prepared save, and both forms of legacy refresh must
  // leave durable bytes, the active runtime and compatibility views untouched
  // when their next temporary buffer cannot be reserved.
  buffers.fail_on = buffers.calls + 1;
  loaded = service.load(output.data(), output.size());
  if (loaded.status != ServiceStatus::ALLOCATION_FAILED || buffers.live ||
      backend.write_calls != writes)
    return false;
  buffers.fail_on = buffers.calls + 1;
  const auto failed = service.save_if_generation(
      generation, 1, replacement.data(), replacement.size());
  if (failed.status != ServiceStatus::ALLOCATION_FAILED ||
      failed.store_status != StoreStatus::ALLOCATION_FAILED ||
      failed.durable() || runtime.has_prepared || buffers.live ||
      backend.write_calls != writes || legacy.publish_calls != publications ||
      legacy.mirror_calls != mirrors || runtime.applied != bytes("original"))
    return false;
  buffers.fail_on = 0;
  legacy.value = replacement;
  for (size_t step = 1; step <= 3; ++step) {
    buffers.fail_on = buffers.calls + step;
    loaded = service.synchronize_legacy_runtime(output.data(), output.size());
    if (loaded.status != ServiceStatus::ALLOCATION_FAILED || buffers.live ||
        runtime.has_prepared || backend.write_calls != writes ||
        runtime.applied != bytes("original") ||
        legacy.publish_calls != publications || legacy.mirror_calls != mirrors)
      return false;
  }
  buffers.fail_on = buffers.calls + 1;
  if (service.refresh_legacy_shadow(output.data(), output.size()).status !=
          ServiceStatus::ALLOCATION_FAILED ||
      buffers.live || backend.write_calls != writes)
    return false;
  buffers.fail_on = 0;
  loaded = service.load(output.data(), output.size());
  if (!loaded.ok() || loaded.generation != generation ||
      std::memcmp(output.data(), "original", loaded.document_size) != 0)
    return false;

  // Success, no-op refresh, conflicts, store errors and mirror failures all
  // release scratch. Repeated operations cannot retain old allocation peaks.
  for (size_t cycle = 0; cycle < 25; ++cycle) {
    legacy.value = bytes(cycle % 2 ? "original" : "replacement");
    loaded = service.synchronize_legacy_runtime(output.data(), output.size());
    if (!loaded.ok() || buffers.live || runtime.applied != legacy.value)
      return false;
    generation = loaded.generation;
    if (service.synchronize_legacy_runtime(output.data(), output.size())
                .generation != generation ||
        buffers.live)
      return false;
    if (service.save_if_generation(0, 1, replacement.data(), replacement.size())
                .status != ServiceStatus::GENERATION_CONFLICT ||
        buffers.live || runtime.has_prepared)
      return false;
    backend.fail_writes(true);
    if (service.save_current(replacement.data(), replacement.size()).status !=
            ServiceStatus::STORE_FAILED ||
        buffers.live || runtime.has_prepared)
      return false;
    backend.fail_writes(false);
  }
  legacy.mirror_failed = true;
  const auto durable =
      service.save_current(replacement.data(), replacement.size());
  if (durable.status != ServiceStatus::LEGACY_MIRROR_FAILED ||
      !durable.durable() || buffers.live || buffers.peak != 1)
    return false;
  loaded = service.load_and_apply_runtime(output.data(), output.size());
  if (!loaded.ok() || loaded.generation != durable.generation || buffers.live ||
      runtime.applied != replacement)
    return false;

  // Refreshing an old legacy-only shadow also releases its read scratch
  // before encoding a changed document.
  legacy.mirror_failed = false;
  legacy.value = bytes("shadow replacement");
  const auto shadow =
      service.refresh_legacy_shadow(output.data(), output.size());
  if (shadow.status != ServiceStatus::SYNCED_LEGACY || buffers.live ||
      buffers.peak != 1)
    return false;

  // Explicit borrowed scratch remains compatible and never uses the allocator.
  std::array<uint8_t, 40960> borrowed{};
  ConfigurationService borrowed_service(store, legacy, nullptr, borrowed.data(),
                                        borrowed.size());
  borrowed_service.set_buffer_allocator(BufferProbe::allocate,
                                        BufferProbe::release);
  const auto calls = buffers.calls;
  buffers.fail_on = calls + 1;
  if (!borrowed_service.load(output.data(), output.size()).ok() ||
      buffers.calls != calls ||
      !borrowed_service.save_current(replacement.data(), replacement.size())
           .ok() ||
      buffers.calls != calls || buffers.live)
    return false;
  buffers.fail_on = 0;

  // A failed empty-store import must also remain empty and retry normally.
  MemoryBackend empty_backend(512);
  ConfigurationStore empty_store(empty_backend);
  FakeLegacy import_legacy;
  import_legacy.value = bytes("legacy import");
  ConfigurationService importing(empty_store, import_legacy);
  importing.set_buffer_allocator(BufferProbe::allocate, BufferProbe::release);
  buffers.fail_on =
      buffers.calls + 2; // read scratch succeeds, import encoding fails
  if (importing.load(output.data(), output.size()).status !=
          ServiceStatus::ALLOCATION_FAILED ||
      buffers.live || empty_backend.write_calls)
    return false;
  buffers.fail_on = 0;
  loaded = importing.load(output.data(), output.size());
  return loaded.imported_legacy() && loaded.generation == 1 &&
         buffers.live == 0 && buffers.peak == 1;
}

bool image_reference_transform_preserves_shared_graph_strings() {
  using Kind = PanelConfigV2Kind;
  std::array<uint8_t, 1024> document{};
  std::array<uint64_t, 20> workspace{};
  PanelConfigV2Writer writer(document.data(), document.size());
  PanelConfigV2Record profile;
  profile.text = "panel-native";
  PanelConfigV2Record root;
  root.kind = Kind::PAGE;
  root.first = root.second = PANEL_CONFIG_V2_NO_ID;
  PanelConfigV2Record shared;
  shared.kind = Kind::STRING;
  shared.id = 12;
  shared.text = "bg_image=asset-123,confirm_on";
  PanelConfigV2Record card;
  card.kind = Kind::CARD;
  card.id = card.second = 1;
  const auto label = static_cast<size_t>(PanelConfigV2Field::LABEL);
  const auto options = static_cast<size_t>(PanelConfigV2Field::OPTIONS);
  card.field_mask = (1u << label) | (1u << options);
  card.fields[label] = card.fields[options] = shared.id;
  size_t size = 0;
  bool referenced = false;
  if (writer.begin() != PanelConfigStatus::OK ||
      writer.append(profile) != PanelConfigStatus::OK ||
      writer.append(root) != PanelConfigStatus::OK ||
      writer.append(shared) != PanelConfigStatus::OK ||
      writer.append(card) != PanelConfigStatus::OK ||
      writer.finish(workspace.data(), sizeof(workspace), &size) != PanelConfigStatus::OK ||
      !espcontrol::panel_config_references_asset(document.data(), size, "asset-123", referenced) ||
      !referenced ||
      !espcontrol::clear_panel_config_asset_references(document.data(), size, document.size(), "asset-123") ||
      !espcontrol::panel_config_references_asset(document.data(), size, "asset-123", referenced) ||
      referenced) return false;
  PanelConfigV2Reader reader(document.data(), size);
  return reader.validate(workspace.data(), sizeof(workspace)) == PanelConfigStatus::OK &&
      reader.record(Kind::CARD, 1, &card) &&
      reader.string(card.fields[label]) == shared.text &&
      reader.string(card.fields[options]) == "confirm_on";
}

bool image_reference_transform_preserves_native_configuration() {
  for (auto mode : {LegacyConfigurationMode::DUAL_WRITE, LegacyConfigurationMode::READ_IMPORT_ONLY}) {
    MemoryBackend backend(2048);
    ConfigurationStore store(backend);
    FakeLegacy legacy;
    legacy.value = bytes("stale-legacy-document");
    FakeRuntime runtime;
    PanelConfigDocumentValidator validator;
    ConfigurationService service(store, legacy, &validator, nullptr, 0, mode);
    service.set_runtime_adapter(&runtime);
    std::array<uint8_t, 1024> document{};
    PanelConfigWriter writer(document.data(), document.size());
    const auto profile = bytes("panel-native");
    const auto button = bytes("light.kitchen;Latest name;;;;;light;;bg_image=asset-123,confirm_on");
    const auto subpage = bytes("1,2|light.a:A:::::light::bg_image=asset-123|switch.b:B:::::switch::bg_image=other");
    const auto key = bytes("button_on_color");
    const auto value = bytes("FF0000");
    size_t size = 0;
    if (writer.begin() != PanelConfigStatus::OK ||
        writer.append_device_profile(profile.data(), profile.size()) != PanelConfigStatus::OK ||
        writer.append_button(1, button.data(), button.size()) != PanelConfigStatus::OK ||
        writer.append_subpage(1, subpage.data(), subpage.size()) != PanelConfigStatus::OK ||
        writer.append_setting(key.data(), key.size(), value.data(), value.size()) != PanelConfigStatus::OK ||
        writer.finish(&size) != PanelConfigStatus::OK) return false;
    const auto initial = service.save_current(document.data(), size);
    if (!initial.ok()) return false;
    auto transform = [](void *, uint8_t *data, size_t &length) {
      return espcontrol::clear_panel_config_asset_references(data, length, "asset-123");
    };
    backend.fail_writes(true);
    if (service.transform_current(document.data(), document.size(), transform, nullptr).durable()) return false;
    auto loaded = service.load(document.data(), document.size());
    bool referenced = false;
    if (!loaded.ok() || !espcontrol::panel_config_references_asset(document.data(), loaded.document_size, "asset-123", referenced) || !referenced) return false;
    backend.fail_writes(false);
    const auto result = service.transform_current(document.data(), document.size(), transform, nullptr);
    if (!result.ok() || result.generation != initial.generation + 1 || legacy.load_calls != 0) return false;
    loaded = service.load(document.data(), document.size());
    if (!loaded.ok() || !espcontrol::panel_config_references_asset(document.data(), loaded.document_size, "asset-123", referenced) || referenced) return false;
    if (!espcontrol::panel_config_references_asset(document.data(), loaded.document_size, "other", referenced) || !referenced) return false;
    const std::string saved(reinterpret_cast<const char *>(document.data()), loaded.document_size);
    if (saved.find("Latest name") == std::string::npos || saved.find("confirm_on") == std::string::npos ||
        saved.find("FF0000") == std::string::npos || runtime.applied.size() != loaded.document_size) return false;
    if (service.save_if_generation(initial.generation, 1, document.data(), loaded.document_size).status != ServiceStatus::GENERATION_CONFLICT) return false;
    if (mode == LegacyConfigurationMode::READ_IMPORT_ONLY && legacy.mirror_calls != 0) return false;
  }
  return true;
}

}  // namespace

bool compatibility_retry_cannot_import_or_race_a_new_save() {
  MemoryBackend empty(1024);ConfigurationStore empty_store(empty);FakeLegacy stale;
  stale.value=bytes("stale legacy");ConfigurationService empty_service(empty_store,stale);
  std::array<uint8_t,512> output{};
  if(empty_service.retry_compatibility(output.data(),output.size()).status!=ServiceStatus::EMPTY||stale.load_calls||empty.write_calls)return false;
  {
    MemoryBackend imported(1024);ConfigurationStore imported_store(imported);FakeLegacy legacy;FakeRuntime runtime;
    ConfigurationService service(imported_store,legacy,nullptr,nullptr,0,LegacyConfigurationMode::READ_IMPORT_ONLY);
    service.set_runtime_adapter(&runtime);const auto value=bytes("import-only");legacy.publish_failed=true;
    if(service.save_current(value.data(),value.size()).status!=ServiceStatus::LEGACY_MIRROR_FAILED)return false;
    const auto writes=imported.write_calls;legacy.publish_failed=false;
    if(!service.retry_compatibility(output.data(),output.size()).ok()||legacy.mirror_calls||imported.write_calls!=writes||runtime.apply_calls!=1)return false;
  }
  MemoryBackend backend(1024);ConfigurationStore store(backend);FakeLegacy legacy;FakeRuntime runtime;
  ConfigurationService service(store,legacy);service.set_runtime_adapter(&runtime);
  const auto original=bytes("original"),latest=bytes("newest");
  legacy.mirror_failed=true;
  if(service.save_current(original.data(),original.size()).status!=ServiceStatus::LEGACY_MIRROR_FAILED)return false;
  legacy.mirror_failed=false;
  std::promise<void> entered,proceed;auto proceed_future=proceed.get_future().share();bool first=true;
  legacy.on_mirror=[&]{if(first){first=false;entered.set_value();proceed_future.wait();}};
  auto repair=std::async(std::launch::async,[&]{return service.retry_compatibility(output.data(),output.size());});
  entered.get_future().wait();
  auto save=std::async(std::launch::async,[&]{return service.save_if_generation(1,1,latest.data(),latest.size());});
  proceed.set_value();const auto repaired=repair.get();const auto saved=save.get();
  return repaired.ok()&&repaired.generation==1&&saved.ok()&&saved.generation==2&&legacy.mirrored==latest&&
      runtime.apply_calls==2&&runtime.prepare_calls==2&&runtime.applied==latest&&!service.compatibility_state().retry_pending();
}

int main() {
  const bool passed =
      compatibility_retry_cannot_import_or_race_a_new_save() &&
      transient_service_buffers_release_and_fail_before_publication() &&
      compatibility_publication_is_separate_from_runtime_activation() &&
      import_only_still_publishes_live_compatibility_values() &&
      compatibility_edits_use_prepared_runtime_transaction() &&
      image_reference_transform_preserves_native_configuration() &&
      image_reference_transform_preserves_shared_graph_strings() &&
      legacy_is_imported_once() &&
      partial_migration_refreshes_the_native_shadow() &&
      failed_legacy_mirror_keeps_the_native_save_durable() &&
      failed_durable_save_never_updates_legacy() &&
      storage_capacity_rejection_discards_prepared_runtime_without_publishing() &&
      successful_save_dual_writes() &&
      successful_save_updates_the_native_runtime() &&
      stored_document_can_be_applied_to_the_runtime_atomically() &&
      runtime_is_updated_even_if_the_legacy_mirror_fails() &&
      read_import_only_preserves_upgrade_import_without_legacy_writes() &&
      native_only_ignores_legacy_storage_and_preserves_native_rollback() &&
      conditional_save_rejects_a_stale_generation() &&
      version_and_buffer_failures_are_explicit() &&
      malformed_store_document_is_not_treated_as_legacy() &&
      panel_config_validator_protects_the_atomic_store() &&
      panel_config_validator_rejects_invalid_stored_documents() &&
      panel_config_validator_rejects_invalid_legacy_imports() &&
      failed_preparation_does_not_publish_or_mirror() &&
      failed_commit_and_conflict_discard_staged_resources() &&
      activation_failure_remains_durable();
  return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
