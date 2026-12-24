#include "jpeg_image.h"
#ifdef USE_ARTWORK_IMAGE_JPEG_SUPPORT

#include "esphome/components/display/display_buffer.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esp_heap_caps.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "artwork_image.h"
#include "image_pipeline_policy.h"
#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
#include "p4_jpeg_layout.h"
#include "driver/ppa.h"
#endif
static const char *const TAG = "artwork_image.jpeg";

namespace esphome {
namespace artwork_image {

static void jpeg_error_exit(j_common_ptr cinfo) {
  auto *err = reinterpret_cast<JpegErrorMgr *>(cinfo->err);
  (*(cinfo->err->format_message))(cinfo, err->message);
  longjmp(err->setjmp_buffer, 1);
}

static constexpr size_t MAX_JPEG_DOWNLOAD_SIZE = 2 * 1024 * 1024;  // 2 MB
static constexpr uint32_t JPEG_DECODE_BUDGET_MS = 12;

#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
static jpeg_decoder_handle_t p4_jpeg_decoder() {
  static jpeg_decoder_handle_t decoder = nullptr;
  static bool attempted = false;
  if (!attempted) {
    attempted = true;
    jpeg_decode_engine_cfg_t config{};
    config.intr_priority = 0;
    config.timeout_ms = 100;
    esp_err_t err = jpeg_new_decoder_engine(&config, &decoder);
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "Could not initialize ESP32-P4 JPEG hardware (error %d); using software decoder", err);
      decoder = nullptr;
    }
  }
  return decoder;
}

// Scratch belongs to one synchronous decode. Keeping the largest source image
// here between tracks can retain several megabytes after the artwork changes.
struct P4JpegWorkspace {
  uint8_t *input{nullptr};
  size_t input_capacity{0};
  uint8_t *output{nullptr};
  size_t output_capacity{0};
  uint8_t *scaled{nullptr};
  size_t scaled_capacity{0};

  P4JpegWorkspace() = default;
  P4JpegWorkspace(const P4JpegWorkspace &) = delete;
  P4JpegWorkspace &operator=(const P4JpegWorkspace &) = delete;
  ~P4JpegWorkspace() {
    free(this->input);
    free(this->output);
    heap_caps_free(this->scaled);
  }
};

static bool p4_ensure_jpeg_buffer(uint8_t *&buffer, size_t &capacity, size_t required,
                                  jpeg_dec_buffer_alloc_direction_t direction) {
  if (buffer != nullptr && capacity >= required) return true;
  free(buffer);
  buffer = nullptr;
  capacity = 0;
  jpeg_decode_memory_alloc_cfg_t config{};
  config.buffer_direction = direction;
  buffer = static_cast<uint8_t *>(jpeg_alloc_decoder_mem(required, &config, &capacity));
  return buffer != nullptr && capacity >= required;
}

static ppa_client_handle_t p4_ppa_scaler() {
  static ppa_client_handle_t client = nullptr;
  static bool attempted = false;
  if (!attempted) {
    attempted = true;
    ppa_client_config_t config{};
    config.oper_type = PPA_OPERATION_SRM;
    config.max_pending_trans_num = 1;
    if (ppa_register_client(&config, &client) != ESP_OK) client = nullptr;
  }
  return client;
}

static constexpr uint32_t PPA_SCALE_FRACTIONAL_STEPS = 16;
static constexpr uint32_t PPA_MAX_SCALE_UNITS = 4095;

static bool p4_scale_rgb565(const uint8_t *source, uint32_t source_stride_pixels,
                            uint32_t source_height, const P4CoverScalePlan &plan,
                            uint8_t *&scaled, size_t &scaled_capacity) {
  ppa_client_handle_t client = p4_ppa_scaler();
  if (client == nullptr || source == nullptr || !plan.valid) return false;
  size_t target_size = static_cast<size_t>(plan.output_width) * plan.output_height * 2;
  static constexpr size_t PPA_BUFFER_ALIGNMENT = 64;
  size_t required_capacity =
      (target_size + PPA_BUFFER_ALIGNMENT - 1) & ~(PPA_BUFFER_ALIGNMENT - 1);
  if (scaled == nullptr || scaled_capacity < required_capacity) {
    heap_caps_free(scaled);
    scaled = static_cast<uint8_t *>(heap_caps_aligned_alloc(
        PPA_BUFFER_ALIGNMENT, required_capacity, MALLOC_CAP_DMA | MALLOC_CAP_SPIRAM));
    scaled_capacity = scaled != nullptr ? required_capacity : 0;
  }
  if (scaled == nullptr) return false;

  memset(scaled, 0, target_size);

  ppa_srm_oper_config_t config{};
  config.in.buffer = source;
  config.in.pic_w = source_stride_pixels;
  config.in.pic_h = source_height;
  config.in.block_w = plan.crop_width;
  config.in.block_h = plan.crop_height;
  config.in.block_offset_x = plan.crop_x;
  config.in.block_offset_y = plan.crop_y;
  config.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
  config.out.buffer = scaled;
  config.out.buffer_size = scaled_capacity;
  config.out.pic_w = plan.output_width;
  config.out.pic_h = plan.output_height;
  config.out.block_offset_x = 0;
  config.out.block_offset_y = 0;
  config.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
  config.rotation_angle = PPA_SRM_ROTATION_ANGLE_0;
  config.scale_x = static_cast<float>(plan.scale_units) / PPA_SCALE_FRACTIONAL_STEPS;
  config.scale_y = config.scale_x;
  config.mode = PPA_TRANS_MODE_BLOCKING;
  esp_err_t err = ppa_do_scale_rotate_mirror(client, &config);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "ESP32-P4 PPA scaling failed (error %d); using CPU scaling", err);
    return false;
  }
  return true;
}
#endif

