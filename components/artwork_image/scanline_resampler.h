#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#if defined(__GNUC__)
#define ARTWORK_RESAMPLE_INLINE __attribute__((always_inline))
#else
#define ARTWORK_RESAMPLE_INLINE
#endif

namespace esphome {
namespace artwork_image {

struct ResampleColor {
  uint8_t r, g, b;
};

// Area averaging when reducing an image; centre-aligned linear interpolation
// when enlarging it. Integer weights sum exactly to total, including edges.
struct ResampleAxis {
  int first, last;
  int64_t begin, end, total;
  int source_size, target_size;

  static ResampleAxis at(int source, int target, int pixel) {
    if (source >= target) {
      const int64_t begin = static_cast<int64_t>(pixel) * source;
      const int64_t end = begin + source;
      return {static_cast<int>(begin / target), static_cast<int>((end - 1) / target),
              begin, end, source, source, target};
    }
    const int64_t total = static_cast<int64_t>(target) * 2;
    const int64_t position = std::clamp(
        (static_cast<int64_t>(pixel) * 2 + 1) * source - target,
        int64_t{0}, static_cast<int64_t>(source - 1) * total);
    const int first = position / total;
    const int64_t fraction = position % total;
    return {first, first + (fraction != 0), fraction, 0, total, source, target};
  }

  uint64_t weight(int pixel) const {
    if (source_size < target_size) return pixel == first ? total - begin : begin;
    return std::min(end, static_cast<int64_t>(pixel + 1) * target_size) -
           std::max(begin, static_cast<int64_t>(pixel) * target_size);
  }
};

// Exact division by a fixed positive divisor, using the MCU's multiply-high
// instruction. The floor reciprocal underestimates the quotient by at most
// one; the remainder correction makes every uint32_t input exact.
class ResampleDivider32 {
 public:
  bool configure(uint32_t divisor) {
    if (!divisor) return false;
    divisor_ = divisor;
    reciprocal_ = divisor == 1 ? 0 : (uint64_t{1} << 32) / divisor;
    return true;
  }
  ARTWORK_RESAMPLE_INLINE uint32_t divide(uint32_t value) const {
    if (divisor_ == 1) return value;
    const uint32_t quotient = (static_cast<uint64_t>(value) * reciprocal_) >> 32;
    return quotient + (value - quotient * divisor_ >= divisor_);
  }
 private:
  uint32_t divisor_{1}, reciprocal_{0};
};

// Bounded images can use the MCU's native division rather than software
// 64-bit arithmetic. The 16,384-side bound keeps axis products signed-32-bit
// and 8.8 colour sums (including rounding) unsigned-32-bit without overflow.
struct ResampleAxis32 {
  int first, last, begin, end, total;
  int source_size, target_size;

  static ResampleAxis32 at(int source, int target, int pixel) {
    if (source >= target) {
      const int begin = pixel * source, end = begin + source;
      return {begin / target, (end - 1) / target, begin, end, source, source, target};
    }
    const int total = target * 2;
    const int position = std::clamp((pixel * 2 + 1) * source - target, 0, (source - 1) * total);
    const int first = position / total, fraction = position % total;
    return {first, first + (fraction != 0), fraction, 0, total, source, target};
  }

  uint32_t weight(int pixel) const {
    if (source_size < target_size) return pixel == first ? total - begin : begin;
    return std::min(end, (pixel + 1) * target_size) - std::max(begin, pixel * target_size);
  }
};

// Consumes source rows in order, so software JPEG decoding needs no full-size
// intermediate image. Only vertical interpolation between distinct source
// rows needs a second filtered row alongside the accumulator.
class ScanlineResampler {
 public:
  enum class RowResult { MORE, DONE, ERROR };
  static size_t workspace_size(int visible_width, int source_height, int content_height) {
    if (visible_width <= 0 || source_height <= 0 || content_height <= 0) return 0;
    const size_t rows = needs_previous_row_(source_height, content_height) ? 2 : 1;
    const size_t bytes_per_column = 3 * (sum_size_(source_height, content_height) + rows * sizeof(uint16_t));
    if (static_cast<size_t>(visible_width) > SIZE_MAX / bytes_per_column) return 0;
    return static_cast<size_t>(visible_width) * bytes_per_column;
  }

