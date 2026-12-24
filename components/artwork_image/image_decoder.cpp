#include "image_decoder.h"
#include "artwork_image.h"
#include "rgb565_scaler.h"

#include "esphome/core/log.h"
#include "esphome/core/application.h"
#ifdef USE_ESP32
#include <esp_heap_caps.h>
#endif

namespace esphome {
namespace artwork_image {

static const char *const TAG = "artwork_image.decoder";

ImageDecoder::~ImageDecoder() { this->release_filtered_resize(); }

void ImageDecoder::release_filtered_resize() {
  if (this->resample_workspace_) {
    this->resample_allocator_.deallocate(this->resample_workspace_, this->resample_workspace_size_);
    this->resample_workspace_ = nullptr;
  }
  this->resample_workspace_size_ = 0;
  this->resampler_ = ScanlineResampler{};
}

bool ImageDecoder::prepare_filtered_resize(int width, int height) {
  const int content_width = this->image_->decode_content_width_;
  const int content_height = this->image_->decode_content_height_;
  const int start_x = std::max(0, this->x_offset_);
  const int end_x = std::min(this->image_->decode_buffer_width_, this->x_offset_ + content_width);
  const size_t needed = ScanlineResampler::workspace_size(end_x - start_x, height, content_height);
  if (!this->resample_workspace_ || this->resample_workspace_size_ < needed) {
    this->release_filtered_resize();
    this->resample_workspace_size_ = needed;
    if (needed) this->resample_workspace_ = this->resample_allocator_.allocate(needed);
  }
  if (this->resample_workspace_size_ && !this->resample_workspace_)
    this->image_->transfer_failure_ = TransferFailure::RESOURCE;
  if (!this->resampler_.configure(width, height, content_width, content_height,
                                 this->image_->decode_buffer_width_, this->image_->decode_buffer_height_,
                                 this->x_offset_, this->y_offset_, this->resample_workspace_,
                                 this->resample_workspace_size_)) {
    this->failed_ = true;
    this->release_filtered_resize();
    ESP_LOGE(TAG, "Could not allocate filtered image resize workspace");
    return false;
  }
  return true;
}

void ImageDecoder::draw_filtered_rgb888_row(int y, const uint8_t *data) {
  if (!this->resampler_.push_row(y, [data](int x) {
        return ResampleColor{data[x * 3], data[x * 3 + 1], data[x * 3 + 2]};
      }, [this](int x, int y, ResampleColor color) {
        this->image_->draw_pixel_(x, y, Color(color.r, color.g, color.b, 0xFF));
      })) this->failed_ = true;
}

// Keep the pixel loop optimised even when the firmware favours code size.
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("O3")))
#endif
ScanlineResampler::RowResult ImageDecoder::draw_fast_filtered_rgb565_row(int y, const uint16_t *data,
                                                                      size_t output_rows) {
  const bool opaque_rgb565 = this->image_->get_bpp() == 16 && !this->image_->has_transparency();
  const bool big_endian = this->image_->is_big_endian();
  const int target_width = this->image_->decode_buffer_width_;
  auto *target = this->image_->decode_buffer_;
  if (!target) { this->failed_ = true; return ScanlineResampler::RowResult::ERROR; }
  const auto result = this->resampler_.push_row_fast_bounded(y, [data](int x) {
        const auto pixel = data[x];
        const uint8_t r = (pixel >> 11) & 31, g = (pixel >> 5) & 63, b = pixel & 31;
        return ResampleColor{static_cast<uint8_t>((r << 3) | (r >> 2)),
                             static_cast<uint8_t>((g << 2) | (g >> 4)),
                             static_cast<uint8_t>((b << 3) | (b >> 2))};
      }, [this, opaque_rgb565, big_endian, target_width, target](int x, int y, ResampleColor color) {
        // The resampler clips every output coordinate. Opaque RGB565 needs
        // neither colour-key mapping nor the general per-pixel type dispatch.
        if (opaque_rgb565) {
          const uint16_t pixel = ((color.r & 0xf8) << 8) | ((color.g & 0xfc) << 3) | (color.b >> 3);
          const size_t pos = (static_cast<size_t>(y) * target_width + x) * 2;
          target[pos] = big_endian ? pixel >> 8 : pixel;
          target[pos + 1] = big_endian ? pixel : pixel >> 8;
        } else {
          this->image_->draw_pixel_(x, y, Color(color.r, color.g, color.b, 0xFF));
        }
      }, output_rows);
  if (result == ScanlineResampler::RowResult::ERROR) this->failed_ = true;
  return result;
}

