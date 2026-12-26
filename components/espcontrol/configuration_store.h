#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace espcontrol::configuration {

constexpr uint8_t CONFIGURATION_SLOT_COUNT = 2;
constexpr size_t CONFIGURATION_ENVELOPE_HEADER_SIZE = 20;
constexpr uint16_t CONFIGURATION_ENVELOPE_VERSION = 1;
// Maximum read/write request at the store/backend boundary. Whole-blob ports
// may still need one operation-scoped slot image below that boundary.
constexpr size_t CONFIGURATION_IO_WINDOW_BYTES = 1024;

enum class StoreStatus : uint8_t {
  OK,
  EMPTY,
  INVALID_ARGUMENT,
  BUFFER_TOO_SMALL,
  PAYLOAD_TOO_LARGE,
  GENERATION_CONFLICT,
  READ_FAILED,
  WRITE_FAILED,
  SYNC_FAILED,
  VERIFY_FAILED,
  ALLOCATION_FAILED,
  STORAGE_FULL,
};

struct LoadResult {
  StoreStatus status{StoreStatus::EMPTY};
  uint32_t generation{0};
  size_t payload_size{0};
  uint8_t slot{UINT8_MAX};

  bool ok() const { return status == StoreStatus::OK; }
};

struct CommitResult {
  StoreStatus status{StoreStatus::WRITE_FAILED};
  uint32_t generation{0};
  size_t payload_size{0};
  uint8_t slot{UINT8_MAX};

  bool ok() const { return status == StoreStatus::OK; }
};

// Storage adapter used by the platform integration. Each slot must expose the
// same fixed capacity. Writes do not need to be atomic: ConfigurationStore
// writes payload bytes first and publishes the checksummed header last.
class StorageBackend {
 public:
  virtual ~StorageBackend() = default;

  virtual size_t slot_capacity() const = 0;
  // A backend may borrow scratch memory only for this load or commit. Every
  // successful begin is paired with end, including all failure paths.
  virtual bool begin_operation() { return true; }
  virtual void end_operation() {}
  // Distinguish a retryable scratch reservation from a storage I/O failure.
  virtual StoreStatus operation_failure() const {
    return StoreStatus::READ_FAILED;
  }
  virtual bool read(uint8_t slot, size_t offset, uint8_t *output,
                    size_t size) = 0;
  virtual bool write(uint8_t slot, size_t offset, const uint8_t *data,
                     size_t size) = 0;
  virtual bool sync() = 0;
  // A full shared backend is a definite capacity rejection, not an unknown
  // I/O failure. Query immediately after a failed sync, before rollback.
  virtual StoreStatus sync_failure() const { return StoreStatus::SYNC_FAILED; }
};

// Durable opaque-payload store for the future versioned configuration
// document. The store deliberately knows nothing about JSON or card fields;
// document validation belongs at the configuration service boundary.
class ConfigurationStore {
 public:
  explicit ConfigurationStore(StorageBackend &backend) : backend_(backend) {}

  LoadResult load(uint8_t *output, size_t output_capacity);
  // A private staging buffer can receive bytes during verification, avoiding
  // a second read. Only the reported payload of a successful load is valid.
  // Failed candidates may overwrite scratch, including beyond a shorter winner.
  LoadResult load_into_scratch(uint8_t *scratch, size_t capacity);
  // Verify/select the whole durable payload, then copy only its prefix. The
  // result still reports the complete size and generation; no full copy is
  // reserved merely to inspect a document envelope.
  LoadResult load_prefix(uint8_t *output, size_t prefix_capacity);
  CommitResult commit(const uint8_t *payload, size_t payload_size);
  CommitResult commit_if_generation(uint32_t expected_generation,
                                    const uint8_t *payload,
                                    size_t payload_size);

  size_t maximum_payload_size() const;

 private:
  enum class LoadMode : uint8_t { FULL, PREFIX, SCRATCH };
  enum class SlotState : uint8_t { UNVERIFIED, VALID, INVALID, IO_ERROR };

  struct SlotMetadata {
    SlotState state{SlotState::INVALID};
    uint8_t slot{UINT8_MAX};
    uint32_t generation{0};
    uint32_t checksum{0};
    uint32_t header_crc{0};
    size_t payload_size{0};
  };

  LoadResult load_internal(uint8_t *output, size_t capacity, LoadMode mode);
  SlotMetadata read_slot_header(uint8_t slot);
  bool verify_slot(SlotMetadata &metadata, uint8_t *scratch = nullptr);
  SlotMetadata inspect_slot(uint8_t slot);
  CommitResult commit_internal(bool enforce_generation,
                               uint32_t expected_generation,
                               const uint8_t *payload, size_t payload_size);
  static bool generation_is_newer(uint32_t candidate, uint32_t reference);
  static uint32_t checksum(uint32_t generation, const uint8_t *data,
                           size_t size);

  StorageBackend &backend_;
  std::atomic_flag commit_lock_ = ATOMIC_FLAG_INIT;
};

}  // namespace espcontrol::configuration