  bool configure(int source_width, int source_height, int content_width, int content_height,
                 int target_width, int target_height, int offset_x, int offset_y,
                 void *workspace, size_t workspace_bytes) {
    if (source_width <= 0 || source_height <= 0 || content_width <= 0 || content_height <= 0 ||
        target_width <= 0 || target_height <= 0) return false;
    x0_ = std::max(0, offset_x);
    x1_ = std::min<int64_t>(target_width, static_cast<int64_t>(offset_x) + content_width);
    y_ = std::max(0, offset_y);
    y1_ = std::min<int64_t>(target_height, static_cast<int64_t>(offset_y) + content_height);
    if (x1_ <= x0_ || y1_ <= y_ || !workspace) return false;
    const size_t needed = workspace_size(x1_ - x0_, source_height, content_height);
    if (!needed || workspace_bytes < needed) return false;
    source_width_ = source_width;
    source_height_ = source_height;
    content_width_ = content_width;
    content_height_ = content_height;
    offset_x_ = offset_x;
    offset_y_ = offset_y;
    channels_ = static_cast<size_t>(x1_ - x0_) * 3;
    sum_ = workspace;
    const size_t sum_bytes = channels_ * sum_size_(source_height, content_height);
    rows_[0] = reinterpret_cast<uint16_t *>(static_cast<uint8_t *>(workspace) + sum_bytes);
    // During reduction the accumulator holds all contributions from earlier rows.
    rows_[1] = needs_previous_row_(source_height, content_height) ? rows_[0] + channels_ : rows_[0];
    std::memset(sum_, 0, sum_bytes);
    accumulated_ = false;
    horizontal_axes_ = nullptr;
    next_source_y_ = 0;
    row_pending_ = false;
    if (fast_dimensions_supported()) {
      horizontal_divider_.configure(source_width_ >= content_width_ ? source_width_ : content_width_ * 2);
      vertical_divider_.configure((source_height_ >= content_height_ ? source_height_ : content_height_ * 2) * 256);
    }
    return true;
  }

  // read_pixel(x) returns an RGB888 colour from the current source row.
  // emit(x, y, colour) writes directly into the already-allocated target.
  template<typename ReadPixel, typename Emit>
  bool push_row(int source_y, ReadPixel read_pixel, Emit emit) {
    return push_row_<ResampleAxis, uint64_t>(source_y, read_pixel, emit, nullptr, SIZE_MAX) == RowResult::DONE;
  }

  bool fast_dimensions_supported() const {
    return source_width_ <= 16384 && source_height_ <= 16384 &&
           content_width_ <= 16384 && content_height_ <= 16384;
  }
  size_t visible_width() const { return x1_ - x0_; }
  bool cache_horizontal_axes(ResampleAxis32 *axes, size_t count) {
    if (!sum_ || !axes || count < visible_width() || !fast_dimensions_supported()) return false;
    for (int x = x0_; x < x1_; ++x)
      axes[x - x0_] = ResampleAxis32::at(source_width_, content_width_, x - offset_x_);
    horizontal_axes_ = axes;
    return true;
  }

  // Use one push method consistently for a configured frame. Large or extreme
  // fitted dimensions retain the original wide-arithmetic filter.
  template<typename ReadPixel, typename Emit>
  ARTWORK_RESAMPLE_INLINE bool push_row_fast(int source_y, ReadPixel read_pixel, Emit emit) {
    if (!fast_dimensions_supported()) return push_row(source_y, read_pixel, emit);
    return push_row_<ResampleAxis32, uint32_t>(source_y, read_pixel, emit, horizontal_axes_, SIZE_MAX) == RowResult::DONE;
  }

  // Resume the same source row after MORE. Its horizontal filter stays cached;
  // output rows are complete before yielding, so no pixel is accumulated twice.
  template<typename ReadPixel, typename Emit>
  ARTWORK_RESAMPLE_INLINE RowResult push_row_fast_bounded(int source_y, ReadPixel read_pixel, Emit emit,
                                                         size_t output_rows) {
    if (!output_rows) return RowResult::MORE;
    if (fast_dimensions_supported())
      return push_row_<ResampleAxis32, uint32_t>(source_y, read_pixel, emit, horizontal_axes_, output_rows);
    return push_row_<ResampleAxis, uint64_t>(source_y, read_pixel, emit, nullptr, output_rows);
  }

 private:
  // Each 8.8 channel is <= 255 * 256. Even including half a divisor for
  // rounding, a total vertical weight <= 65535 fits in a 32-bit accumulator.
  // Horizontal arithmetic and extreme fitted heights keep their wide path.
  static size_t sum_size_(int source_height, int content_height) {
    const bool compact = source_height >= content_height ? source_height <= UINT16_MAX
                                                         : content_height <= UINT16_MAX / 2;
    return compact ? sizeof(uint32_t) : sizeof(uint64_t);
  }

  static bool needs_previous_row_(int source_height, int content_height) {
    return source_height > 1 && content_height > source_height;
  }

