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
decode = production.split("int JpegDecoder::decode_hardware_", 1)[1].split("\n#endif", 1)[0]
scale = production[production.index("static constexpr uint32_t PPA_SCALE_FRACTIONAL_STEPS"):
                   production.index("\n#endif", production.index("static bool p4_scale_rgb565"))]

source = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include "image_pipeline_policy.h"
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
static int driver_error = ESP_OK;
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
static int jpeg_decoder_get_info(uint8_t *, size_t, jpeg_decode_picture_info_t *info) {
  *info = {source_size, source_height ? source_height : source_size, sampling};
  return valid_header ? ESP_OK : ESP_ERR_NOT_SUPPORTED;
}
static int jpeg_decoder_process(jpeg_decoder_handle_t, jpeg_decode_cfg_t *, uint8_t *,
                                size_t, uint8_t *, size_t capacity, uint32_t *written) {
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
  int target_height = 0;
  bool local = false;
  bool is_direct_container_stream() const { return local; }
  int get_bpp() const { return 16; }
  int get_fixed_width() const { return target_side; }
  int get_fixed_height() const { return target_height ? target_height : target_side; }
  ImageResizeMode get_resize_mode() const { return mode; }
};
struct JpegDecoder {
  Image *image_;
  size_t decoded_bytes_ = 0;
  bool size_succeeds = true, draw_fails = false, drew_frame = false;
  void *destination = nullptr;
  bool set_size(int, int) {
    if (!size_succeeds) return false;
    destination = tracked_alloc(image_->get_fixed_width() * image_->get_fixed_height() * 2);
    return destination != nullptr;
  }
  bool has_failed() const { return draw_fails; }
  void draw_rgb565_frame(int width, int height, size_t stride, const uint8_t *data) {
    if (image_->local && scaling_succeeds) {
      assert(width == image_->get_fixed_width() && height == image_->get_fixed_height());
      const bool wide = width > height;
      assert(stride == (wide ? 603 : 368) * 2);
      auto *base = const_cast<uint8_t *>(data) - (wide ? stride : 2);
      assert(live.at(base) >= size_t(data - base) + (height - 1) * stride + width * 2);
    } else {
      assert(live.count(const_cast<uint8_t *>(data)) == 1);
    }
    drew_frame = true;  // The scratch must still be alive during the copy.
  }
  int decode_hardware_(uint8_t *, size_t);
};
using ppa_client_handle_t = void *;
static ppa_client_handle_t p4_ppa_scaler() { return &driver_available; }
constexpr int MALLOC_CAP_DMA = 4, PPA_SRM_COLOR_MODE_RGB565 = 0;
constexpr int PPA_SRM_ROTATION_ANGLE_0 = 0, PPA_TRANS_MODE_BLOCKING = 0;
struct ppa_srm_oper_config_t {
  struct Surface {
    const uint8_t *buffer;
    size_t buffer_size;
    uint32_t pic_w, pic_h, block_w, block_h, block_offset_x, block_offset_y;
    int srm_cm;
  } in, out;
  float scale_x, scale_y;
  int mode, rotation_angle;
};
static void *heap_caps_aligned_alloc(size_t alignment, size_t size, int) {
  assert(size % alignment == 0);
  return tracked_alloc(size);
}
static int ppa_do_scale_rotate_mirror(ppa_client_handle_t, ppa_srm_oper_config_t *config) {
  const auto &in = config->in, &out = config->out;
  assert(live.count(const_cast<uint8_t *>(in.buffer)) == 1);
  assert(live.at(const_cast<uint8_t *>(out.buffer)) >= out.pic_w * out.pic_h * 2);
  assert(config->scale_x == config->scale_y);
  assert(uint32_t(in.block_w * config->scale_x) == out.pic_w);
  assert(uint32_t(in.block_h * config->scale_y) == out.pic_h);
  if (source_size == 256) {
    assert(config->scale_x == 38.0f / 16);
    assert(in.block_w == (out.pic_w == 603 ? 254 : 155));
    assert(in.block_h == (out.pic_h == 603 ? 254 : 155));
  }
  return scaling_succeeds ? ESP_OK : ESP_ERR_NOT_SUPPORTED;
}
'''
source += "struct P4JpegWorkspace {" + workspace
source += scale + "\n"
source += "int JpegDecoder::decode_hardware_" + decode
source += r'''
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
  // A 603 x 366 card used to zoom into just 201 x 122 source pixels.
  // Check the PPA operation, centred trimming and software fallback both ways.
  image.local = true;
  image.mode = ImageResizeMode::COVER;
  source_size = 256;
  for (int width : {603, 366}) {
    image.target_side = width;
    image.target_height = width == 603 ? 366 : 603;
    run(sizeof(compressed));
    scaling_succeeds = false;
    run(sizeof(compressed));
    scaling_succeeds = true;
  }
  image.local = false;
  image.target_height = 0;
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
}
'''

with tempfile.TemporaryDirectory() as tmp:
    cpp, binary = Path(tmp) / "test.cpp", Path(tmp) / "test"
    (Path(tmp) / "driver").mkdir()
    (Path(tmp) / "driver/jpeg_decode.h").touch()
    cpp.write_text(source)
    subprocess.run([sys.argv[1] if len(sys.argv) > 1 else "c++", "-std=c++17", "-I", tmp, "-I", str(root / "components/artwork_image"),
                    "-Wall", "-Wextra", "-Werror", "-Wno-unused-variable",
                    str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
