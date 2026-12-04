#pragma once

#include <cstddef>
#include <cstdint>
#include "driver/jpeg_decode.h"

namespace esphome::artwork_image::p4 {
struct JpegLayout {
  uint32_t stride;
  size_t bytes;
};

// ESP-IDF writes complete minimum coded units using the luma sampling factors.
inline JpegLayout jpeg_layout(const jpeg_decode_picture_info_t &info) {
  if (info.sample_method != JPEG_DOWN_SAMPLING_YUV444 && info.sample_method != JPEG_DOWN_SAMPLING_YUV422 &&
      info.sample_method != JPEG_DOWN_SAMPLING_YUV420) return {};
  const uint32_t block_w = info.sample_method == JPEG_DOWN_SAMPLING_YUV444 ? 8 : 16;
  const uint32_t block_h = info.sample_method == JPEG_DOWN_SAMPLING_YUV420 ? 16 : 8;
  const uint32_t stride = (info.width + block_w - 1) / block_w * block_w;
  const uint32_t rows = (info.height + block_h - 1) / block_h * block_h;
  const uint64_t bytes = uint64_t(stride) * rows * 2;
  if (bytes > UINT32_MAX) return {};
  return {stride, static_cast<size_t>(bytes)};
}
}  // namespace esphome::artwork_image::p4