JpegDecoder::~JpegDecoder() { this->cleanup_(); }

int JpegDecoder::prepare(size_t download_size) {
  if (download_size > MAX_JPEG_DOWNLOAD_SIZE) {
    ESP_LOGE(TAG, "JPEG too large to decode: %zu bytes (max %zu). Consider using a smaller image URL.",
             download_size, MAX_JPEG_DOWNLOAD_SIZE);
    return DECODE_ERROR_OUT_OF_MEMORY;
  }
  ImageDecoder::prepare(download_size);
  auto size = this->image_->resize_download_buffer(download_size);
  if (size < download_size) {
    ESP_LOGE(TAG, "Download buffer resize failed!");
    return DECODE_ERROR_OUT_OF_MEMORY;
  }
  return 0;
}

int HOT JpegDecoder::decode(uint8_t *buffer, size_t size) {
  if (this->download_size_ == 0) {
    ESP_LOGV(TAG, "Waiting for HTTP transfer to finish before decoding JPEG with unknown length");
    return 0;
  }
  if (size < this->download_size_) {
    ESP_LOGV(TAG, "Download not complete. Size: %zu/%zu", size, this->download_size_);
    return 0;
  }
#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
  if (!this->decode_started_ && this->image_->hardware_acceleration_enabled()) {
    int hardware_result = this->decode_hardware_(buffer, size);
    if (hardware_result != 0) return hardware_result;
    ESP_LOGD(TAG, "Using software JPEG fallback on ESP32-P4");
  }
#endif
  if (!this->decode_started_) {
    int ret = this->start_decode_(buffer, size);
    if (ret < 0) {
      return ret;
    }
#if defined(CONFIG_IDF_TARGET_ESP32S3)
    // Sizing and clearing the output surface already use much of a loop
    // pass. Keep the input alive and start the scanline budget next pass.
    return 0;
#endif
  }
  return this->decode_scanlines_();
}