bool ImageDecoder::set_size(int width, int height) {
  bool success = this->image_->resize_(width, height) > 0;
  if (!success) {
    this->failed_ = true;
    return false;
  }
  int content_width = this->image_->decode_content_width_ > 0 ? this->image_->decode_content_width_
                                                              : this->image_->decode_buffer_width_;
  int content_height = this->image_->decode_content_height_ > 0 ? this->image_->decode_content_height_
                                                                : this->image_->decode_buffer_height_;
  const double next_x_scale = static_cast<double>(content_width) / width;
  const double next_y_scale = static_cast<double>(content_height) / height;
  const bool geometry_changed = width != this->logged_source_width_ || height != this->logged_source_height_ ||
      next_x_scale != this->x_scale_ || next_y_scale != this->y_scale_ ||
      this->x_offset_ != this->image_->decode_offset_x_ || this->y_offset_ != this->image_->decode_offset_y_;
  this->logged_source_width_ = width; this->logged_source_height_ = height;
  this->x_offset_ = this->image_->decode_offset_x_;
  this->y_offset_ = this->image_->decode_offset_y_;
  this->x_scale_ = static_cast<double>(content_width) / width;
  this->y_scale_ = static_cast<double>(content_height) / height;
  if (geometry_changed) ESP_LOGI(TAG, "Decoder geometry: source=%dx%d content=%dx%d offset=%d,%d scale=%.4f,%.4f",
           width, height, content_width, content_height, this->x_offset_, this->y_offset_, this->x_scale_,
           this->y_scale_);
  return success;
}

void ImageDecoder::draw(int x, int y, int w, int h, const Color &color) {
  if (this->failed_) {
    return;
  }
  auto width = std::min(this->image_->decode_buffer_width_,
                        this->x_offset_ + static_cast<int>(std::ceil((x + w) * this->x_scale_)));
  auto height = std::min(this->image_->decode_buffer_height_,
                         this->y_offset_ + static_cast<int>(std::ceil((y + h) * this->y_scale_)));
  int start_x = std::max(0, this->x_offset_ + static_cast<int>(x * this->x_scale_));
  int start_y = std::max(0, this->y_offset_ + static_cast<int>(y * this->y_scale_));
  for (int i = start_x; i < width; i++) {
    for (int j = start_y; j < height; j++) {
      this->image_->draw_pixel_(i, j, color);
    }
  }
}

void ImageDecoder::draw_rgb565_block(int x, int y, int w, int h, const uint8_t *data) {
  if (this->failed_) {
    return;
  }
  int bpp_bytes = this->image_->get_bpp() / 8;

  if (this->x_scale_ == 1.0 && this->y_scale_ == 1.0 && bpp_bytes == 2) {
    for (int row = 0; row < h; row++) {
      int dy = this->y_offset_ + y + row;
      if (dy < 0 || dy >= this->image_->decode_buffer_height_)
        continue;
      int start_x = std::max(0, this->x_offset_ + x);
      int end_x = std::min(this->x_offset_ + x + w, this->image_->decode_buffer_width_);
      if (start_x >= end_x)
        continue;
      int copy_w = end_x - start_x;
      int src_offset = (row * w + (start_x - this->x_offset_ - x)) * 2;
      int dst_pos = this->image_->get_position_(start_x, dy);
      memcpy(this->image_->decode_buffer_ + dst_pos, data + src_offset, copy_w * 2);
    }
    return;
  }

  draw_scaled_rgb565_block(
      this->image_->decode_buffer_, this->image_->decode_buffer_width_,
      this->image_->decode_buffer_height_, bpp_bytes, this->x_offset_,
      this->y_offset_, this->x_scale_, this->y_scale_, x, y, w, h, data);
}

