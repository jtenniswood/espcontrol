#pragma once
#include <cstddef>
namespace espcontrol {
// The deployed 2 MiB card_images partition stores configuration at the front.
// Reserve the final four sectors for an independent NVS store for panel identity.
constexpr size_t PANEL_IDENTITY_STORAGE_BYTES = 16 * 1024;
constexpr size_t PANEL_DATA_PARTITION_BYTES = 2 * 1024 * 1024;
// Keep the two existing configuration slots at the front and the identity
// NVS at the end. The intervening cache is expendable on factory reset.
constexpr size_t PANEL_TILE_CACHE_OFFSET = 256 * 1024;
constexpr size_t PANEL_TILE_SLOT_BYTES = 108 * 1024;
constexpr size_t PANEL_TILE_SLOTS = 16;
static_assert(PANEL_TILE_CACHE_OFFSET + PANEL_TILE_SLOT_BYTES * PANEL_TILE_SLOTS <=
              PANEL_DATA_PARTITION_BYTES - PANEL_IDENTITY_STORAGE_BYTES);
inline size_t panel_config_partition_bytes(size_t size) {
  return size == PANEL_DATA_PARTITION_BYTES ? size - PANEL_IDENTITY_STORAGE_BYTES : 0;
}
}  // namespace espcontrol
