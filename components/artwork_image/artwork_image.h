#pragma once

#include <string_view>

#include "esphome/components/http_request/http_request.h"
#include "esphome/components/image/image.h"
#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/helpers.h"

#include "artwork_url.h"
#include "image_decoder.h"
#include "image_result.h"
#include "image_service.h"
#include "transfer_observer.h"

namespace esphome {
namespace lvgl { class LvglComponent; }
namespace artwork_image {

class GifDecoder;

using t_http_codes = enum {
  HTTP_CODE_OK = 200,
  HTTP_CODE_NOT_MODIFIED = 304,
  HTTP_CODE_NOT_FOUND = 404,
};

/**
 * @brief Format that the image is encoded with.
 */
enum ImageFormat {
  /** Automatically detect from Content-Type header, with magic-byte fallback. */
  AUTO,
  /** JPEG format. */
  JPEG,
  /** PNG format. */
  PNG,
  /** Uncompressed 1-bit or 24-bit BMP format. */
  BMP,
  /** HEIC/HEIF image format. Detected for clear error reporting; decoder not bundled. */
  HEIC,
  /** GIF87a/89a, with bounded animation playback when a visible consumer is bound. */
  GIF,
};

enum ImageResizeMode {
  FIT,
  COVER,
};

enum P4PipelinePriority : uint8_t {
  P4_PIPELINE_DISABLED = 0,
  P4_PIPELINE_TILE = 1,
  P4_PIPELINE_MODAL = 2,
};

/**
 * @brief Download an image from a given URL, and decode it using the specified decoder.
 * The image will then be stored in a buffer, so that it can be re-displayed without the
 * need to re-download or re-decode.
 */
class ArtworkImage : public PollingComponent,
                    public image::Image,
                    public Parented<esphome::http_request::HttpRequestComponent> {
 public:
  /**
   * @brief Construct a new ArtworkImage object.
   *
   * @param url URL to download the image from.
   * @param width Desired width of the target image area.
   * @param height Desired height of the target image area.
   * @param format Format that the image is encoded in (@see ImageFormat).
   * @param buffer_size Size of the buffer used to download the image.
   */
  ArtworkImage(const std::string &url, int width, int height, ImageFormat format, ImageResizeMode resize_mode,
              image::ImageType type, image::Transparency transparency, uint32_t buffer_size, bool is_big_endian,
              bool allow_insecure_local_urls);

  ~ArtworkImage();

  void draw(int x, int y, display::Display *display, Color color_on, Color color_off) override;

  void update() override;
  void loop() override;
  void map_chroma_key(Color &color);

  /** Set the URL to download the image from. */
  void set_url(const std::string &url) {
    if (this->validate_url_(url)) {
      this->url_ = url;
    }
  }
  /** Set the URL and start an update, returning the effective URL after any downloader rewrite. */
  std::string request_update_url(const std::string &url, int max_source_dim = 0);
  // Exclusive pooled-slot API. Claim only an idle component with no legacy
  // download/animation callbacks, and retain the observer until release_owner.
  // Start on loop maintenance: URL/queue/transfer work may allocate. Navigation
  // cancels the token; no configuration or URL view is borrowed by a request.
  bool claim_owner(ImageResultObserver &observer);
  bool request_owned_update(ImageResultObserver &observer, uint64_t request,
                            const std::string &url, int max_source_dim = 0);
  void release_owner(ImageResultObserver &observer);
  /** Decode an already-open local stream without routing it through HTTP. */
  bool request_update_container(std::shared_ptr<http_request::HttpContainer> container,
                                const std::string &source_key);
  /** Load a complete device-native RGB565 frame into uninitialized staging storage.
   * The loader must return true only after writing every byte. Failed or partial
   * reads must return false and leave the previous frame on display.
   */
  bool request_update_rgb565_frame(const std::string &source_key, int width, int height,
                                   const std::function<bool(uint8_t *, size_t)> &loader);
  /** Stop any in-flight download/decode while keeping the last completed image buffer available. */
  void cancel_update();
  const std::string &get_url() const { return this->url_; }
  int get_last_http_status() const { return this->last_http_status_; }
  bool last_failure_was_resource() const { return this->transfer_failure_ == TransferFailure::RESOURCE; }
  bool last_error_was_ha_media_proxy_not_found() const {
    return this->last_http_status_ == HTTP_CODE_NOT_FOUND && this->last_error_was_ha_media_proxy_;
  }

  void set_target_size(int width, int height) {
    if (width <= 0 || height <= 0) return;
    this->fixed_width_ = width;
    this->fixed_height_ = height;
  }
  void set_resize_mode(ImageResizeMode resize_mode) { this->resize_mode_ = resize_mode; }
  void set_fit_background_color(uint32_t color);
  uint32_t get_fit_background_color() const { return this->fit_background_color_; }
  void set_request_priority(ImageRequestPriority priority) { this->request_priority_ = priority; }
  void set_p4_pipeline_priority(P4PipelinePriority priority) {
    this->p4_pipeline_priority_ = priority;
  }
  bool can_use_p4_pipeline(const std::string &url) const;

  /** Add the request header */
  template<typename V> void add_request_header(const std::string &header, V value) {
    this->request_headers_.push_back(std::pair<std::string, TemplatableValue<std::string> >(header, value));
  }

  /**
   * @brief Set the image that needs to be shown as long as the downloaded image
   *  is not available.
   *
   * @param placeholder Pointer to the (@link Image) to show as placeholder.
   */
  void set_placeholder(image::Image *placeholder) { this->placeholder_ = placeholder; }

  /**
   * Release the buffer storing the image. The image will need to be downloaded again
   * to be able to be displayed.
   */
  void release();

  /**
   * Resize the download buffer
   *
   * @param size The new size for the download buffer.
   */
  size_t resize_download_buffer(size_t size) { return this->download_buffer_.resize(size); }

  template<typename F> void add_on_finished_callback(F &&callback) {
    std::function<void(bool)> cb(std::forward<F>(callback));
    if (cb) this->download_finished_callback_.add(std::move(cb));
  }
  template<typename F> void add_on_error_callback(F &&callback) {
    std::function<void()> cb(std::forward<F>(callback));
    if (cb) this->download_error_callback_.add(std::move(cb));
  }
  bool has_on_finished_callbacks() const { return this->download_finished_callback_.size() != 0; }
  bool has_on_error_callbacks() const { return this->download_error_callback_.size() != 0; }

  /** Bind playback visibility and redraw without treating frames as downloads.
   * Fullscreen consumers share the expanded-view slot instead of the card slot.
   */
  void set_animation_callbacks(std::function<bool()> visible, std::function<void()> redraw,
                               std::function<bool()> screen_active = {}, bool fullscreen = false) {
    this->animation_visible_ = std::move(visible);
    this->animation_redraw_ = std::move(redraw);
    this->animation_screen_active_ = std::move(screen_active);
    this->animation_fullscreen_ = fullscreen;
  }
  /** A cached animated still needs a new source when its screen becomes eligible. */
  bool animation_needs_reload() const;

  bool is_big_endian() const { return this->is_big_endian_; }
  bool hardware_acceleration_enabled() const { return this->hardware_acceleration_enabled_; }
  void set_hardware_acceleration(bool enabled) { this->hardware_acceleration_enabled_ = enabled; }
  int get_fixed_width() const { return this->fixed_width_; }
  int get_fixed_height() const { return this->fixed_height_; }
  int get_content_width() const { return this->buffer_content_width_; }
  int get_content_height() const { return this->buffer_content_height_; }
  int get_content_offset_x() const { return this->buffer_offset_x_; }
  int get_content_offset_y() const { return this->buffer_offset_y_; }
  ImageResizeMode get_resize_mode() const { return this->resize_mode_; }
  bool is_direct_container_stream() const { return this->direct_container_stream_; }
  image::ImageType image_type() const { return this->type_; }
  const uint8_t *get_buffer_data() const { return this->buffer_; }
  size_t get_active_buffer_size() const { return this->get_buffer_size_(); }
  bool has_image() const {
    return this->data_start_ != nullptr && this->buffer_width_ > 0 &&
           this->buffer_height_ > 0;
  }
  bool image_is_animated() const { return this->buffer_is_animated_; }
  bool request_is_active() const {
    return ImageService::instance().is_active(this);
  }

 protected:
  bool validate_url_(const std::string &url);
  bool should_use_local_idf_url_(const std::string &url) const;
  bool is_private_or_local_host_(const std::string &host) const;
  std::shared_ptr<http_request::HttpContainer> get_local_idf_(const std::string &url,
                                                              const std::vector<http_request::Header> &headers);
  size_t get_sane_content_length_() const;
  ImageFormat detect_format_();
  bool detect_progressive_jpeg_();
  bool detect_heic_();
  bool create_decoder_(ImageFormat format, size_t total_size);
  bool is_busy_() const {
    return this->service_pending_ || this->service_active_ || this->downloader_ != nullptr ||
           this->decoder_ != nullptr || this->p4_pipeline_pending_ ||
           this->s3_transfer_pending_;
  }
  bool has_newer_pending_update_() const {
    return this->update_pending_ && !this->pending_url_.empty() && this->pending_url_ != this->url_;
  }
  void queue_pending_update_(const std::string &url);
  bool start_service_update_(uint32_t generation);
  void prepare_transfer_();
  void start_update_();
  void complete_service_request_();
  void cancel_service_request_();
  void notify_result_(bool success, bool cached);
  void log_state_(const char *stage);

  RAMAllocator<uint8_t> allocator_{};

  uint32_t get_buffer_size_() const { return get_buffer_size_(this->buffer_width_, this->buffer_height_); }
  int get_buffer_size_(int width, int height) const { return (this->get_bpp() * width + 7u) / 8u * height; }

  int get_position_(int x, int y) const { return (x + y * this->decode_buffer_width_) * this->get_bpp() / 8; }

  ESPHOME_ALWAYS_INLINE bool is_auto_resize_() const { return this->fixed_width_ == 0 || this->fixed_height_ == 0; }

  /**
   * @brief Resize the image buffer to the requested dimensions.
   *
   * The buffer will be allocated if not existing.
   * If the dimensions have been fixed in the yaml config, the buffer will be created
   * with those dimensions and not resized, even on request.
   * Otherwise, the old buffer will be deallocated and a new buffer with the requested
   * allocated
   *
   * @param width
   * @param height
   * @param initialize Clear the staging area and fill margins unless a full-frame load will overwrite it.
   * @return 0 if no memory could be allocated, the size of the new buffer otherwise.
   */
  size_t resize_(int width, int height, bool initialize = true);
  size_t get_decode_buffer_size_() const { return get_buffer_size_(this->decode_buffer_width_, this->decode_buffer_height_); }
  void initialize_decode_buffer_();
  void fill_fit_background_();
  bool fill_fit_background_(uint8_t *buffer, int width, int height,
                            int content_width, int content_height,
                            int offset_x, int offset_y);
  void discard_decode_buffer_();
  bool promote_decode_buffer_();
  void retire_active_buffer_();
  void cleanup_retired_buffers_(bool force);
  void limit_retired_buffers_();
  size_t retired_buffer_bytes_() const;
  void invalidate_lvgl_cache_();
  bool ensure_download_buffer_capacity_();
  bool decode_buffered_data_();
  bool start_p4_pipeline_(std::vector<http_request::Header> &headers);
  bool consume_p4_pipeline_result_();
  void cancel_p4_pipeline_();
  bool start_s3_transfer_(std::vector<http_request::Header> &&headers);
  bool consume_s3_transfer_result_();
  void cancel_s3_transfer_();
  void note_response_bytes_();
  void log_timing_(const char *result, size_t bytes_read) const;
  void finish_download_();
  void fail_download_();
  int prepare_animation_slot_(bool replacing = false);
  void retain_animation_();
  void pause_animation_for_refresh_();
  void replace_animation_();
  void stop_animation_();
  void loop_animation_();
  void suspend_animation_workspace_();
  void suspend_hidden_animations_();

  /**
   * @brief Draw a pixel into the buffer.
   *
   * This is used by the decoder to fill the buffer that will later be displayed
   * by the `draw` method. This will internally convert the supplied 32 bit RGBA
   * color into the requested image storage format.
   *
   * @param x Horizontal pixel position.
   * @param y Vertical pixel position.
   * @param color 32 bit color to put into the pixel.
   */
  void draw_pixel_(int x, int y, Color color);
  void draw_pixel_to_buffer_(uint8_t *buffer, int width, int x, int y, Color color);

  void end_connection_();
  void start_download_();

  CallbackManager<void(bool)> download_finished_callback_{};
  CallbackManager<void()> download_error_callback_{};
  ImageResultChannel result_channel_{};

  std::shared_ptr<http_request::HttpContainer> downloader_{nullptr};
  std::unique_ptr<ImageDecoder> decoder_{nullptr};
#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
  std::unique_ptr<GifDecoder> animation_{nullptr};
#endif
  bool gif_decoding_{false};
  bool buffer_is_animated_{false};
  bool animation_reload_pending_{false};
  bool animation_fullscreen_{false};
  bool animation_frame_pending_{false};
  bool animation_frame_ready_{false};
  uint32_t animation_frame_delay_ms_{0};
  uint32_t animation_frame_started_ms_{0};
  std::function<bool()> animation_visible_;
  std::function<bool()> animation_screen_active_;
  std::function<void()> animation_redraw_;

  uint8_t *buffer_;
  uint8_t *decode_buffer_{nullptr};
  DownloadBuffer download_buffer_;
  /**
   * This is the *initial* size of the download buffer, not the current size.
   * The download buffer can be resized at runtime; the download_buffer_initial_size_
   * will *not* change even if the download buffer has been resized.
   */
  size_t download_buffer_initial_size_;
  size_t max_download_buffer_size_;
  size_t peak_download_buffer_size_{0};

  const ImageFormat format_;
  ImageResizeMode resize_mode_;
  uint32_t fit_background_color_{0};
  ImageRequestPriority request_priority_{ImageRequestPriority::BACKGROUND};
  image::Image *placeholder_{nullptr};

  std::string url_{""};
  TransferStamp transfer_stamp_;
  TransferFailure transfer_failure_{TransferFailure::CONTENT};
  int last_http_status_{0};
  bool last_error_was_ha_media_proxy_{false};

  std::vector<std::pair<std::string, TemplatableValue<std::string> > > request_headers_;

  /** width requested on configuration, or 0 if non specified. */
  int fixed_width_;
  /** height requested on configuration, or 0 if non specified. */
  int fixed_height_;
  /**
   * Whether the image is stored in big-endian format.
   * This is used to determine how to store 16 bit colors in the buffer.
   */
  bool is_big_endian_;
  bool allow_insecure_local_urls_;
  bool direct_container_stream_{false};
  bool hardware_acceleration_enabled_{true};
  /**
   * Actual width of the current image. If fixed_width_ is specified,
   * this will be equal to it; otherwise it will be set once the decoding
   * starts and the original size is known.
   * This needs to be separate from "BaseImage::get_width()" because the latter
   * must return 0 until the image has been decoded (to avoid showing partially
   * decoded images).
   */
  int buffer_width_;
  /**
   * Actual height of the current image. If fixed_height_ is specified,
   * this will be equal to it; otherwise it will be set once the decoding
   * starts and the original size is known.
   * This needs to be separate from "BaseImage::get_height()" because the latter
   * must return 0 until the image has been decoded (to avoid showing partially
   * decoded images).
   */
  int buffer_height_;
  int decode_buffer_width_{0};
  int decode_buffer_height_{0};
  int decode_content_width_{0};
  int decode_content_height_{0};
  int decode_offset_x_{0};
  int decode_offset_y_{0};
  int buffer_content_width_{0};
  int buffer_content_height_{0};
  int buffer_offset_x_{0};
  int buffer_offset_y_{0};
  struct RetiredBuffer {
    uint8_t *data;
    size_t size;
    uint32_t retired_at;
  };
  std::vector<RetiredBuffer> retired_buffers_{};
  time_t start_time_;
  uint32_t last_data_millis_{0};
  uint32_t request_started_ms_{0};
  uint32_t response_ready_ms_{0};
  uint32_t first_byte_ms_{0};
  uint32_t transfer_complete_ms_{0};
  uint32_t decode_started_ms_{0};
  bool update_pending_{false};
  std::string pending_url_{""};
  uint32_t service_generation_{0};
  bool service_pending_{false};
  bool service_active_{false};
  bool s3_transfer_pending_{false};
  uint32_t s3_transfer_generation_{0};
  P4PipelinePriority p4_pipeline_priority_{P4_PIPELINE_DISABLED};
  bool p4_pipeline_pending_{false};
  uint32_t p4_pipeline_generation_{0};
  size_t completed_transfer_bytes_{0};
  static constexpr uint32_t DOWNLOAD_STALL_TIMEOUT_MS = 10000;

  friend bool ImageDecoder::set_size(int width, int height);
  friend bool ImageDecoder::prepare_filtered_resize(int width, int height);
  friend void ImageDecoder::draw_filtered_rgb888_row(int y, const uint8_t *data);
  friend ScanlineResampler::RowResult ImageDecoder::draw_fast_filtered_rgb565_row(int y, const uint16_t *data,
                                                                                size_t output_rows);
  friend void ImageDecoder::draw(int x, int y, int w, int h, const Color &color);
  friend void ImageDecoder::draw_rgb565_block(int x, int y, int w, int h, const uint8_t *data);
  friend void ImageDecoder::draw_rgb565_frame(int width, int height, size_t stride_bytes, const uint8_t *data);
  friend void ImageDecoder::draw_rgb565_frame(int width, int height, size_t stride_bytes,
                                              const uint8_t *data);
  friend class ImageService;
};

#ifdef USE_LVGL
constexpr bool supports_screensaver_photo_crossfade([[maybe_unused]] std::string_view panel) {
#ifdef USE_ESP32_VARIANT_ESP32P4
  return true;
#else
  return panel == "guition-esp32-s3-4848s040";
#endif
}
void present_screensaver_photo(lvgl::LvglComponent *host, bool cached, bool animated, bool enabled, uint16_t duration_ms = 1000);
void reset_screensaver_photo();
#endif

template<typename... Ts> class ArtworkImageSetUrlAction : public Action<Ts...> {
 public:
  ArtworkImageSetUrlAction(ArtworkImage *parent) : parent_(parent) {}
  TEMPLATABLE_VALUE(std::string, url)
  TEMPLATABLE_VALUE(bool, update)
  void play(const Ts &...x) override {
    auto url = this->url_.value(x...);
    if (this->update_.value(x...)) {
      this->parent_->request_update_url(url);
    } else {
      this->parent_->set_url(url);
    }
  }

 protected:
  ArtworkImage *parent_;
};

template<typename... Ts> class ArtworkImageReleaseAction : public Action<Ts...> {
 public:
  ArtworkImageReleaseAction(ArtworkImage *parent) : parent_(parent) {}
  void play(const Ts &...x) override { this->parent_->release(); }

 protected:
  ArtworkImage *parent_;
};

}  // namespace artwork_image
}  // namespace esphome
