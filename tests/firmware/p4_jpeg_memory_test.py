"""Run the production P4 JPEG decode path with tracked hardware allocations."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
production = (root / "components/artwork_image/jpeg_image.cpp").read_text()
workspace = production.split("struct P4JpegWorkspace {", 1)[1].split(
    "static ppa_client_handle_t p4_ppa_scaler()", 1
)[0]
decode = production.split("struct P4JpegFrame {", 1)[1].split(
    "P4DecodedJpeg::~P4DecodedJpeg", 1
)[0].rsplit("\n#if", 1)[0]

worker = production.split("P4DecodedJpeg::~P4DecodedJpeg()", 1)[1].split(
    "\n#endif\n#endif", 1
)[0]
header = (root / "components/artwork_image/jpeg_image.h").read_text()
worker_types = header.split("struct P4JpegTarget {", 1)[1].split("\n#endif", 1)[0]

source = r'''
#include <algorithm>
#include <atomic>
#include <mutex>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <utility>
#include <vector>
#include "image_pipeline_policy.h"
#include "scanline_resampler.h"
#define USE_ESPCONTROL_NEXT_COVER
static std::unordered_map<void *, size_t> live;
static size_t live_bytes = 0, peak_bytes = 0;
static int allocation_count = 0, fail_allocation = 0;
static void *tracked_alloc(size_t size) {
  if (++allocation_count == fail_allocation) return nullptr;
  void *ptr = std::malloc(size);
  assert(ptr);
  live[ptr] = size;
  live_bytes += size;
  peak_bytes = std::max(peak_bytes, live_bytes);
  return ptr;
}
static void tracked_free(void *ptr) {
  if (!ptr) return;
  live_bytes -= live.at(ptr);
  assert(live.erase(ptr) == 1);
  std::free(ptr);
}
#define free tracked_free
#define heap_caps_free tracked_free
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGD(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
using esp_err_t = int;
using jpeg_decoder_handle_t = void *;
using jpeg_dec_buffer_alloc_direction_t = int;
constexpr int ESP_OK = 0, ESP_ERR_NOT_SUPPORTED = 1;
constexpr int JPEG_DEC_ALLOC_INPUT_BUFFER = 0, JPEG_DEC_ALLOC_OUTPUT_BUFFER = 1;
constexpr int JPEG_DOWN_SAMPLING_GRAY = 1, JPEG_DECODE_OUT_FORMAT_RGB565 = 0;
constexpr int JPEG_DEC_RGB_ELEMENT_ORDER_RGB = 0, JPEG_DEC_RGB_ELEMENT_ORDER_BGR = 1;
constexpr int JPEG_YUV_RGB_CONV_STD_BT601 = 0, DECODE_ERROR_OUT_OF_MEMORY = -3;
struct jpeg_decode_memory_alloc_cfg_t { int buffer_direction; };
struct jpeg_decode_picture_info_t { uint32_t width, height; int sample_method; };
struct jpeg_decode_cfg_t { int output_format, rgb_order, conv_std; };
static uint32_t source_size = 64;
static bool driver_available = true, valid_header = true, scaling_succeeds = true;
static bool patterned_rows = false;
static uint8_t *driver_pixels = nullptr, *scaled_pixels = nullptr;
static int driver_error = ESP_OK;
static std::atomic<bool> *cancel_after_hardware = nullptr;
static constexpr size_t MAX_JPEG_DOWNLOAD_SIZE = 2 * 1024 * 1024;
template<typename T> struct RAMAllocator {
  enum { ALLOC_EXTERNAL = 1 };
  int flags = 0;
  T *allocate(size_t size) {
    assert(flags == ALLOC_EXTERNAL);
    return static_cast<T *>(tracked_alloc(size));
  }
  void deallocate(T *data, size_t) { tracked_free(data); }
};
struct Color { uint8_t r, g, b, alpha; };
namespace display {
struct ColorUtil {
  static uint16_t color_to_565(Color color) {
    return ((color.r >> 3) << 11) | ((color.g >> 2) << 5) | (color.b >> 3);
  }
};
}
static jpeg_decoder_handle_t p4_jpeg_decoder() {
  return driver_available ? &driver_available : nullptr;
}
using namespace esphome::artwork_image;
struct multi_heap_info_t { size_t total_free_bytes, largest_free_block; };
static multi_heap_info_t available{32 << 20, 32 << 20};
constexpr int MALLOC_CAP_SPIRAM = 1, MALLOC_CAP_8BIT = 2;
static void heap_caps_get_info(multi_heap_info_t *info, int) { *info = available; }
constexpr int JPEG_DOWN_SAMPLING_YUV444 = 2, JPEG_DOWN_SAMPLING_YUV422 = 3, JPEG_DOWN_SAMPLING_YUV420 = 4;
#include "p4_jpeg_layout.h"
namespace p4 = esphome::artwork_image::p4;
static uint32_t source_height = 0;
static int sampling = JPEG_DOWN_SAMPLING_YUV420;
static uint32_t driver_bytes = 0;
static uint32_t millis() { return 1; }
static void *jpeg_alloc_decoder_mem(size_t size, jpeg_decode_memory_alloc_cfg_t *, size_t *capacity) {
  auto *p = tracked_alloc(size);
  *capacity = p ? size : 0;
  return p;
}
static int jpeg_decoder_get_info(const uint8_t *, size_t, jpeg_decode_picture_info_t *info) {
  *info = {source_size, source_height ? source_height : source_size, sampling};
  return valid_header ? ESP_OK : ESP_ERR_NOT_SUPPORTED;
}
static int jpeg_decoder_process(jpeg_decoder_handle_t, jpeg_decode_cfg_t *, uint8_t *,
                                size_t, uint8_t *pixels, size_t capacity, uint32_t *written) {
  driver_pixels = pixels;
  const auto stride = p4::jpeg_layout({source_size, source_height, sampling}).stride;
  for (size_t i = 0; i < capacity; i += 2) {
    pixels[i] = patterned_rows ? (i / 2) % stride : 0xE0;
    pixels[i + 1] = patterned_rows ? (i / 2) / stride : 0x07;
  }
  if (cancel_after_hardware) cancel_after_hardware->store(true);
  *written = driver_bytes ? driver_bytes : capacity;
  return driver_error;
}
namespace image { enum class ImageType { IMAGE_TYPE_RGB565, OTHER }; }
enum class ImageResizeMode { FIT, COVER };
struct Image {
  bool rgb565 = true;
  ImageResizeMode mode = ImageResizeMode::FIT;
  image::ImageType image_type() const {
    return rgb565 ? image::ImageType::IMAGE_TYPE_RGB565 : image::ImageType::OTHER;
  }
  bool is_big_endian() const { return false; }
  int target_side = 32;
  int get_bpp() const { return 16; }
  int get_fixed_width() const { return target_side; }
  int get_fixed_height() const { return target_side; }
  ImageResizeMode get_resize_mode() const { return mode; }
};
struct JpegDecoder {
  Image *image_;
  size_t decoded_bytes_ = 0;
  bool size_succeeds = true, draw_fails = false, drew_frame = false;
  void *destination = nullptr;
  bool set_size(int, int) {
    if (!size_succeeds) return false;
    destination = tracked_alloc(image_->target_side * image_->target_side * 2);
    return destination != nullptr;
  }
  bool has_failed() const { return draw_fails; }
  void draw_rgb565_frame(int, int, size_t, const uint8_t *data) {
    assert(live.count(const_cast<uint8_t *>(data)) == 1);
    drew_frame = true;  // The scratch must still be alive during the copy.
  }
  int decode_hardware_(uint8_t *, size_t);
};
static bool p4_scale_rgb565(const uint8_t *source, uint32_t, uint32_t, uint32_t,
                           uint32_t w, uint32_t h, uint8_t *&scaled, size_t &capacity) {
  assert(live.count(const_cast<uint8_t *>(source)) == 1);
  capacity = w * h * 2;
  scaled = static_cast<uint8_t *>(tracked_alloc(capacity));
  scaled_pixels = scaled;
  if (scaled) std::memset(scaled, 0x42, capacity);
  return scaled && scaling_succeeds;
}
'''
source += "struct P4JpegWorkspace {" + workspace
source += "struct P4JpegFrame {" + decode
source += "struct P4JpegTarget {" + worker_types
source += "P4DecodedJpeg::~P4DecodedJpeg()" + worker
source += r'''
// Compare the worker to the wide scanline filter on nonuniform RGB565 input.
// The sentinel also checks that FIT margins are left for the active palette.
static void check_resize(int width, int height, int side, bool cover, bool direct) {
  const auto geometry = image_resize_geometry(width, height, side, side, cover);
  P4JpegFrame frame;
  frame.width = width;
  frame.height = height;
  frame.stride = ((width + 15) & ~15) * 2;
  std::vector<uint8_t> source(frame.stride * height);
  uint32_t state = 123456;
  for (auto &byte : source) {
    state = state * 1664525u + 1013904223u;
    byte = state >> 24;
  }
  frame.data = source.data();
  for (bool big_endian : {false, true}) {
    std::vector<uint8_t> expected(side * side * 2, 0xa5), actual = expected;
    ScanlineResampler reference;
    std::vector<uint8_t> scratch(ScanlineResampler::workspace_size(
        std::min(side, geometry.content_width), height, geometry.content_height));
    assert(reference.configure(width, height, geometry.content_width, geometry.content_height,
                               side, side, geometry.offset_x, geometry.offset_y,
                               scratch.data(), scratch.size()));
    for (int y = 0; y < height; ++y) {
      const auto *row = source.data() + y * frame.stride;
      assert(reference.push_row(y, [&](int x) {
        const auto *src = row + x * 2;
        const uint16_t pixel = src[big_endian] | (src[!big_endian] << 8);
        const int r = pixel >> 11, g = (pixel >> 5) & 63, b = pixel & 31;
        return ResampleColor{uint8_t(r * 33 / 4), uint8_t(g * 65 / 16), uint8_t(b * 33 / 4)};
      }, [&](int x, int y, ResampleColor color) {
        const uint16_t pixel = display::ColorUtil::color_to_565({color.r, color.g, color.b, 255});
        auto *dst = expected.data() + (y * side + x) * 2;
        dst[big_endian] = pixel;
        dst[!big_endian] = pixel >> 8;
      }));
    }
    std::atomic<bool> cancelled{false};
    const int before = allocation_count;
    assert(resize_p4_frame(frame, geometry, big_endian, cancelled, actual.data()));
    assert(actual == expected && live.empty());
    assert(allocation_count - before == (direct ? 0 : 1));
    cancelled = true;
    assert(!resize_p4_frame(frame, geometry, big_endian, cancelled, actual.data()));
    assert(live.empty());
  }
}

int main() {
  uint8_t compressed[128]{};
  Image image;
  JpegDecoder decoder{&image};
  auto run = [&](int expected) {
    assert(decoder.decode_hardware_(compressed, sizeof(compressed)) == expected);
    tracked_free(decoder.destination);
    decoder.destination = nullptr;
    assert(live.empty());  // Success, fallback and error must all return scratch.
  };
  // With the same original and free heap, a tile can fit the hardware
  // workspace while a full-screen cover needs the scanline decoder.
  source_size = 1600;
  available = {6 * 1024 * 1024, 6 * 1024 * 1024};
  image.mode = ImageResizeMode::COVER;
  image.target_side = 320;
  run(sizeof(compressed));
  const int allocations_before_fallback = allocation_count;
  image.target_side = 800;
  run(0);
  available = {32 << 20, 4 << 20};  // Fragmented: no block fits the padded source.
  for (int side : {480, 600, 720, 800}) {
    image.target_side = side;
    run(0);
  }
  source_size = 65535;  // 65536-square padded RGB565 size exceeds a 32-bit size_t.
  run(0);
  assert(allocation_count == allocations_before_fallback);
  available = {32 << 20, 32 << 20};
  source_size = 1600;
  for (int side : {480, 600, 720, 800}) {
    image.target_side = side;
    run(sizeof(compressed));
  }
  image.target_side = 32;
  for (int i = 0; i < 300; ++i) {
    source_size = 64 + (i % 8) * 16;
    image.mode = i % 2 ? ImageResizeMode::COVER : ImageResizeMode::FIT;
    decoder.drew_frame = false;
    run(sizeof(compressed));
    assert(decoder.drew_frame && decoder.decoded_bytes_ == sizeof(compressed));
  }
  // IDF reports 360 rows for 4:2:2 and 4:4:4, and 368 for 4:2:0.
  source_size = 640;
  source_height = 360;
  for (auto mode : {JPEG_DOWN_SAMPLING_YUV422, JPEG_DOWN_SAMPLING_YUV444, JPEG_DOWN_SAMPLING_YUV420}) {
    sampling = mode;
    driver_bytes = 640 * (mode == JPEG_DOWN_SAMPLING_YUV420 ? 368 : 360) * 2;
    run(sizeof(compressed));
    --driver_bytes;
    run(0);
  }
  assert(p4::jpeg_layout({321, 180, JPEG_DOWN_SAMPLING_YUV444}).stride == 328);
  assert(p4::jpeg_layout({321, 180, JPEG_DOWN_SAMPLING_YUV422}).stride == 336);
  driver_bytes = 0;
  // Fail input, output and scaling allocation. Scaling can fall back to CPU.
  image.mode = ImageResizeMode::COVER;
  for (int nth = 1; nth <= 3; ++nth) {
    fail_allocation = allocation_count + nth;
    run(nth == 3 ? sizeof(compressed) : 0);
  }
  fail_allocation = 0;
  driver_error = ESP_ERR_NOT_SUPPORTED;
  run(0);
  driver_error = ESP_OK;
  for (auto mode : {ImageResizeMode::FIT, ImageResizeMode::COVER}) {
    image.mode = mode;
    decoder.size_succeeds = false;
    run(DECODE_ERROR_OUT_OF_MEMORY);
    decoder.size_succeeds = true;
    decoder.draw_fails = true;
    run(DECODE_ERROR_OUT_OF_MEMORY);
    decoder.draw_fails = false;
  }
  scaling_succeeds = false;
  run(sizeof(compressed));
  valid_header = false;
  run(0);
  valid_header = true;
  driver_available = false;
  run(0);
  driver_available = true;
  image.rgb565 = false;
  run(0);

  // Model a 10-inch display with a 256 KiB hardware input copy and a
  // 1600-square RGB565 source. At peak, only the source and one 800-square
  // surface should overlap. The downloaded JPEG and current display frame
  // are owned by the caller and excluded from both sides of the comparison.
  static uint8_t large_jpeg[256 * 1024]{};
  image.rgb565 = true;
  image.target_side = 800;
  source_size = 1600;
  source_height = 0;
  const size_t source_bytes = source_size * source_size * 2;
  const size_t target_bytes = image.target_side * image.target_side * 2;
  auto check_peak = [&](ImageResizeMode mode, bool scale_ok, const char *label) {
    image.mode = mode;
    scaling_succeeds = scale_ok;
    peak_bytes = 0;
    assert(decoder.decode_hardware_(large_jpeg, sizeof(large_jpeg)) == sizeof(large_jpeg));
    tracked_free(decoder.destination);
    decoder.destination = nullptr;
    assert(live.empty());
    std::printf("%s peak: %zu bytes\n", label, peak_bytes);
    assert(peak_bytes <= source_bytes + target_bytes);
  };
  check_peak(ImageResizeMode::COVER, true, "P4 hardware scale");
  check_peak(ImageResizeMode::COVER, false, "P4 scale fallback");
  check_peak(ImageResizeMode::FIT, true, "P4 fit");
  compressed[0] = 0xFF;
  compressed[1] = 0xD8;
  std::atomic<bool> cancelled{false};
  // Native-size frames, including MCU-padded rows, must retain decoder
  // ownership and present tightly packed RGB565 pixels to the display.
  patterned_rows = true;
  for (unsigned width : {32u, 31u}) {
    source_size = width;
    source_height = 29;
    const size_t padded = p4::jpeg_layout({width, source_height, sampling}).bytes;
    const P4JpegTarget exact{int(width), 29, true, false, true};
    P4DecodedJpeg frame;
    const int before = allocation_count;
    available = {IMAGE_PIPELINE_NEXT_COVER_PSRAM_HEADROOM_BYTES + padded + sizeof(compressed), padded};
    peak_bytes = 0;
    decode_p4_jpeg_in_background(compressed, sizeof(compressed), exact, cancelled, frame);
    assert(frame.data && frame.data == driver_pixels && frame.size == width * 29 * 2);
    assert(allocation_count == before + 2 && live.size() == 1 && live_bytes == padded);
    assert(peak_bytes == padded + sizeof(compressed));
    for (unsigned y = 0; y < 29; ++y) {
      for (unsigned x = 0; x < width; ++x) {
        const auto *pixel = frame.data + (y * width + x) * 2;
        assert(pixel[0] == x && pixel[1] == y);
      }
    }
  }
  assert(live.empty());
  patterned_rows = false;
  // A 1600px source and 800px cover can share the same memory budget
  // whether PPA succeeds or the CPU must resample after a scale failure.
  source_size = 1600;
  source_height = 0;
  large_jpeg[0] = 0xff;
  large_jpeg[1] = 0xd8;
  const P4JpegTarget cover{800, 800, true, false, true};
  const size_t fallback_peak = source_bytes + target_bytes;
  const size_t required = IMAGE_PIPELINE_NEXT_COVER_PSRAM_HEADROOM_BYTES + fallback_peak;
  for (auto memory : {multi_heap_info_t{required - 1, source_bytes}, multi_heap_info_t{required, source_bytes - 1}}) {
    available = memory;
    P4DecodedJpeg frame;
    const int before = allocation_count;
    decode_p4_jpeg_in_background(large_jpeg, sizeof(large_jpeg), cover, cancelled, frame);
    assert(!frame.data && allocation_count == before);
  }
  available = {required, source_bytes};
  for (bool scale : {true, false}) {
    scaling_succeeds = scale;
    P4DecodedJpeg frame;
    const int before = allocation_count;
    peak_bytes = 0;
    decode_p4_jpeg_in_background(large_jpeg, sizeof(large_jpeg), cover, cancelled, frame);
    assert(frame.data && frame.size == target_bytes && live.size() == 1 && live_bytes == target_bytes);
    if (scale) {
      assert(frame.data == scaled_pixels && allocation_count == before + 3);
      assert(frame.data[0] == 0x42 && frame.data[target_bytes - 1] == 0x42);
      assert(peak_bytes == source_bytes + target_bytes);
    } else {
      assert(allocation_count == before + 4);  // Input, source, failed PPA, target. No filter scratch.
      assert(frame.data[0] == 0xe0 && frame.data[target_bytes - 1] == 0x07);
      assert(peak_bytes == fallback_peak);
    }
  }
  assert(live.empty());
  check_resize(1600, 1600, 800, false, true);
  for (bool crop : {false, true}) {
    const int side = crop ? 44 : 60;
    check_resize(60, 44, side, crop, true);
    check_resize(44, 60, side, crop, true);
    check_resize(120, 88, side, crop, true);
    check_resize(88, 120, side, crop, true);
    check_resize(119, 88, side, crop, false);  // Near 2:1 must retain the full filter.
  }
  source_size = 128;
  const P4JpegTarget target{32, 32, false, false, true};
  // The 4:1 path still needs the general filter and must budget its scratch.
  const size_t filtered_peak = 128 * 128 * 2 + 32 * 32 * 2 + ScanlineResampler::workspace_size(32, 128, 32);
  {
    P4DecodedJpeg frame;
    available = {IMAGE_PIPELINE_NEXT_COVER_PSRAM_HEADROOM_BYTES + filtered_peak - 1, 128 * 128 * 2};
    const int before = allocation_count;
    decode_p4_jpeg_in_background(compressed, sizeof(compressed), target, cancelled, frame);
    assert(!frame.data && allocation_count == before);
    ++available.total_free_bytes;
  }
  {
    P4DecodedJpeg frame;
    peak_bytes = 0;
    decode_p4_jpeg_in_background(compressed, sizeof(compressed), target, cancelled, frame);
    assert(peak_bytes == filtered_peak);
    assert(frame.data && frame.size == 32 * 32 * 2);
    assert(frame.geometry.width == 32 && frame.geometry.height == 32);
    assert(live.size() == 1 && live.count(frame.data) == 1);
    for (size_t offset = 0; offset < frame.size; offset += 2)
      assert(frame.data[offset] == 0xE0 && frame.data[offset + 1] == 0x07);
  }
  assert(live.empty());
  available = {16 << 20, 16 << 20};
  for (int nth = 1; nth <= 4; ++nth) {
    fail_allocation = allocation_count + nth;
    P4DecodedJpeg frame;
    decode_p4_jpeg_in_background(compressed, sizeof(compressed), target, cancelled, frame);
    assert(!frame.data && live.empty());
  }
  fail_allocation = 0;
  {
    cancel_after_hardware = &cancelled;
    P4DecodedJpeg frame;
    const int before = allocation_count;
    decode_p4_jpeg_in_background(compressed, sizeof(compressed), cover, cancelled, frame);
    assert(!frame.data && live.empty() && allocation_count == before + 2);  // Skip the PPA allocation.
  }
}
'''

with tempfile.TemporaryDirectory() as tmp:
    cpp, binary = Path(tmp) / "test.cpp", Path(tmp) / "test"
    (Path(tmp) / "driver").mkdir()
    (Path(tmp) / "driver/jpeg_decode.h").touch()
    cpp.write_text(source)
    subprocess.run([sys.argv[1] if len(sys.argv) > 1 else "c++", "-std=c++20", "-I", tmp, "-I", str(root / "components/artwork_image"),
                    "-Wall", "-Wextra", "-Werror", "-Wno-unused-variable",
                    str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