#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
int JpegDecoder::decode_hardware_(uint8_t *buffer, size_t size) {
  if (!p4_jpeg_hardware_target_supported(
        this->image_->image_type() == image::ImageType::IMAGE_TYPE_RGB565)) {
    return 0;
  }
  jpeg_decoder_handle_t decoder = p4_jpeg_decoder();
  if (decoder == nullptr) {
    return 0;
  }

  jpeg_decode_picture_info_t info{};
  if (jpeg_decoder_get_info(buffer, size, &info) != ESP_OK || info.width == 0 || info.height == 0 ||
      info.sample_method == JPEG_DOWN_SAMPLING_GRAY) {
    return 0;
  }

  const auto layout = p4::jpeg_layout(info);
  if (!layout.bytes) return 0;
  const uint32_t padded_width = layout.stride;
  const uint64_t requested_output_size = layout.bytes;
  const int target_width = this->image_->get_fixed_width();
  const int target_height = this->image_->get_fixed_height();
  const bool fixed_target = target_width > 0 && target_height > 0;
  const uint64_t target_pixels = fixed_target ? static_cast<uint64_t>(target_width) * target_height
                                              : static_cast<uint64_t>(info.width) * info.height;
  const bool scale_cover = fixed_target && this->image_->get_resize_mode() == ImageResizeMode::COVER &&
                           (target_width != static_cast<int>(info.width) ||
                            target_height != static_cast<int>(info.height));
  const auto plan = scale_cover
      ? p4_cover_scale_plan(info.width, info.height, target_width, target_height,
                            PPA_SCALE_FRACTIONAL_STEPS, PPA_MAX_SCALE_UNITS,
                            this->image_->is_direct_container_stream())
      : P4CoverScalePlan{};

  // The downloaded bytes and current visible frame are already outside free
  // PSRAM. Budget the DMA input copy, padded source, optional PPA surface and
  // new display frame before committing to a full-resolution hardware decode.
  const uint64_t display_bytes = target_pixels * (this->image_->get_bpp() / 8);
  const uint64_t scaled_bytes = (uint64_t{plan.output_width} * plan.output_height * 2 + 63) / 64 * 64;
  const uint64_t required = size + requested_output_size + scaled_bytes + display_bytes +
                            IMAGE_PIPELINE_PSRAM_HEADROOM_BYTES;
  multi_heap_info_t psram{};
  heap_caps_get_info(&psram, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (required > psram.total_free_bytes ||
      std::max({uint64_t{size}, requested_output_size, scaled_bytes, display_bytes}) > psram.largest_free_block) {
    ESP_LOGD(TAG, "Using software JPEG for %ux%u source and %dx%d target under PSRAM pressure",
             static_cast<unsigned>(info.width), static_cast<unsigned>(info.height), target_width, target_height);
    return 0;
  }

  P4JpegWorkspace workspace;
  if (!p4_ensure_jpeg_buffer(workspace.input, workspace.input_capacity, size,
                             JPEG_DEC_ALLOC_INPUT_BUFFER) ||
      !p4_ensure_jpeg_buffer(workspace.output, workspace.output_capacity, layout.bytes,
                             JPEG_DEC_ALLOC_OUTPUT_BUFFER)) {
    ESP_LOGW(TAG, "ESP32-P4 JPEG workspace allocation failed; using software decoder");
    return 0;
  }
  memcpy(workspace.input, buffer, size);

  jpeg_decode_cfg_t decode_config{};
  decode_config.output_format = JPEG_DECODE_OUT_FORMAT_RGB565;
  // ESP-IDF uses the RGB/BGR enum to select RGB565 byte order: RGB produces
  // big-endian pixels and BGR produces little-endian pixels. Match the target
  // image buffer because draw_rgb565_frame() copies the packed bytes directly.
  decode_config.rgb_order = this->image_->is_big_endian() ? JPEG_DEC_RGB_ELEMENT_ORDER_RGB
                                                           : JPEG_DEC_RGB_ELEMENT_ORDER_BGR;
  decode_config.conv_std = JPEG_YUV_RGB_CONV_STD_BT601;

  uint32_t output_size = 0;
  uint32_t started_at = millis();
  esp_err_t err = jpeg_decoder_process(decoder, &decode_config, workspace.input, size,
                                       workspace.output, workspace.output_capacity, &output_size);
  if (err != ESP_OK || output_size != layout.bytes) {
    if (err == ESP_ERR_NOT_SUPPORTED) {
      ESP_LOGD(TAG, "ESP32-P4 JPEG format is not hardware-supported; using software decoder");
    } else {
      ESP_LOGW(TAG, "ESP32-P4 JPEG decode error=%d output=%u expected=%zu; using software decoder", err,
               static_cast<unsigned>(output_size), layout.bytes);
    }
    return 0;
  }

  // The blocking decoder has finished reading its DMA copy of the JPEG.
  free(workspace.input);
  workspace.input = nullptr;

  bool ppa_scaled = false;
  if (plan.valid) {
    ppa_scaled = p4_scale_rgb565(workspace.output, padded_width, info.height, plan,
                                 workspace.scaled, workspace.scaled_capacity);
  }
  if (ppa_scaled) {
    // The blocking scaler finished with the full-resolution frame. Keep only
    // the scaled pixels while allocating and populating the display buffer.
    free(workspace.output);
    workspace.output = nullptr;
    if (!this->set_size(target_width, target_height)) {
      return DECODE_ERROR_OUT_OF_MEMORY;
    }
    // Trim excess rows/columns in the existing copy. No second scale or frame.
    const size_t top = (plan.output_height - target_height) / 2;
    const size_t left = (plan.output_width - target_width) / 2;
    this->draw_rgb565_frame(target_width, target_height, static_cast<size_t>(plan.output_width) * 2,
                            workspace.scaled + (top * plan.output_width + left) * 2);
  } else {
    // A failed scale may already have allocated its destination.
    heap_caps_free(workspace.scaled);
    workspace.scaled = nullptr;
    if (!this->set_size(info.width, info.height)) {
      return DECODE_ERROR_OUT_OF_MEMORY;
    }
    this->draw_rgb565_frame(info.width, info.height,
                            static_cast<size_t>(padded_width) * 2, workspace.output);
  }

  if (this->has_failed()) {
    return DECODE_ERROR_OUT_OF_MEMORY;
  }
  this->decoded_bytes_ = size;
  ESP_LOGI(TAG, "ESP32-P4 hardware JPEG decoded %lux%lu in %lu ms (PPA scale: %s)",
           static_cast<unsigned long>(info.width), static_cast<unsigned long>(info.height),
           static_cast<unsigned long>(millis() - started_at),
           ppa_scaled ? "yes" : "no");
  return static_cast<int>(size);
}
#endif

int JpegDecoder::start_decode_(uint8_t *buffer, size_t size) {
  ESP_LOGV(TAG, "JPEG decode start: %zu bytes", size);

  std::memset(&this->cinfo_, 0, sizeof(this->cinfo_));
  std::memset(&this->jerr_, 0, sizeof(this->jerr_));
  this->cinfo_.err = jpeg_std_error(&this->jerr_.pub);
  this->jerr_.pub.error_exit = jpeg_error_exit;

  if (setjmp(this->jerr_.setjmp_buffer)) {
    ESP_LOGE(TAG, "JPEG decode error: %s", this->jerr_.message);
    this->cleanup_();
    return DECODE_ERROR_UNSUPPORTED_FORMAT;
  }

  this->cinfo_created_ = true;
  jpeg_create_decompress(&this->cinfo_);
  jpeg_mem_src(&this->cinfo_, buffer, size);

  if (jpeg_read_header(&this->cinfo_, true) != JPEG_HEADER_OK) {
    ESP_LOGE(TAG, "Could not read JPEG header");
    this->cleanup_();
    return DECODE_ERROR_INVALID_TYPE;
  }

  int src_w = this->cinfo_.image_width;
  int src_h = this->cinfo_.image_height;
  ESP_LOGD(TAG, "JPEG header: %dx%d, components=%d, progressive=%s",
           src_w, src_h, this->cinfo_.num_components,
           this->cinfo_.progressive_mode ? "yes" : "no");
  // Request RGB output regardless of input colorspace
  this->cinfo_.out_color_space = JCS_RGB;
  // Accurate integer IDCT preserves detail without floating-point decoding.
  this->cinfo_.dct_method = JDCT_ISLOW;

  // Use IDCT scaling to downscale during decode.
  int target_w = this->image_->get_fixed_width();
  int target_h = this->image_->get_fixed_height();
  if (target_w > 0 && target_h > 0) {
    // Keep enough pixels for the visible content in both Fit and Fill modes.
    // Picking the closest dimensions can shrink below the display size and
    // immediately enlarge the image again, irreversibly losing detail.
    constexpr unsigned int denoms[] = {1, 2, 4, 8};
    unsigned int best_denom = 1;
    const bool cover_mode = this->image_->get_resize_mode() == ImageResizeMode::COVER;
    for (unsigned int denom : denoms) {
      this->cinfo_.scale_num = 1;
      this->cinfo_.scale_denom = denom;
      jpeg_calc_output_dimensions(&this->cinfo_);
      int candidate_w = static_cast<int>(this->cinfo_.output_width);
      int candidate_h = static_cast<int>(this->cinfo_.output_height);
      if (jpeg_decode_size_sufficient(candidate_w, candidate_h, target_w, target_h, cover_mode)) {
        best_denom = denom;
      }
    }
    this->cinfo_.scale_num = 1;
    this->cinfo_.scale_denom = best_denom;
    jpeg_calc_output_dimensions(&this->cinfo_);
    if (this->cinfo_.output_width == 0 || this->cinfo_.output_height == 0) {
      this->cinfo_.scale_denom = 1;
      jpeg_calc_output_dimensions(&this->cinfo_);
    }
  } else {
    jpeg_calc_output_dimensions(&this->cinfo_);
  }

  this->out_w_ = this->cinfo_.output_width;
  this->out_h_ = this->cinfo_.output_height;
  if (this->out_w_ != src_w || this->out_h_ != src_h) {
    ESP_LOGD(TAG, "Using IDCT downscale: %dx%d -> %dx%d", src_w, src_h, this->out_w_, this->out_h_);
  }

  if (!this->set_size(this->out_w_, this->out_h_)) {
    this->cleanup_();
    return DECODE_ERROR_OUT_OF_MEMORY;
  }

  if ((this->x_scale_ != 1.0 || this->y_scale_ != 1.0) &&
      !this->prepare_filtered_resize(this->out_w_, this->out_h_)) {
    this->cleanup_();
    return DECODE_ERROR_OUT_OF_MEMORY;
  }

  jpeg_start_decompress(&this->cinfo_);

  size_t row_stride = static_cast<size_t>(this->out_w_) * 3;
  this->row_buffer_ = static_cast<uint8_t *>(heap_caps_malloc(row_stride, MALLOC_CAP_8BIT));
  if (this->row_buffer_ == nullptr) {
    ESP_LOGE(TAG, "JPEG row buffer allocation failed: %zu bytes", row_stride);
    this->cleanup_();
    return DECODE_ERROR_OUT_OF_MEMORY;
  }

  this->use_rgb565_ = (this->image_->image_type() == image::ImageType::IMAGE_TYPE_RGB565);
  this->big_endian_ = this->image_->is_big_endian();
  this->source_size_ = size;
  this->y_ = 0;
  this->decode_started_ = true;
  return 0;
}

int JpegDecoder::decode_scanlines_() {
  if (setjmp(this->jerr_.setjmp_buffer)) {
    ESP_LOGE(TAG, "JPEG decode error: %s", this->jerr_.message);
    this->cleanup_();
    return DECODE_ERROR_UNSUPPORTED_FORMAT;
  }

  const uint32_t start = millis();
  while (this->cinfo_.output_scanline < this->cinfo_.output_height) {
    uint8_t *row_ptr = this->row_buffer_;
    jpeg_read_scanlines(&this->cinfo_, &row_ptr, 1);

    if (this->resample_workspace_) {
      // Filter RGB888 before reducing colour precision to the display format.
      this->draw_filtered_rgb888_row(this->y_, this->row_buffer_);
      if (this->has_failed()) {
        this->cleanup_();
        return DECODE_ERROR_UNSUPPORTED_FORMAT;
      }
    } else if (this->use_rgb565_) {
      // Convert RGB888 -> RGB565 in-place (2 bpp fits within the 3 bpp
      // source buffer, so no separate allocation needed). We read forward
      // and write forward; the write pointer never overtakes the read
      // pointer because 2 < 3.
      uint8_t *dst = this->row_buffer_;
      for (int x = 0; x < this->out_w_; x++) {
        uint8_t r = this->row_buffer_[x * 3 + 0];
        uint8_t g = this->row_buffer_[x * 3 + 1];
        uint8_t b = this->row_buffer_[x * 3 + 2];
        uint16_t rgb565 = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
        if (this->big_endian_) {
          dst[0] = rgb565 >> 8;
          dst[1] = rgb565 & 0xFF;
        } else {
          dst[0] = rgb565 & 0xFF;
          dst[1] = rgb565 >> 8;
        }
        dst += 2;
      }
      this->draw_rgb565_block(0, this->y_, this->out_w_, 1,
                              this->row_buffer_);
    } else {
      for (int x = 0; x < this->out_w_; x++) {
        Color color(this->row_buffer_[x * 3 + 0],
                    this->row_buffer_[x * 3 + 1],
                    this->row_buffer_[x * 3 + 2]);
        this->draw(x, this->y_, 1, 1, color);
      }
    }
    this->y_++;
    App.feed_wdt();
    // Check after every row. Scaling one camera scanline may be noticeably
    // more expensive than an unscaled line, so an eight-row batch could
    // overrun the cooperative decode budget and delay LVGL input handling.
    if (millis() - start >= JPEG_DECODE_BUDGET_MS) {
      break;
    }
  }

  if (this->cinfo_.output_scanline < this->cinfo_.output_height) {
    return 0;
  }

  jpeg_finish_decompress(&this->cinfo_);
  ESP_LOGV(TAG, "JPEG decode finished: output=%dx%d", this->out_w_, this->out_h_);
  size_t decoded = this->source_size_;
  this->decoded_bytes_ = decoded;
  this->cleanup_();
  return static_cast<int>(decoded);
}

void JpegDecoder::cleanup_() {
  this->release_filtered_resize();
  if (this->row_buffer_ != nullptr) {
    free(this->row_buffer_);
    this->row_buffer_ = nullptr;
  }
  if (this->cinfo_created_) {
    if (setjmp(this->jerr_.setjmp_buffer) == 0) {
      jpeg_destroy_decompress(&this->cinfo_);
    }
    this->cinfo_created_ = false;
  }
  this->decode_started_ = false;
  this->source_size_ = 0;
  this->out_w_ = 0;
  this->out_h_ = 0;
  this->y_ = 0;
  this->use_rgb565_ = false;
  this->big_endian_ = false;
}

}  // namespace artwork_image
}  // namespace esphome

#endif  // USE_ARTWORK_IMAGE_JPEG_SUPPORT
