#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>

#include "configuration_buffer.h"
#include "compatibility_status.h"
#include "configuration_store.h"

namespace espcontrol::configuration {

constexpr uint16_t CURRENT_CONFIGURATION_DOCUMENT_VERSION = 1;
constexpr size_t CONFIGURATION_DOCUMENT_HEADER_SIZE = 8;

// Release-controlled compatibility phases. The read/import-only phase is used
// after the two dual-write releases: older panels can still be upgraded, but
// native saves no longer overwrite their legacy text entities.
enum class LegacyConfigurationMode : uint8_t {
  DUAL_WRITE,
  READ_IMPORT_ONLY,
  NATIVE_ONLY,
};

enum class LegacyStatus : uint8_t {
  OK,
  EMPTY,
  BUFFER_TOO_SMALL,
  READ_FAILED,
  ALLOCATION_FAILED,
};

struct LegacyLoadResult {
  LegacyStatus status{LegacyStatus::EMPTY};
  uint16_t document_version{CURRENT_CONFIGURATION_DOCUMENT_VERSION};
  size_t document_size{0};
};

// Compatibility adapter for the existing ESPHome preference-backed entities.
// During the rollout it assembles those fields into one document on first
// boot, and mirrors later document saves so older firmware can still read the
// latest configuration.
class LegacyConfigurationAdapter {
 public:
  virtual ~LegacyConfigurationAdapter() = default;

  virtual LegacyLoadResult load(uint8_t *output, size_t output_capacity) = 0;
  // Import into the release's selected durable format. Existing adapters keep
  // their own representation unless they explicitly support conversion.
  virtual LegacyLoadResult load_for_write(uint16_t, uint8_t *output,
                                          size_t output_capacity) {
    return load(output, output_capacity);
  }
  // Optional compatibility edit projection. A false changed result means that
  // an appearance refresh need not rebuild the native scene or write storage.
  virtual LegacyLoadResult merge(uint16_t, const uint8_t *, size_t, uint8_t *,
                                 size_t, bool *changed) {
    if (changed)
      *changed = false;
    return {LegacyStatus::READ_FAILED};
  }
  virtual LegacyLoadResult merge_for_write(uint16_t, uint16_t version,
      const uint8_t *native, size_t native_size, uint8_t *output,
      size_t output_capacity, bool *changed) {
    return merge(version, native, native_size, output, output_capacity, changed);
  }
  // Refresh compatibility views after activation, independently of persistent
  // downgrade mirroring. This may allocate text storage and must not be part
  // of the prepared runtime's allocation-free generation swap.
  virtual bool publish(uint16_t, const uint8_t *, size_t) { return true; }
  // Pure fixed-limit admission, distinct from fallible persistence I/O.
  virtual CompatibilityStatus admit_write(uint16_t, const uint8_t *, size_t) { return CompatibilityStatus::OK; }
  virtual bool mirror(uint16_t document_version, const uint8_t *document,
                      size_t document_size) = 0;
  virtual CompatibilityStatus publish_status(uint16_t version, const uint8_t *document, size_t size) {
    return publish(version, document, size) ? CompatibilityStatus::OK
                                         : CompatibilityStatus::RETRYABLE_FAILURE;
  }
  virtual CompatibilityStatus mirror_status(uint16_t version, const uint8_t *document, size_t size) {
    return mirror(version, document, size) ? CompatibilityStatus::OK
                                        : CompatibilityStatus::RETRYABLE_FAILURE;
  }
};

// Applies a validated native document to the currently running panel. This is
// deliberately separate from the legacy mirror: a panel can update its live
// grid without writing the legacy preference-backed entities.
class ConfigurationRuntimeAdapter {
 public:
  virtual ~ConfigurationRuntimeAdapter() = default;

  // Reserve the complete replacement before durable publication. Existing
  // text-backed runtime adapters keep their compatibility behaviour until the
  // PageStore renderer takes over; prepared adapters must do all fallible
  // resource work here, leaving activation as a generation swap.
  virtual bool prepare(uint16_t, const uint8_t *, size_t) { return true; }
  // Only observed temporary allocation failures are retryable. Structural or
  // configured-capacity rejection must not be mistaken for memory pressure.
  virtual bool preparation_allocation_failed() const { return false; }
  virtual bool prepare_write(uint16_t version, const uint8_t *document, size_t size) {
    return prepare(version, document, size);
  }
  virtual bool preparation_capacity_exceeded() const { return false; }
  virtual void discard_prepared() {}
  virtual bool activate_prepared(uint32_t, uint16_t document_version,
                                 const uint8_t *document, size_t document_size) {
    return apply(document_version, document, document_size);
  }