// The P4 hardware JPEG decoder produces a full RGB565 frame when the PPA
// does not scale it. Keep the wide filter selectable for benchmark controls.
#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4) && !defined(ESPCONTROL_RGB565_WIDE_RESIZE)
#define ESPCONTROL_FAST_RGB565_RESIZE 1
#endif

#if defined(ESPCONTROL_FAST_RGB565_RESIZE) && defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("O3")))
#endif
void ImageDecoder::draw_rgb565_frame(int width, int height, size_t stride_bytes,
                                     const uint8_t *data) {
  if (this->failed_ || !data || width <= 0 || height <= 0 ||
      stride_bytes < static_cast<size_t>(width) * 2) {
    return;
  }
  int bpp_bytes = this->image_->get_bpp() / 8;
  if (bpp_bytes < 2) return;

  int content_width = this->image_->decode_content_width_ > 0
                          ? this->image_->decode_content_width_
                          : this->image_->decode_buffer_width_;
  int content_height = this->image_->decode_content_height_ > 0
                           ? this->image_->decode_content_height_
                           : this->image_->decode_buffer_height_;
  if (content_width <= 0 || content_height <= 0) return;

  if (bpp_bytes == 2 && this->x_offset_ == 0 && this->y_offset_ == 0 &&
      width == this->image_->decode_buffer_width_ && height == this->image_->decode_buffer_height_ &&
      content_width == width && content_height == height) {
    size_t row_bytes = static_cast<size_t>(width) * 2;
    if (stride_bytes == row_bytes) {
      memcpy(this->image_->decode_buffer_, data, row_bytes * height);
    } else {
      for (int y = 0; y < height; y++) {
        memcpy(this->image_->decode_buffer_ + static_cast<size_t>(y) * row_bytes,
               data + static_cast<size_t>(y) * stride_bytes, row_bytes);
      }
    }
    return;
  }

  if (!this->prepare_filtered_resize(width, height)) return;
  const bool big_endian = this->image_->is_big_endian();
  for (int y = 0; y < height; y++) {
    const uint8_t *row = data + static_cast<size_t>(y) * stride_bytes;
    const auto read_pixel = [row, big_endian](int x) {
      const uint16_t pixel = big_endian ? (row[x * 2] << 8) | row[x * 2 + 1]
                                        : row[x * 2] | (row[x * 2 + 1] << 8);
      const uint8_t r = (pixel >> 11) & 31, g = (pixel >> 5) & 63, b = pixel & 31;
      return ResampleColor{static_cast<uint8_t>((r << 3) | (r >> 2)),
                           static_cast<uint8_t>((g << 2) | (g >> 4)),
                           static_cast<uint8_t>((b << 3) | (b >> 2))};
    };
    const auto emit = [this](int x, int y, ResampleColor color) {
      this->image_->draw_pixel_(x, y, Color(color.r, color.g, color.b, 0xFF));
    };
#ifdef ESPCONTROL_FAST_RGB565_RESIZE
    // The existing fast filter uses bounded 32-bit arithmetic and keeps the
    // wide path for dimensions beyond its exact range.
    const bool completed = this->resampler_.push_row_fast(y, read_pixel, emit);
#else
    const bool completed = this->resampler_.push_row(y, read_pixel, emit);
#endif
    if (!completed) {
      this->failed_ = true;
      break;
    }
    App.feed_wdt();
  }
  this->release_filtered_resize();
}

