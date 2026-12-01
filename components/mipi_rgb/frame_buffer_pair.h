#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace esphome::mipi_rgb {

enum class FrameRotation : uint16_t { NONE = 0, RIGHT = 90, HALF = 180, LEFT = 270 };

// LVGL may flush a page in many strips. Keep them off the scanned
// buffer until the driver presents the complete refresh at a frame boundary.
class FrameBufferPair {
 public:
  void reset(uint16_t *front, uint16_t *back, int width, int height) {
    this->front_ = front;
    this->back_ = back;
    this->width_ = width;
    this->height_ = height;
    this->dirty_ = false;
  }

  bool available() const { return this->front_ && this->back_; }
  bool dirty() const { return this->dirty_; }
  const uint16_t *front() const { return this->front_; }
  const uint16_t *pending() const { return this->back_; }

  bool write(int x, int y, int width, int height, const uint8_t *pixels,
             int x_offset, int y_offset, int x_pad, FrameRotation rotation = FrameRotation::NONE) {
    const bool swapped = rotation == FrameRotation::RIGHT || rotation == FrameRotation::LEFT;
    const int logical_width = swapped ? this->height_ : this->width_;
    const int logical_height = swapped ? this->width_ : this->height_;
    if (!this->available() || !pixels || x < 0 || y < 0 || width <= 0 || height <= 0 ||
        x > logical_width || width > logical_width - x ||
        y > logical_height || height > logical_height - y ||
        x_offset < 0 || y_offset < 0 || x_pad < 0) return false;
    const size_t stride = (static_cast<size_t>(x_offset) + width + x_pad) * sizeof(uint16_t);
    pixels += static_cast<size_t>(y_offset) * stride + x_offset * sizeof(uint16_t);

    const int source_width = width;
    const int source_height = height;
    std::ptrdiff_t pixel_step = 1;
    std::ptrdiff_t row_step = this->width_;
    std::ptrdiff_t first_pixel_offset = 0;
    switch (rotation) {
      case FrameRotation::RIGHT:
        std::swap(x, y);
        std::swap(width, height);
        x = this->width_ - x - width;
        first_pixel_offset = width - 1;
        pixel_step = this->width_;
        row_step = -1;
        break;
      case FrameRotation::HALF:
        x = this->width_ - x - width;
        y = this->height_ - y - height;
        first_pixel_offset = static_cast<std::ptrdiff_t>(height - 1) * this->width_ + width - 1;
        pixel_step = -1;
        row_step = -this->width_;
        break;
      case FrameRotation::LEFT:
        std::swap(x, y);
        std::swap(width, height);
        y = this->height_ - y - height;
        first_pixel_offset = static_cast<std::ptrdiff_t>(height - 1) * this->width_;
        pixel_step = -this->width_;
        row_step = 1;
        break;
      case FrameRotation::NONE:
        break;
    }
    auto row_start = static_cast<std::ptrdiff_t>(y) * this->width_ + x + first_pixel_offset;
    for (int row = 0; row < source_height; ++row, row_start += row_step) {
      const auto *source = pixels + row * stride;
      if (rotation == FrameRotation::NONE) {
        std::memcpy(this->back_ + row_start, source, source_width * sizeof(uint16_t));
      } else {
        // Read each RGB565 pixel without assuming the source is aligned.
        auto destination = row_start;
        for (int column = 0; column < source_width; ++column, destination += pixel_step)
          std::memcpy(this->back_ + destination, source + column * sizeof(uint16_t), sizeof(uint16_t));
      }
    }
    if (!this->dirty_) {
      this->left_ = x;
      this->top_ = y;
      this->right_ = x + width;
      this->bottom_ = y + height;
    } else {
      this->left_ = std::min(this->left_, x);
      this->top_ = std::min(this->top_, y);
      this->right_ = std::max(this->right_, x + width);
      this->bottom_ = std::max(this->bottom_, y + height);
    }
    this->dirty_ = true;
    return true;
  }

  // Call only after the RGB driver signals the old front buffer is reusable.
  // Copy just the changed rectangle so partial updates start from the same
  // image next time, without a whole-frame copy for every clock/status update.
  void complete() {
    if (!this->dirty_) return;
    std::swap(this->front_, this->back_);
    for (int row = this->top_; row < this->bottom_; ++row) {
      const size_t offset = static_cast<size_t>(row) * this->width_ + this->left_;
      std::memcpy(this->back_ + offset, this->front_ + offset,
                  (this->right_ - this->left_) * sizeof(uint16_t));
    }
    this->dirty_ = false;
  }

 protected:
  uint16_t *front_ = nullptr;
  uint16_t *back_ = nullptr;
  int width_ = 0;
  int height_ = 0;
  int left_ = 0, top_ = 0, right_ = 0, bottom_ = 0;
  bool dirty_ = false;
};

}  // namespace esphome::mipi_rgb