  virtual bool apply(uint16_t document_version, const uint8_t *document,
                     size_t document_size) = 0;
};

enum class ServiceStatus : uint8_t {
  OK,
  IMPORTED_LEGACY,
  SYNCED_LEGACY,
  EMPTY,
  INVALID_ARGUMENT,
  BUFFER_TOO_SMALL,
  UNSUPPORTED_VERSION,
  INVALID_DOCUMENT,
  GENERATION_CONFLICT,
  STORE_FAILED,
  LEGACY_READ_FAILED,
  LEGACY_MIRROR_FAILED,
  RUNTIME_APPLY_FAILED,
  RUNTIME_PREPARE_FAILED,
  ALLOCATION_FAILED,
  CAPACITY_EXCEEDED,
  INCOMPATIBLE_REPLACEMENT,
};

struct ServiceLoadResult {
  ServiceStatus status{ServiceStatus::EMPTY};
  StoreStatus store_status{StoreStatus::EMPTY};
  uint16_t document_version{0};
  uint32_t generation{0};
  size_t document_size{0};

  bool ok() const {
    return status == ServiceStatus::OK ||
           status == ServiceStatus::IMPORTED_LEGACY;
  }
  bool imported_legacy() const {
    return status == ServiceStatus::IMPORTED_LEGACY;
  }
};

struct ServiceSaveResult {
  ServiceStatus status{ServiceStatus::STORE_FAILED};
  StoreStatus store_status{StoreStatus::EMPTY};
  uint16_t document_version{0};
  uint32_t generation{0};
  size_t document_size{0};

  bool ok() const { return status == ServiceStatus::OK; }
  bool durable() const {
    return status == ServiceStatus::OK ||
           status == ServiceStatus::LEGACY_MIRROR_FAILED ||
           status == ServiceStatus::RUNTIME_APPLY_FAILED;
  }
};

// Keep the caller's format across conversion. Zero means it supplied the same
// complete format as the document being saved.
struct ConfigurationWriteSource {
  uint16_t document_version{0};
};

// A service integration can select the native document it understands without
// changing the durable two-slot store. Leaving this unset preserves the
// compatibility service's existing v1 envelope behaviour during migration.
class ConfigurationDocumentValidator {
 public:
  virtual ~ConfigurationDocumentValidator() = default;

  virtual bool supports_version(uint16_t document_version) const = 0;
  virtual uint16_t write_version() const { return CURRENT_CONFIGURATION_DOCUMENT_VERSION; }
  // Reading an existing format does not grant permission to publish it. A
  // release can ship dual readers before raising its supported downgrade floor.
  virtual bool supports_write_version(uint16_t document_version) const {
    return supports_version(document_version);
  }
  // Format-specific downgrade protection runs against durable data, including
  // before boot has activated a runtime. Unrelated validators keep their path.
  virtual bool checks_replacements(uint16_t) const { return false; }
  virtual bool replacement_needs_document(uint16_t, uint16_t) const { return false; }
  virtual ServiceStatus replacement_status(uint16_t, const uint8_t *, size_t,
                                          uint16_t) const { return ServiceStatus::OK; }
  virtual bool validate(uint16_t document_version, const uint8_t *document,
                        size_t document_size) const = 0;
  virtual ServiceStatus validation_status(uint16_t document_version,
      const uint8_t *document, size_t document_size) const {
    return validate(document_version, document, document_size)
        ? ServiceStatus::OK : ServiceStatus::INVALID_DOCUMENT;
  }
  // Readers can precede writers for both formats and navigation depth.
  // Every durable publication must use the stricter write policy.
  virtual ServiceStatus write_validation_status(uint16_t version,
      const uint8_t *document, size_t size) const {
    return validation_status(version, document, size);
  }
};

// Owns the transition between legacy preference fields and the versioned,
// checksummed document. The durable store is always committed before the
// compatibility mirror, so an interrupted legacy write cannot lose the new
// source of truth.
class ConfigurationService {
 public:
  ConfigurationService(ConfigurationStore &store,
                       LegacyConfigurationAdapter &legacy,
      const ConfigurationDocumentValidator *validator = nullptr,
      uint8_t *scratch_buffer = nullptr, size_t scratch_capacity = 0,
      LegacyConfigurationMode legacy_mode = LegacyConfigurationMode::DUAL_WRITE)
      : store_(store), legacy_(legacy), validator_(validator),
        scratch_buffer_(scratch_buffer), scratch_capacity_(scratch_capacity),
        legacy_mode_(legacy_mode) {}

  ServiceLoadResult load(uint8_t *output, size_t output_capacity);
  // Transform the latest durable document under the same lock as browser
  // saves, then commit, mirror and apply through the normal persistence path.
  using DocumentTransform = bool (*)(void *, uint8_t *, size_t &);
  ServiceSaveResult transform_current(uint8_t *buffer, size_t capacity,
                                     DocumentTransform transform, void *context);

