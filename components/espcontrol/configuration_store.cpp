#include "configuration_store.h"

#include <algorithm>
#include <array>
#include <climits>

namespace espcontrol::configuration {
namespace {

// Little-endian bytes spell "ECFG" on storage.
constexpr uint32_t ENVELOPE_MAGIC = 0x47464345;
constexpr size_t MAGIC_OFFSET = 0;
constexpr size_t VERSION_OFFSET = 4;
constexpr size_t HEADER_SIZE_OFFSET = 6;
constexpr size_t GENERATION_OFFSET = 8;
constexpr size_t PAYLOAD_SIZE_OFFSET = 12;
constexpr size_t CHECKSUM_OFFSET = 16;

class CommitLockGuard {
 public:
  explicit CommitLockGuard(std::atomic_flag &lock) : lock_(lock) {
    while (lock_.test_and_set(std::memory_order_acquire)) {
    }
  }
  ~CommitLockGuard() { lock_.clear(std::memory_order_release); }

 private:
  std::atomic_flag &lock_;
};

class StorageOperation {
public:
  explicit StorageOperation(StorageBackend &backend)
      : backend_(backend), ready_(backend.begin_operation()) {}
  ~StorageOperation() {
    if (ready_)
      backend_.end_operation();
  }
  bool ready() const { return ready_; }
  StoreStatus failure() const { return backend_.operation_failure(); }

private:
  StorageBackend &backend_;
  bool ready_;
};

uint16_t read_u16(const uint8_t *data) {
  return static_cast<uint16_t>(data[0]) |
         (static_cast<uint16_t>(data[1]) << 8);
}

uint32_t read_u32(const uint8_t *data) {
  return static_cast<uint32_t>(data[0]) |
         (static_cast<uint32_t>(data[1]) << 8) |
         (static_cast<uint32_t>(data[2]) << 16) |
         (static_cast<uint32_t>(data[3]) << 24);
}

void write_u16(uint8_t *data, uint16_t value) {
  data[0] = static_cast<uint8_t>(value & 0xFF);
  data[1] = static_cast<uint8_t>((value >> 8) & 0xFF);
}

void write_u32(uint8_t *data, uint32_t value) {
  data[0] = static_cast<uint8_t>(value & 0xFF);
  data[1] = static_cast<uint8_t>((value >> 8) & 0xFF);
  data[2] = static_cast<uint8_t>((value >> 16) & 0xFF);
  data[3] = static_cast<uint8_t>((value >> 24) & 0xFF);
}

uint32_t checksum_update(uint32_t crc, const uint8_t *data, size_t size) {
  for (size_t index = 0; index < size; ++index) {
    crc ^= data[index];
    for (uint8_t bit = 0; bit < CHAR_BIT; ++bit) {
      const uint32_t mask = 0U - (crc & 1U);
      crc = (crc >> 1) ^ (0xEDB88320U & mask);
    }
  }
  return crc;
}

}  // namespace

size_t ConfigurationStore::maximum_payload_size() const {
  const size_t capacity = backend_.slot_capacity();
  return capacity > CONFIGURATION_ENVELOPE_HEADER_SIZE
             ? capacity - CONFIGURATION_ENVELOPE_HEADER_SIZE
             : 0;
}

uint32_t ConfigurationStore::checksum(uint32_t generation,
                                      const uint8_t *data, size_t size) {
  std::array<uint8_t, CHECKSUM_OFFSET - VERSION_OFFSET> metadata{};
  write_u16(metadata.data(), CONFIGURATION_ENVELOPE_VERSION);
  write_u16(metadata.data() + HEADER_SIZE_OFFSET - VERSION_OFFSET,
            CONFIGURATION_ENVELOPE_HEADER_SIZE);
  write_u32(metadata.data() + GENERATION_OFFSET - VERSION_OFFSET, generation);
  write_u32(metadata.data() + PAYLOAD_SIZE_OFFSET - VERSION_OFFSET,
            static_cast<uint32_t>(size));
  uint32_t crc =
      checksum_update(0xFFFFFFFFU, metadata.data(), metadata.size());
  return ~checksum_update(crc, data, size);
}

bool ConfigurationStore::generation_is_newer(uint32_t candidate,
                                             uint32_t reference) {
  return static_cast<int32_t>(candidate - reference) > 0;
}

ConfigurationStore::SlotMetadata ConfigurationStore::read_slot_header(
    uint8_t slot) {
  SlotMetadata metadata;
  metadata.slot = slot;
  if (slot >= CONFIGURATION_SLOT_COUNT ||
      backend_.slot_capacity() < CONFIGURATION_ENVELOPE_HEADER_SIZE) {
    return metadata;
  }

  std::array<uint8_t, CONFIGURATION_ENVELOPE_HEADER_SIZE> header{};
  if (!backend_.read(slot, 0, header.data(), header.size())) {
    metadata.state = SlotState::IO_ERROR;
    return metadata;
  }

  if (read_u32(header.data() + MAGIC_OFFSET) != ENVELOPE_MAGIC ||
      read_u16(header.data() + VERSION_OFFSET) !=
          CONFIGURATION_ENVELOPE_VERSION ||
      read_u16(header.data() + HEADER_SIZE_OFFSET) !=
          CONFIGURATION_ENVELOPE_HEADER_SIZE) {
    return metadata;
  }

  metadata.generation = read_u32(header.data() + GENERATION_OFFSET);
  metadata.payload_size = read_u32(header.data() + PAYLOAD_SIZE_OFFSET);
  metadata.checksum = read_u32(header.data() + CHECKSUM_OFFSET);
  if (metadata.payload_size > maximum_payload_size()) return metadata;

  metadata.header_crc = checksum_update(0xFFFFFFFFU, header.data() + VERSION_OFFSET,
                                        CHECKSUM_OFFSET - VERSION_OFFSET);
  metadata.state = SlotState::UNVERIFIED;
  return metadata;
}

bool ConfigurationStore::verify_slot(SlotMetadata &metadata, uint8_t *scratch) {
  if (metadata.state != SlotState::UNVERIFIED) return false;
  std::array<uint8_t, CONFIGURATION_IO_WINDOW_BYTES> buffer{};
  uint32_t crc = metadata.header_crc;
  size_t offset = 0;
  while (offset < metadata.payload_size) {
    const size_t chunk = std::min(buffer.size(), metadata.payload_size - offset);
    auto *window = scratch ? scratch + offset : buffer.data();
    if (!backend_.read(metadata.slot, CONFIGURATION_ENVELOPE_HEADER_SIZE + offset,
                       window, chunk)) {
      metadata.state = SlotState::IO_ERROR;
      return false;
    }
    crc = checksum_update(crc, window, chunk);
    offset += chunk;
  }
  metadata.state = ~crc == metadata.checksum ? SlotState::VALID : SlotState::INVALID;
  return metadata.state == SlotState::VALID;
}

ConfigurationStore::SlotMetadata ConfigurationStore::inspect_slot(uint8_t slot) {
  auto metadata = read_slot_header(slot);
  verify_slot(metadata);
  return metadata;
}

LoadResult ConfigurationStore::load(uint8_t *output,
                                    size_t output_capacity) {
  return load_internal(output, output_capacity, LoadMode::FULL);
}

LoadResult ConfigurationStore::load_into_scratch(uint8_t *scratch, size_t capacity) {
  return load_internal(scratch, capacity, LoadMode::SCRATCH);
}

LoadResult ConfigurationStore::load_prefix(uint8_t *output, size_t capacity) {
  return load_internal(output, capacity, LoadMode::PREFIX);
}

LoadResult ConfigurationStore::load_internal(uint8_t *output, size_t output_capacity, LoadMode mode) {
  CommitLockGuard lock(commit_lock_);
  StorageOperation operation(backend_);
  if (!operation.ready())
    return {operation.failure()};
  // The header generation only sets the verification order. Check the full
  // payload even for a prefix read, falling back on corruption or read errors.
  // Commits still inspect both slots before choosing which one to overwrite.
  auto first = read_slot_header(0);
  auto second = read_slot_header(1);
  if (generation_is_newer(second.generation, first.generation))
    std::swap(first, second);

  // An oversized candidate still needs checking. A valid one must report its
  // required size, while an invalid one may have a smaller, valid fallback.
  const auto verify = [&](SlotMetadata &slot) {
    const bool fits = mode == LoadMode::SCRATCH && slot.payload_size <= output_capacity;
    return verify_slot(slot, fits ? output : nullptr);
  };
  const SlotMetadata *selected = nullptr;
  if (verify(first)) {
    selected = &first;
  } else if (verify(second)) {
    selected = &second;
  }

  if (selected == nullptr) {
    const bool read_failed = first.state == SlotState::IO_ERROR ||
                             second.state == SlotState::IO_ERROR;
    return {read_failed ? StoreStatus::READ_FAILED : StoreStatus::EMPTY};
  }

  if (mode != LoadMode::PREFIX && selected->payload_size > output_capacity) {
    return {StoreStatus::BUFFER_TOO_SMALL, selected->generation,
            selected->payload_size, selected->slot};
  }
  const size_t copied = std::min(selected->payload_size, output_capacity);
  if (copied > 0 && output == nullptr) {
    return {StoreStatus::INVALID_ARGUMENT, selected->generation,
            selected->payload_size, selected->slot};
  }
  const LoadResult loaded{StoreStatus::OK, selected->generation,
                          selected->payload_size, selected->slot};
  if (mode == LoadMode::SCRATCH) return loaded;
  for (size_t offset = 0; offset < copied;) {
    const size_t size = std::min(CONFIGURATION_IO_WINDOW_BYTES,
                                 copied - offset);
    if (!backend_.read(selected->slot, CONFIGURATION_ENVELOPE_HEADER_SIZE + offset,
                       output + offset, size)) {
      return {StoreStatus::READ_FAILED, selected->generation,
              selected->payload_size, selected->slot};
    }
    offset += size;
  }

  return loaded;
}

CommitResult ConfigurationStore::commit(const uint8_t *payload,
                                        size_t payload_size) {
  return commit_internal(false, 0, payload, payload_size);
}

CommitResult ConfigurationStore::commit_if_generation(
    uint32_t expected_generation, const uint8_t *payload,
    size_t payload_size) {
  return commit_internal(true, expected_generation, payload, payload_size);
}

CommitResult ConfigurationStore::commit_internal(bool enforce_generation,
                                                 uint32_t expected_generation,
                                                 const uint8_t *payload,
                                                 size_t payload_size) {
  // A conditional save may originate from concurrent HTTP callbacks. Keep the
  // slot inspection, generation check, write, and verification together so a
  // stale request cannot pass the check before another save is published.
  CommitLockGuard lock(commit_lock_);
  if (payload_size > 0 && payload == nullptr) {
    return {StoreStatus::INVALID_ARGUMENT};
  }
  if (payload_size > maximum_payload_size()) {
    return {StoreStatus::PAYLOAD_TOO_LARGE, 0, payload_size};
  }

  StorageOperation operation(backend_);
  if (!operation.ready())
    return {operation.failure()};

  const SlotMetadata first = inspect_slot(0);
  const SlotMetadata second = inspect_slot(1);
  const bool first_valid = first.state == SlotState::VALID;
  const bool second_valid = second.state == SlotState::VALID;
  if ((!first_valid && first.state == SlotState::IO_ERROR) ||
      (!second_valid && second.state == SlotState::IO_ERROR)) {
    return {StoreStatus::READ_FAILED};
  }

  uint8_t target_slot = 0;
  uint32_t next_generation = 1;
  if (first_valid && second_valid) {
    const bool second_newer =
        generation_is_newer(second.generation, first.generation);
    const SlotMetadata &newest = second_newer ? second : first;
    target_slot = second_newer ? first.slot : second.slot;
    next_generation = newest.generation + 1;
  } else if (first_valid) {
    target_slot = second.slot;
    next_generation = first.generation + 1;
  } else if (second_valid) {
    target_slot = first.slot;
    next_generation = second.generation + 1;
  }
  const uint32_t current_generation =
      first_valid && second_valid
          ? (generation_is_newer(second.generation, first.generation)
                 ? second.generation
                 : first.generation)
          : (first_valid ? first.generation
                         : (second_valid ? second.generation : 0));
  if (enforce_generation && expected_generation != current_generation) {
    return {StoreStatus::GENERATION_CONFLICT, current_generation,
            payload_size, target_slot};
  }

  // Keep the target unpublished until both its payload and metadata are
  // durable. A torn metadata write cannot accidentally promote stale size or
  // checksum bytes because the magic marker is restored in a final write.
  std::array<uint8_t, sizeof(uint32_t)> invalid_magic{};
  if (!backend_.write(target_slot, MAGIC_OFFSET, invalid_magic.data(),
                      invalid_magic.size())) {
    return {StoreStatus::WRITE_FAILED, next_generation, payload_size,
            target_slot};
  }
  if (!backend_.sync()) {
    return {backend_.sync_failure(), next_generation, payload_size,
            target_slot};
  }

  // Stream the caller's immutable bytes without another payload copy. Keep
  // the existing durability boundary after all chunks, before metadata.
  for (size_t offset = 0; offset < payload_size;) {
    const size_t size = std::min(CONFIGURATION_IO_WINDOW_BYTES, payload_size - offset);
    if (!backend_.write(target_slot, CONFIGURATION_ENVELOPE_HEADER_SIZE + offset,
                        payload + offset, size)) {
      return {StoreStatus::WRITE_FAILED, next_generation, payload_size,
              target_slot};
    }
    offset += size;
  }
  if (!backend_.sync()) {
    return {backend_.sync_failure(), next_generation, payload_size,
            target_slot};
  }

  std::array<uint8_t, CONFIGURATION_ENVELOPE_HEADER_SIZE> header{};
  write_u32(header.data() + MAGIC_OFFSET, ENVELOPE_MAGIC);
  write_u16(header.data() + VERSION_OFFSET,
            CONFIGURATION_ENVELOPE_VERSION);
  write_u16(header.data() + HEADER_SIZE_OFFSET,
            CONFIGURATION_ENVELOPE_HEADER_SIZE);
  write_u32(header.data() + GENERATION_OFFSET, next_generation);
  write_u32(header.data() + PAYLOAD_SIZE_OFFSET,
            static_cast<uint32_t>(payload_size));
  write_u32(header.data() + CHECKSUM_OFFSET,
            checksum(next_generation, payload, payload_size));

  if (!backend_.write(target_slot, VERSION_OFFSET,
                      header.data() + VERSION_OFFSET,
                      header.size() - VERSION_OFFSET)) {
    return {StoreStatus::WRITE_FAILED, next_generation, payload_size,
            target_slot};
  }
  if (!backend_.sync()) {
    return {backend_.sync_failure(), next_generation, payload_size,
            target_slot};
  }

  if (!backend_.write(target_slot, MAGIC_OFFSET, header.data() + MAGIC_OFFSET,
                      invalid_magic.size())) {
    return {StoreStatus::WRITE_FAILED, next_generation, payload_size,
            target_slot};
  }
  if (!backend_.sync()) {
    const auto failure = backend_.sync_failure();
    // Some backends expose written bytes before sync confirms durability. If
    // publication cannot be confirmed, withdraw the marker and best-effort
    // persist that rollback so load() continues to select the previous slot.
    if (backend_.write(target_slot, MAGIC_OFFSET, invalid_magic.data(),
                       invalid_magic.size())) {
      backend_.sync();
    }
    return {failure, next_generation, payload_size, target_slot};
  }

  const SlotMetadata verified = inspect_slot(target_slot);
  if (verified.state != SlotState::VALID ||
      verified.generation != next_generation ||
      verified.payload_size != payload_size ||
      verified.checksum != checksum(next_generation, payload, payload_size)) {
    return {StoreStatus::VERIFY_FAILED, next_generation, payload_size,
            target_slot};
  }

  return {StoreStatus::OK, next_generation, payload_size, target_slot};
}

}  // namespace espcontrol::configuration
