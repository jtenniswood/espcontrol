#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace esphome::mipi_rgb {

// The Guition RGB framebuffer is big-endian RGB565. Separate the green lane so
// one multiply interpolates all three components without carries between them.
inline uint32_t photo_color_lanes(uint16_t panel_pixel) {
  const uint32_t rgb = __builtin_bswap16(panel_pixel);
  return (rgb | (rgb << 16)) & 0x07e0f81f;
}

inline void blend_photo_frame(const uint16_t *from, const uint16_t *to, uint16_t *out,
                              size_t pixels, uint32_t weight) {
  // Read and write PSRAM in bursts. Interleaving three full-frame PSRAM
  // streams for each individual pixel competes with the LCD bounce-buffer ISR.
  constexpr size_t block = 128;
  alignas(16) uint16_t a[block], b[block];
  while (pixels) {
    const size_t n = std::min(pixels, block);
    std::memcpy(a, from, n * sizeof(*from));
    std::memcpy(b, to, n * sizeof(*to));
    for (size_t i = 0; i < n; ++i) {
      const uint32_t start = photo_color_lanes(a[i]);
      const uint32_t end = photo_color_lanes(b[i]);
      const uint32_t mix = (((start << 5) + (end - start) * weight) >> 5) & 0x07e0f81f;
      a[i] = __builtin_bswap16(static_cast<uint16_t>(mix | (mix >> 16)));
    }
    std::memcpy(out, a, n * sizeof(*out));
    from += n;
    to += n;
    out += n;
    pixels -= n;
  }
}

}  // namespace esphome::mipi_rgb
