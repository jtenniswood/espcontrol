#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace esphome::artwork_image::gif {

inline bool has_signature(const uint8_t *data, size_t size) {
  return size >= 6 && (!std::memcmp(data, "GIF87a", 6) || !std::memcmp(data, "GIF89a", 6));
}

// End of the first complete bitmap, excluding the GIF trailer. The caller
// still uses the ordinary GIF decoder to validate and decode the bitmap.
inline size_t first_frame_end(const uint8_t *data, size_t size) {
  if (size < 13 || !has_signature(data, size)) return 0;
  const auto palette_bytes = [](uint8_t flags) -> size_t {
    return (flags & 0x80) ? 6u << (flags & 7) : 0;
  };
  size_t position = 13 + palette_bytes(data[10]);
  while (position < size) {
    const uint8_t marker = data[position++];
    if (marker == 0x2c) {
      if (size - position < 9) return 0;
      position += 9 + palette_bytes(data[position + 8]);
      if (position >= size) return 0;
      ++position;  // LZW minimum code size.
    } else if (marker == 0x21 && position < size) {
      ++position;  // Extension label.
    } else {
      return 0;
    }

    while (position < size) {
      const size_t count = data[position++];
      if (!count) {
        if (marker == 0x2c) return position;
        break;
      }
      if (count > size - position) return 0;
      position += count;
    }
  }
  return 0;
}

}  // namespace esphome::artwork_image::gif