  template<typename Sum> ARTWORK_RESAMPLE_INLINE Sum divide_(Sum value, Sum divisor, const ResampleDivider32 &cached) const {
    if constexpr (std::is_same_v<Sum, uint32_t>) return cached.divide(value);
    else return value / divisor;
  }
  template<typename Axis, typename Sum, typename ReadPixel, typename Emit>
  ARTWORK_RESAMPLE_INLINE RowResult push_row_(int source_y, ReadPixel read_pixel, Emit emit, const Axis *axes,
                                             size_t output_rows) {
    if (!sum_ || source_y != next_source_y_ || source_y >= source_height_) return RowResult::ERROR;
    if (y_ >= y1_) { ++next_source_y_; return RowResult::DONE; }
    // The native path is bounded to 16384 pixels, so its storage choice is
    // compile-time constant. The wide path selects once per row, not per pixel.
    const bool compact = std::is_same_v<Sum, uint32_t> || sum_size_(source_height_, content_height_) == sizeof(uint32_t);
    const auto accumulate = [&](const uint16_t *row, Sum weight) {
      const auto add = [&](auto *sum) {
        for (size_t i = 0; i < channels_; i++) sum[i] += static_cast<Sum>(row[i]) * weight;
      };
      if (compact) add(static_cast<uint32_t *>(sum_));
      else add(static_cast<uint64_t *>(sum_));
    };
    auto vertical = Axis::at(source_height_, content_height_, y_ - offset_y_);
    if (source_y < vertical.first) { ++next_source_y_; return RowResult::DONE; }

    uint16_t *row = rows_[source_y % 2];
    if (!row_pending_) {
      for (int x = x0_; x < x1_; x++) {
        const auto horizontal = axes ? axes[x - x0_] : Axis::at(source_width_, content_width_, x - offset_x_);
        Sum r = 0, g = 0, b = 0;
        const Sum total = horizontal.total;
        for (int sx = horizontal.first; sx <= horizontal.last; sx++) {
          const auto color = read_pixel(sx);
          const Sum weight = horizontal.weight(sx);
          r += color.r * weight;
          g += color.g * weight;
          b += color.b * weight;
        }
        const size_t index = static_cast<size_t>(x - x0_) * 3;
        row[index] = divide_(r * 256 + total / 2, total, horizontal_divider_);
        row[index + 1] = divide_(g * 256 + total / 2, total, horizontal_divider_);
        row[index + 2] = divide_(b * 256 + total / 2, total, horizontal_divider_);
      }

      row_pending_ = true;
    }

    while (y_ < y1_ && vertical.first <= source_y) {
      // Adjacent enlarged output rows can share the previous source row.
      if (!accumulated_ && vertical.first < source_y) {
        if (source_y == 0 || vertical.first != source_y - 1 || source_height_ >= content_height_)
          return RowResult::ERROR;
        accumulate(rows_[(source_y - 1) % 2], vertical.weight(source_y - 1));
      }
      accumulate(row, vertical.weight(source_y));
      accumulated_ = true;
      if (source_y < vertical.last) break;
      const Sum divisor = static_cast<Sum>(vertical.total) * 256;
      const auto emit_row = [&](auto *sum) {
        for (int x = x0_; x < x1_; x++) {
          const size_t index = static_cast<size_t>(x - x0_) * 3;
          emit(x, y_, ResampleColor{
              static_cast<uint8_t>(divide_(static_cast<Sum>(sum[index]) + divisor / 2, divisor, vertical_divider_)),
              static_cast<uint8_t>(divide_(static_cast<Sum>(sum[index + 1]) + divisor / 2, divisor, vertical_divider_)),
              static_cast<uint8_t>(divide_(static_cast<Sum>(sum[index + 2]) + divisor / 2, divisor, vertical_divider_))});
        }
        std::memset(sum, 0, channels_ * sizeof(*sum));
      };
      if (compact) emit_row(static_cast<uint32_t *>(sum_));
      else emit_row(static_cast<uint64_t *>(sum_));
      accumulated_ = false;
      y_++;
      if (y_ < y1_) {
        vertical = Axis::at(source_height_, content_height_, y_ - offset_y_);
        if (--output_rows == 0 && vertical.first <= source_y) return RowResult::MORE;
      }
    }
    row_pending_ = false;
    ++next_source_y_;
    return RowResult::DONE;
  }

  int source_width_{0}, source_height_{0}, content_width_{0}, content_height_{0};
  int offset_x_{0}, offset_y_{0}, x0_{0}, x1_{0}, y_{0}, y1_{0}, next_source_y_{0};
  size_t channels_{0};
  void *sum_{nullptr};
  const ResampleAxis32 *horizontal_axes_{nullptr};
  ResampleDivider32 horizontal_divider_, vertical_divider_;
  uint16_t *rows_[2]{nullptr, nullptr};
  bool accumulated_{false}, row_pending_{false};
};

// A reduced JPEG must still have enough pixels for the fitted content, not
// necessarily the letterboxed canvas. If even the original is too small,
// retain the original rather than reducing it further.
constexpr bool jpeg_decode_size_sufficient(int width, int height, int target_width,
                                           int target_height, bool cover) {
  return cover ? width >= target_width && height >= target_height
               : width >= target_width || height >= target_height;
}

}  // namespace artwork_image
}  // namespace esphome

#undef ARTWORK_RESAMPLE_INLINE