  // Restores the durable document and publishes it to the live panel as one
  // operation. This prevents an HTTP save from landing between a boot read
  // and its corresponding live apply.
  ServiceLoadResult load_and_apply_runtime(uint8_t *output,
                                           size_t output_capacity);
  // Legacy-only shadow utility. Selected native scenes restore the durable
  // document at boot; live compatibility edits use the prepared path below.
  ServiceLoadResult refresh_legacy_shadow(uint8_t *output,
                                          size_t output_capacity);
  // Repair only compatibility copies of the latest durable snapshot. Never
  // imports legacy data, commits native storage or prepares/activates runtime.
  ServiceLoadResult retry_compatibility(uint8_t *output, size_t output_capacity);
  ConfigurationCompatibilityState compatibility_state() const;

  // Merge debounced compatibility edits into the latest durable document.
  // output must be separate from the service scratch buffer. Unchanged
  // projections do not rebuild the scene or create a new storage generation.
  ServiceLoadResult synchronize_legacy_runtime(uint8_t *output,
                                               size_t output_capacity);
  ServiceSaveResult save(uint16_t document_version, const uint8_t *document,
                         size_t document_size, ConfigurationWriteSource source = {});
  ServiceSaveResult save_if_generation(uint32_t expected_generation,
                                       uint16_t document_version,
                                       const uint8_t *document,
                                       size_t document_size, ConfigurationWriteSource source = {});
  uint16_t write_version() const {
    return validator_ ? validator_->write_version() : CURRENT_CONFIGURATION_DOCUMENT_VERSION;
  }
  ServiceSaveResult save_current(const uint8_t *document,
                                 size_t document_size) {
    return save(CURRENT_CONFIGURATION_DOCUMENT_VERSION, document,
                document_size);
  }

  size_t maximum_document_size() const;
  bool legacy_writes_enabled() const {
    return legacy_mode_ == LegacyConfigurationMode::DUAL_WRITE;
  }
  void set_scratch_buffer(uint8_t *scratch_buffer, size_t scratch_capacity) {
    scratch_buffer_ = scratch_buffer;
    scratch_capacity_ = scratch_capacity;
  }
  // Configure before operations begin, just like the optional borrowed scratch.
  void set_buffer_allocator(ConfigurationBuffer::Allocate allocate,
                            ConfigurationBuffer::Release release) {
    allocate_ = allocate;
    release_ = release;
  }
  void set_runtime_adapter(ConfigurationRuntimeAdapter *runtime) {
    runtime_ = runtime;
  }

 private:
  ServiceLoadResult load_unlocked(uint8_t *output, size_t output_capacity,
                                  bool import_legacy = true);
  void select_compatibility_generation(uint32_t generation);
  ServiceLoadResult refresh_legacy_shadow_unlocked(uint8_t *output,
                                                   size_t output_capacity);
  ServiceSaveResult save_unlocked(uint16_t document_version,
                                  const uint8_t *document,
                                  size_t document_size, ConfigurationWriteSource source = {});
  ServiceSaveResult save_if_generation_unlocked(
      uint32_t expected_generation, uint16_t document_version,
      const uint8_t *document, size_t document_size, ConfigurationWriteSource source = {});
  struct ReplacementAdmission {
    ServiceStatus status{ServiceStatus::OK};
    StoreStatus store_status{StoreStatus::OK};
    uint32_t generation{0};
    bool checked{false};
  };
  ReplacementAdmission admit_replacement(uint16_t version, const uint32_t *expected_generation);
  CommitResult commit_document(uint16_t document_version,
                               const uint8_t *document,
                               size_t document_size);
  CommitResult commit_document_if_generation(uint32_t expected_generation,
                                             uint16_t document_version,
                                             const uint8_t *document,
                                             size_t document_size);
  bool supports_version(uint16_t document_version) const;
  bool supports_write_version(uint16_t document_version) const;
  bool native_publication_ready() const;
  ServiceStatus document_validation_status(uint16_t document_version,
      const uint8_t *document, size_t document_size) const;
  ServiceStatus document_write_validation_status(uint16_t document_version,
      const uint8_t *document, size_t document_size) const;
  uint8_t *encoded_buffer(size_t required_size,
                          ConfigurationBuffer *fallback) const;

  ConfigurationStore &store_;
  LegacyConfigurationAdapter &legacy_;
  const ConfigurationDocumentValidator *validator_{nullptr};
  uint8_t *scratch_buffer_{nullptr};
  size_t scratch_capacity_{0};
  ConfigurationBuffer::Allocate allocate_{ConfigurationBuffer::allocate_host};
  ConfigurationBuffer::Release release_{ConfigurationBuffer::release_host};
  ConfigurationRuntimeAdapter *runtime_{nullptr};
  LegacyConfigurationMode legacy_mode_{LegacyConfigurationMode::DUAL_WRITE};
  // A partially published compatibility view must not be re-imported as an
  // edit of the authoritative native document. A later successful publication
  // (boot restore, native save or separate repair) reopens compatibility editing.
  bool compatibility_publication_current_{true};
  ConfigurationCompatibilityState compatibility_state_{};
  // The service scratch buffer is shared by load and commit paths. Keep the
  // complete operations mutually exclusive across ESPHome and HTTP tasks.
  mutable std::mutex operation_mutex_{};
};

}  // namespace espcontrol::configuration