DownloadBuffer::DownloadBuffer(size_t size) : buffer_(nullptr), size_(size) {
  // ArtworkImage intentionally starts with no staging allocation and grows on
  // first use. A zero-sized allocator returning nullptr is therefore expected.
  if (size == 0) {
    this->reset();
    return;
  }
  this->buffer_ = this->allocator_.allocate(size);
  this->reset();
  if (!this->buffer_) {
    ESP_LOGE(TAG, "Initial allocation of download buffer failed!");
    this->size_ = 0;
  }
}

uint8_t *DownloadBuffer::data(size_t offset) {
  if (!this->buffer_ || offset > this->size_) {
    ESP_LOGE(TAG, "Download buffer is unavailable or access is beyond its bounds");
    return nullptr;
  }
  return this->buffer_ + offset;
}

size_t DownloadBuffer::read(size_t len) {
  if (!this->buffer_) {
    this->reset();
    return 0;
  }
  if (len > this->unread_) {
    ESP_LOGE(TAG, "Decoder consumed %zu bytes, but only %zu were buffered", len, this->unread_);
    len = this->unread_;
  }
  this->unread_ -= len;
  if (len > 0 && this->unread_ > 0) {
    memmove(this->data(), this->data(len), this->unread_);
  }
  return this->unread_;
}

size_t DownloadBuffer::resize(size_t size) {
  if (this->size_ >= size) {
    return this->size_;
  }
  uint8_t *new_buffer = this->allocator_.allocate(size);
  if (new_buffer) {
    if (this->buffer_ && this->unread_ > 0) {
      memcpy(new_buffer, this->buffer_, this->unread_);
    }
    this->allocator_.deallocate(this->buffer_, this->size_);
    this->buffer_ = new_buffer;
    this->size_ = size;
    return size;
  } else {
    ESP_LOGE(TAG, "allocation of %zu bytes failed. Biggest block in heap: %zu Bytes", size,
             this->allocator_.get_max_free_block_size());
    this->allocator_.deallocate(this->buffer_, this->size_);
    this->buffer_ = nullptr;
    this->size_ = 0;
    this->reset();
    return 0;
  }
}

void DownloadBuffer::shrink_to(size_t size) {
  this->reset();
  if (this->size_ <= size) {
    return;
  }
  this->allocator_.deallocate(this->buffer_, this->size_);
  this->buffer_ = nullptr;
  this->size_ = 0;
  if (size == 0) {
    return;
  }
  this->buffer_ = this->allocator_.allocate(size);
  if (!this->buffer_) {
    ESP_LOGW(TAG, "allocation of shrunken download buffer failed: %zu bytes", size);
    return;
  }
  this->size_ = size;
}

bool DownloadBuffer::adopt(uint8_t *buffer, size_t size) {
  if (!buffer || size == 0) return false;
  if (buffer != this->buffer_) {
    this->allocator_.deallocate(this->buffer_, this->size_);
    this->buffer_ = buffer;
  }
  this->size_ = size;
  this->unread_ = size;
  return true;
}

bool DownloadBuffer::compact(size_t size) {
  if (!this->buffer_ || size == 0 || size > this->size_) return false;
  if (size == this->size_) return true;
#ifdef USE_ESP32
  // Shrinking a PSRAM block avoids a second full-file allocation at peak use.
  auto *compact = static_cast<uint8_t *>(heap_caps_realloc(
      this->buffer_, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
#else
  auto *compact = this->allocator_.allocate(size);
  if (compact) {
    memcpy(compact, this->buffer_, size);
    this->allocator_.deallocate(this->buffer_, this->size_);
  }
#endif
  if (!compact) return false;
  this->buffer_ = compact;
  this->size_ = size;
  this->unread_ = std::min(this->unread_, size);
  return true;
}

}  // namespace artwork_image
}  // namespace esphome
