"""Exercise production decoder error classification with controlled backends."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
component = root / "components/artwork_image"
implementation = (component / "artwork_image.cpp").read_text()
methods = []
for name in ("create_decoder_", "decode_buffered_data_", "resize_", "discard_decode_buffer_",
             "request_update_rgb565_frame"):
    match = re.search(rf"^(?:bool|size_t|void) ArtworkImage::{name}\(.*?^\}}", implementation, re.M | re.S)
    assert match, name
    methods.append(match[0])
errors = re.search(r"enum DecodeError : int \{.*?\};",
                   (component / "image_decoder.h").read_text(), re.S)
assert errors
jpeg = re.search(r"^int HOT JpegDecoder::decode\(.*?^\}",
                 (component / "jpeg_image.cpp").read_text(), re.M | re.S)
assert jpeg

source = r'''
#include <array>
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "image_pipeline_policy.h"
#include "transfer_observer.h"
using namespace esphome::artwork_image;
using std::make_unique;
#define USE_ARTWORK_IMAGE_GIF_SUPPORT
#define USE_ARTWORK_IMAGE_JPEG_SUPPORT
#define USE_ARTWORK_IMAGE_PNG_SUPPORT
#define USE_ARTWORK_IMAGE_BMP_SUPPORT
#define ESP_LOGD(...) ((void)0)
#define ESP_LOGV(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
uint32_t millis() { return 50; }
''' + errors[0] + r'''
enum class ImageFormat { AUTO, GIF, JPEG, PNG, BMP, HEIC };
struct ArtworkImage;
int prepare_result = 0, decode_result = 0, decoders_alive = 0;
struct Decoder {
  explicit Decoder(ArtworkImage*) { ++decoders_alive; }
  ~Decoder() { --decoders_alive; }
  int prepare(size_t) { return prepare_result; }
  int decode(uint8_t*, size_t) { return decode_result; }
};
using GifDecoder = Decoder;
using JpegDecoder = Decoder;
using PngDecoder = Decoder;
using BmpDecoder = Decoder;
namespace esphome { using std::make_unique; }
struct DownloadBuffer {
  std::array<uint8_t, 8> bytes{};
  size_t offset = 0;
  size_t unread() const { return bytes.size() - offset; }
  uint8_t* data() { return bytes.data() + offset; }
  void read(size_t count) { assert(count <= unread()); offset += count; }
};
enum class ImageResizeMode { FIT, COVER };
enum class ImageType { IMAGE_TYPE_RGB565 };
struct Allocator {
  bool fail = true;
  uint8_t* allocate(size_t size) {
    if (fail) return nullptr;
    auto* data = static_cast<uint8_t*>(malloc(size));
    assert(data);
    memset(data, 0xa5, size);
    return data;
  }
  void deallocate(uint8_t* data, size_t) { free(data); }
  size_t get_max_free_block_size() { return 0; }
};
struct ArtworkImage {
  bool gif_decoding_ = false;
  uint32_t decode_started_ms_ = 0;
  std::unique_ptr<Decoder> decoder_;
  DownloadBuffer download_buffer_;
  TransferFailure transfer_failure_ = TransferFailure::CONTENT;
  Allocator allocator_;
  uint8_t* decode_buffer_ = nullptr;
  int fixed_width_ = 32, fixed_height_ = 32;
  int decode_buffer_width_ = 0, decode_buffer_height_ = 0;
  int decode_content_width_ = 0, decode_content_height_ = 0;
  int decode_offset_x_ = 0, decode_offset_y_ = 0;
  ImageResizeMode resize_mode_ = ImageResizeMode::FIT;
  std::vector<int> retired_buffers_;
  ~ArtworkImage() { allocator_.deallocate(decode_buffer_, get_decode_buffer_size_()); }
  bool is_auto_resize_() const { return false; }
  size_t get_buffer_size_(int width, int height) const { return size_t(width) * height * 2; }
  size_t get_decode_buffer_size_() const { return get_buffer_size_(decode_buffer_width_, decode_buffer_height_); }
  size_t retired_buffer_bytes_() const { return 0; }
  void cleanup_retired_buffers_(bool) { retired_buffers_.clear(); }
  size_t cleared = 0;
  void initialize_decode_buffer_() {
    cleared += get_decode_buffer_size_();
    memset(decode_buffer_, 0, get_decode_buffer_size_());
  }
  ImageType type_ = ImageType::IMAGE_TYPE_RGB565;
  int get_bpp() const { return 16; }
  int last_http_status_ = 0;
  bool last_error_was_ha_media_proxy_ = false;
  std::string url_;
  std::vector<uint8_t> displayed;
  struct Finished {
    int calls = 0;
    void call(bool cached) { assert(cached); ++calls; }
  } download_finished_callback_;
  bool is_busy_() const { return decoder_ != nullptr; }
  void discard_decode_buffer_();
  bool promote_decode_buffer_() {
    displayed.assign(decode_buffer_, decode_buffer_ + get_decode_buffer_size_());
    discard_decode_buffer_();
    return true;
  }
  bool request_update_rgb565_frame(const std::string &, int, int,
                                   const std::function<bool(uint8_t *, size_t)> &);
  void suspend_hidden_animations_() {}
  size_t resize_(int, int, bool initialize = true);
  bool create_decoder_(ImageFormat, size_t);
  bool decode_buffered_data_();
};
''' + "\n".join(methods) + r'''
namespace s3 {
#define CONFIG_IDF_TARGET_ESP32S3
#define HOT
struct JpegDecoder {
  size_t download_size_ = 8;
  bool decode_started_ = false;
  int setup_result = 0, scans = 0;
  int start_decode_(uint8_t*, size_t) { decode_started_ = setup_result == 0; return setup_result; }
  int decode_scanlines_() { ++scans; return 8; }
  int decode(uint8_t*, size_t);
};
''' + jpeg[0] + r'''
}
int main() {
  {
    ArtworkImage image;
    image.allocator_.fail = false;
    auto complete = [](uint8_t* data, size_t size) {
      assert(size == 2048 && data[0] == 0xa5 && data[size - 1] == 0xa5);
      memset(data, 0x2a, size);
      return true;
    };
    assert(image.request_update_rgb565_frame("first", 32, 32, complete));
    assert(image.cleared == 0 && image.displayed == std::vector<uint8_t>(2048, 0x2a));
    // Ordinary decoders must still get a cleared buffer. Reusing that
    // allocation for a cache read must skip a second clear.
    assert(image.resize_(32, 32) == 2048 && image.cleared == 2048);
    assert(image.decode_buffer_[0] == 0 && image.decode_buffer_[2047] == 0);
    memset(image.decode_buffer_, 0xc7, 2048);
    auto partial = [](uint8_t* data, size_t size) {
      assert(data[0] == 0xc7 && data[size - 1] == 0xc7);
      memset(data, 0xff, size / 2);
      return false;
    };
    assert(!image.request_update_rgb565_frame("partial", 32, 32, partial));
    assert(image.cleared == 2048 && !image.decode_buffer_);
    assert(!image.request_update_rgb565_frame("wrong size", 32, 31, complete));
    image.allocator_.fail = true;
    assert(!image.request_update_rgb565_frame("allocation failure", 32, 32, complete));
    assert(image.url_ == "first" && image.download_finished_callback_.calls == 1);
    assert(image.displayed == std::vector<uint8_t>(2048, 0x2a));
  }
  {
    uint8_t data[8]{};
    s3::JpegDecoder jpeg;
    assert(jpeg.decode(data, 7) == 0 && !jpeg.decode_started_);
    jpeg.setup_result = DECODE_ERROR_OUT_OF_MEMORY;
    assert(jpeg.decode(data, 8) == DECODE_ERROR_OUT_OF_MEMORY && !jpeg.scans);
    jpeg.setup_result = 0;
    assert(jpeg.decode(data, 8) == 0 && jpeg.decode_started_ && !jpeg.scans);
    assert(jpeg.decode(data, 8) == 8 && jpeg.scans == 1);
  }
  {
    ArtworkImage image;
    prepare_result = 0;
    assert(image.create_decoder_(ImageFormat::GIF, 8));
    assert(image.resize_(480, 480) == 0);
    assert(image.transfer_failure_ == TransferFailure::RESOURCE);
    assert(!image.decode_buffer_ && image.decode_buffer_width_ == 0);
    // GIF's frame writer can collapse this allocation failure into INVALID_TYPE.
    // The allocation origin must survive that return through the real receiver.
    decode_result = DECODE_ERROR_INVALID_TYPE;
    assert(!image.decode_buffered_data_());
    assert(image.transfer_failure_ == TransferFailure::RESOURCE);
    image.transfer_failure_ = TransferFailure::CONTENT;
    image.allocator_.fail = false;
    assert(image.resize_(480, 480) == 2048);
    assert(image.transfer_failure_ == TransferFailure::CONTENT);
  }
  for (auto format : {ImageFormat::GIF, ImageFormat::JPEG, ImageFormat::PNG, ImageFormat::BMP}) {
    for (int error : {DECODE_ERROR_INVALID_TYPE, DECODE_ERROR_UNSUPPORTED_FORMAT,
                      DECODE_ERROR_OUT_OF_MEMORY}) {
      ArtworkImage image;
      prepare_result = error;
      assert(!image.create_decoder_(format, 8));
      assert(!image.decoder_ && decoders_alive == 0);
      assert(image.download_buffer_.unread() == 8);
      assert(image.transfer_failure_ == (error == DECODE_ERROR_OUT_OF_MEMORY
                                              ? TransferFailure::RESOURCE : TransferFailure::CONTENT));
    }
    for (int error : {DECODE_ERROR_INVALID_TYPE, DECODE_ERROR_UNSUPPORTED_FORMAT,
                      DECODE_ERROR_OUT_OF_MEMORY}) {
      ArtworkImage image;
      prepare_result = 0;
      assert(image.create_decoder_(format, 8));
      decode_result = error;
      assert(!image.decode_buffered_data_());
      assert(image.download_buffer_.unread() == 8 && image.decode_started_ms_ == 50);
      assert(image.transfer_failure_ == (error == DECODE_ERROR_OUT_OF_MEMORY
                                              ? TransferFailure::RESOURCE : TransferFailure::CONTENT));
    }
    for (int consumed : {0, 3, 8, 9}) {
      ArtworkImage image;
      prepare_result = 0;
      assert(image.create_decoder_(format, 8));
      decode_result = consumed;
      assert(image.decode_buffered_data_() == (consumed <= 8));
      assert(image.transfer_failure_ == TransferFailure::CONTENT);
      assert(image.download_buffer_.unread() == static_cast<size_t>(consumed <= 8 ? 8 - consumed : 8));
    }
  }
  assert(decoders_alive == 0);
  ArtworkImage empty;
  assert(empty.decode_buffered_data_());
  assert(!empty.create_decoder_(ImageFormat::HEIC, 8));
  assert(!empty.create_decoder_(ImageFormat::AUTO, 8));
  assert(empty.transfer_failure_ == TransferFailure::CONTENT);
}
'''
with tempfile.TemporaryDirectory(prefix="artwork-decoder-failure-") as temp:
    cpp = Path(temp) / "decoder.cpp"
    cpp.write_text(source)
    binary = Path(temp) / "decoder"
    subprocess.run([sys.argv[1], "-std=c++17", "-Wall", "-Wextra", "-Werror", "-UNDEBUG",
                    "-I" + str(component), str(cpp), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
    print("Decoder allocation origins, preparation/decode status and content handling passed")
