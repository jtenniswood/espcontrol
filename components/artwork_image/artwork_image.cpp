#include "artwork_image.h"
#include "image_pipeline_policy.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <new>
#include <utility>
#include "esphome/core/application.h"
#include "esphome/core/log.h"
#include "esphome/core/version.h"

#if defined(USE_LVGL) && ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
#include "src/misc/cache/instance/lv_image_cache.h"
#endif

#ifdef USE_ESP32
#include "esp_heap_caps.h"
#endif

#ifdef USE_ESP_IDF
#include "esp_http_client.h"
#ifdef USE_ESPCONTROL_NEXT_COVER
#include "esp_crt_bundle.h"
#endif
#endif

#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32S3)
#include "s3_artwork_transfer.h"
#endif

#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#endif

static const char *const TAG = "artwork_image";
static const char *const CONTENT_TYPE_HEADER_NAME = "content-type";
static constexpr uint32_t RETIRED_BUFFER_GRACE_MS = 300;
static constexpr size_t MAX_RETIRED_IMAGE_BUFFERS = 1;
static constexpr size_t ABSOLUTE_MAX_DOWNLOAD_BUFFER_SIZE = 2 * 1024 * 1024;
static constexpr int LOCAL_ARTWORK_HTTP_TIMEOUT_MS = 6500;

#include "image_decoder.h"

#ifdef USE_ARTWORK_IMAGE_JPEG_SUPPORT
#include "jpeg_image.h"
#endif
#ifdef USE_ARTWORK_IMAGE_PNG_SUPPORT
#include "png_image.h"
#endif
#ifdef USE_ARTWORK_IMAGE_BMP_SUPPORT
#include "bmp_image.h"
#endif
#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
#include "gif_image.h"
#endif

namespace esphome {
namespace artwork_image {

using image::ImageType;

#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
static ArtworkImage *gif_slots[2] = {nullptr, nullptr};
static ArtworkImage *gif_playing = nullptr;
#endif

static std::string sanitize_artwork_url_for_log(const std::string &url) {
  auto query = url.find('?');
  if (query == std::string::npos) return url;
  return url.substr(0, query) + "?...";
}

static bool is_ha_media_proxy_url(const std::string &url) {
  return url.find("/api/media_player_proxy/") != std::string::npos;
}

static const char *classify_artwork_url_for_log(const std::string &url) {
  if (url.find("mzstatic.com") != std::string::npos) return "apple-cdn";
  if (is_ha_media_proxy_url(url)) return "ha-media-proxy";
  if (url.rfind("http://", 0) == 0) return "http";
  if (url.rfind("https://", 0) == 0) return "https";
  return "unknown";
}

static std::string response_header_for_log(http_request::HttpContainer *container, const std::string &header) {
  if (container == nullptr) return "(none)";
  std::string value = container->get_response_header(header);
  if (value.empty()) return "(none)";
  if (value.size() > 96) return value.substr(0, 96) + "...";
  return value;
}

#ifdef USE_ESP_IDF
class LocalHttpContainer : public http_request::HttpContainer {
 public:
  explicit LocalHttpContainer(esp_http_client_handle_t client) : client_(client) {}

  void add_response_header(const std::string &name, const std::string &value) {
    this->response_headers_.push_back({name, value});
  }
  void set_content_length_known(bool known) { this->content_length_known_ = known; }

  int read(uint8_t *buf, size_t max_len) override {
    int read = esp_http_client_read(this->client_, reinterpret_cast<char *>(buf), max_len);
    if (read > 0) {
      this->bytes_read_ += read;
    }
    return read;
  }

  bool is_read_complete() const override {
    if (this->content_length_known_ && HttpContainer::is_read_complete()) {
      return true;
    }
    if (this->client_ == nullptr) {
      return true;
    }
    if (this->bytes_read_ == 0 && !this->content_length_known_) {
      return false;
    }
    return esp_http_client_is_complete_data_received(this->client_);
  }

  void end() override {
    if (this->client_ != nullptr) {
      esp_http_client_close(this->client_);
      esp_http_client_cleanup(this->client_);
      this->client_ = nullptr;
    }
  }

 protected:
  esp_http_client_handle_t client_{nullptr};
  bool content_length_known_{false};
};

static esp_err_t insecure_local_http_event_handler(esp_http_client_event_t *evt) {
  auto *container = static_cast<LocalHttpContainer *>(evt->user_data);
  if (container == nullptr || evt->event_id != HTTP_EVENT_ON_HEADER) {
    return ESP_OK;
  }
  const std::string header_name = str_lower_case(evt->header_key);
  if (header_name == CONTENT_TYPE_HEADER_NAME) {
    container->add_response_header(header_name, evt->header_value);
  }
  return ESP_OK;
}
#endif

#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
#ifdef USE_ESPCONTROL_NEXT_COVER
static ArtworkImage *prefetch_worker_owner = nullptr;

#ifdef USE_ARTWORK_IMAGE_JPEG_SUPPORT
static P4JpegTarget p4_next_cover_target(const ArtworkImage &image, ImageFormat format) {
  return {image.get_fixed_width(), image.get_fixed_height(), image.get_resize_mode() == ImageResizeMode::COVER,
          image.is_big_endian(), &image == prefetch_worker_owner && image.hardware_acceleration_enabled() &&
              !image.has_transparency() && image.image_type() == ImageType::IMAGE_TYPE_RGB565 &&
              format == ImageFormat::JPEG};
}
#endif
#endif

struct P4PipelineJob {
#ifdef USE_ESPCONTROL_NEXT_COVER
  bool prefetch{false};
#ifdef USE_ARTWORK_IMAGE_JPEG_SUPPORT
  P4JpegTarget jpeg_target;
#endif
#endif
  ArtworkImage *owner{nullptr};
  uint32_t generation{0};
  uint8_t priority{0};
  uint64_t sequence{0};
  char *url{nullptr};
  std::vector<http_request::Header> headers;
  std::atomic<bool> cancelled{false};

  ~P4PipelineJob() { heap_caps_free(this->url); }
};

struct P4PipelineResult {
  ArtworkImage *owner{nullptr};
  uint32_t generation{0};
  int status{0};
  esp_err_t error{ESP_OK};
  uint8_t *data{nullptr};
  size_t size{0};
  uint32_t request_started_ms{0};
  uint32_t response_ready_ms{0};
  uint32_t first_byte_ms{0};
  uint32_t transfer_complete_ms{0};

#if defined(USE_ESPCONTROL_NEXT_COVER) && defined(USE_ARTWORK_IMAGE_JPEG_SUPPORT)
  P4JpegTarget jpeg_target;
  P4DecodedJpeg jpeg;
#endif

  ~P4PipelineResult() { heap_caps_free(this->data); }

  uint8_t *release_data() {
    uint8_t *data = this->data;
    this->data = nullptr;
    return data;
  }
};

struct P4PipelineTransfer {
  P4PipelineJob *job{nullptr};
  uint8_t *data{nullptr};
  size_t size{0};
  size_t capacity{0};
  bool allocation_failed{false};
  bool size_limit_exceeded{false};
  bool gif_response{false};
  uint8_t signature[6]{};
  size_t signature_size{0};
  uint32_t request_started_ms{0};
  uint32_t response_ready_ms{0};
  uint32_t first_byte_ms{0};
};

struct P4PipelineAllocationFailure {
  ArtworkImage *owner{nullptr};
  uint32_t generation{0};
};

static constexpr size_t P4_PIPELINE_ALLOCATION_FAILURE_SLOTS = 16;
static constexpr size_t P4_PIPELINE_PENDING_SLOTS = 16;
static constexpr size_t P4_PIPELINE_COMPLETED_SLOTS = 16;

class P4ImagePipeline {
 public:
  static P4ImagePipeline &instance() {
    static P4ImagePipeline pipeline;
    return pipeline;
  }

  bool submit(ArtworkImage *owner, uint32_t generation, uint8_t priority,
              const std::string &url, std::vector<http_request::Header> &headers
#if defined(USE_ESPCONTROL_NEXT_COVER) && defined(USE_ARTWORK_IMAGE_JPEG_SUPPORT)
              , const P4JpegTarget &jpeg_target
#endif
              ) {
    if (!this->ready_ || !owner || url.empty()) return false;
    auto *job = new (std::nothrow) P4PipelineJob();
    if (!job) return false;
    job->url = static_cast<char *>(heap_caps_malloc(
        url.size() + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!job->url) {
      delete job;
      return false;
    }
    memcpy(job->url, url.c_str(), url.size() + 1);
    job->owner = owner;
#ifdef USE_ESPCONTROL_NEXT_COVER
    job->prefetch = owner == prefetch_worker_owner;
#ifdef USE_ARTWORK_IMAGE_JPEG_SUPPORT
    job->jpeg_target = jpeg_target;
#endif
#endif
    job->generation = generation;
    job->priority = priority;

    this->lock_();
    this->cancel_locked_(owner);
    if (this->pending_count_ >= P4_PIPELINE_PENDING_SLOTS) {
      this->unlock_();
      delete job;
      return false;
    }
    job->sequence = this->next_sequence_++;
    job->headers = std::move(headers);
    this->pending_[this->pending_count_++] = job;
    this->unlock_();
    xTaskNotifyGive(this->task_);
    return true;
  }

  void cancel(ArtworkImage *owner) {
    if (!this->ready_ || !owner) return;
    this->lock_();
    this->cancel_locked_(owner);
    this->unlock_();
  }

  P4PipelineResult *take(ArtworkImage *owner, uint32_t generation,
                         bool *allocation_failed) {
    if (!this->ready_ || !owner) return nullptr;
    if (allocation_failed) *allocation_failed = false;
    P4PipelineResult *match = nullptr;
    this->lock_();
    for (auto &failure : this->allocation_failures_) {
      if (failure.owner != owner) continue;
      if (allocation_failed && failure.generation == generation) {
        *allocation_failed = true;
      }
      failure = P4PipelineAllocationFailure{};
    }
    for (size_t i = 0; i < this->completed_count_;) {
      P4PipelineResult *candidate = this->completed_[i];
      if (candidate->owner != owner) {
        i++;
        continue;
      }
      this->remove_completed_at_locked_(i);
      if (p4_pipeline_result_is_current(generation, candidate->generation, false) &&
          match == nullptr) {
        match = candidate;
      } else {
        delete candidate;
      }
    }
    this->unlock_();
    return match;
  }

 private:
  P4ImagePipeline() {
    this->mutex_ = xSemaphoreCreateMutex();
    if (!this->mutex_) return;
    BaseType_t created = xTaskCreate(task_entry_, "p4_image_pipeline", 8192, this, 2, &this->task_);
    this->ready_ = created == pdPASS && this->task_ != nullptr;
    if (!this->ready_) ESP_LOGE(TAG, "Could not start ESP32-P4 image pipeline task");
  }

  static void task_entry_(void *arg) {
    static_cast<P4ImagePipeline *>(arg)->task_loop_();
  }

  void task_loop_() {
    while (true) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      while (true) {
        P4PipelineJob *job = this->next_job_();
        if (!job) break;
        P4PipelineResult *result = this->perform_(job);
        this->lock_();
        this->active_ = nullptr;
        if (job->cancelled.load()) {
          delete result;
          result = nullptr;
        }
        if (result) {
          this->discard_completed_for_owner_locked_(result->owner);
          if (this->completed_count_ < P4_PIPELINE_COMPLETED_SLOTS) {
            this->completed_[this->completed_count_++] = result;
          } else {
            delete result;
            result = nullptr;
            this->record_allocation_failure_locked_(job);
          }
        } else if (!job->cancelled.load()) {
          this->record_allocation_failure_locked_(job);
        }
        this->unlock_();
        delete job;
      }
    }
  }

  P4PipelineJob *next_job_() {
    this->lock_();
    size_t best = P4_PIPELINE_PENDING_SLOTS;
    for (size_t i = 0; i < this->pending_count_;) {
      if (this->pending_[i]->cancelled.load()) {
        delete this->pending_[i];
        for (size_t next = i + 1; next < this->pending_count_; next++) {
          this->pending_[next - 1] = this->pending_[next];
        }
        this->pending_[--this->pending_count_] = nullptr;
        continue;
      }
      if (best == P4_PIPELINE_PENDING_SLOTS ||
          p4_pipeline_candidate_precedes(this->pending_[i]->priority, this->pending_[i]->sequence,
                                         this->pending_[best]->priority, this->pending_[best]->sequence)) {
        best = i;
      }
      i++;
    }
    if (best == P4_PIPELINE_PENDING_SLOTS) {
      this->unlock_();
      return nullptr;
    }
    P4PipelineJob *job = this->pending_[best];
    for (size_t next = best + 1; next < this->pending_count_; next++) {
      this->pending_[next - 1] = this->pending_[next];
    }
    this->pending_[--this->pending_count_] = nullptr;
    this->active_ = job;
    this->unlock_();
    return job;
  }

  P4PipelineResult *remove_completed_at_locked_(size_t index) {
    if (index >= this->completed_count_) return nullptr;
    P4PipelineResult *result = this->completed_[index];
    for (size_t next = index + 1; next < this->completed_count_; next++) {
      this->completed_[next - 1] = this->completed_[next];
    }
    this->completed_[--this->completed_count_] = nullptr;
    return result;
  }

  void discard_completed_for_owner_locked_(ArtworkImage *owner) {
    for (size_t i = 0; i < this->completed_count_;) {
      if (this->completed_[i]->owner != owner) {
        i++;
        continue;
      }
      delete this->remove_completed_at_locked_(i);
    }
  }

  static esp_err_t http_event_(esp_http_client_event_t *evt) {
    auto *transfer = static_cast<P4PipelineTransfer *>(evt->user_data);
    if (!transfer || !transfer->job) return ESP_OK;
    if (transfer->job->cancelled.load()) return ESP_FAIL;
    uint32_t now = millis();
    if (evt->event_id == HTTP_EVENT_ON_HEADER && transfer->response_ready_ms == 0) {
      transfer->response_ready_ms = now;
    }
#ifdef USE_ESPCONTROL_NEXT_COVER
    // A server's MIME hint must never give a JPEG preload the larger GIF allowance.
    if (transfer->job->prefetch) return ESP_OK;
#endif
    if (evt->event_id == HTTP_EVENT_ON_HEADER && evt->header_key && evt->header_value &&
        strcasecmp(evt->header_key, "content-type") == 0 &&
        strncasecmp(evt->header_value, "image/gif", 9) == 0 &&
        (evt->header_value[9] == '\0' || evt->header_value[9] == ';')) {
      transfer->gif_response = true;
    }
    // Stage body bytes only from explicit read results, even if this IDF
    // version also emits ON_DATA events while reading or fetching headers.
    return ESP_OK;
  }

  static esp_err_t append_response_data_(P4PipelineTransfer *transfer, esp_http_client_handle_t client,
                                         const void *data, size_t incoming) {
    if (!transfer || !transfer->job || transfer->job->cancelled.load()) return ESP_FAIL;
    // Latch rejection: later chunks must not allocate or copy any more data.
    if (transfer->allocation_failed || transfer->size_limit_exceeded) return ESP_FAIL;
    if (incoming == 0) return ESP_OK;
    if (transfer->first_byte_ms == 0) transfer->first_byte_ms = millis();
    const size_t signature_bytes = std::min(incoming, sizeof(transfer->signature) - transfer->signature_size);
    memcpy(transfer->signature + transfer->signature_size, data, signature_bytes);
    transfer->signature_size += signature_bytes;
    transfer->gif_response = transfer->gif_response ||
        image_pipeline_gif_signature(transfer->signature, transfer->signature_size);
#ifdef USE_ESPCONTROL_NEXT_COVER
    if (transfer->job->prefetch && transfer->signature_size >= 2 &&
        (transfer->signature[0] != 0xff || transfer->signature[1] != 0xd8)) {
      transfer->size_limit_exceeded = true;
      return ESP_FAIL;
    }
#endif
    const size_t maximum = image_pipeline_transfer_limit(true, transfer->gif_response);
    if (incoming > maximum - transfer->size) {
      transfer->size_limit_exceeded = true;
      ESP_LOGE(TAG, "Image response exceeds download limit: bytes=%zu incoming=%zu limit=%zu",
               transfer->size, incoming, maximum);
      return ESP_FAIL;
    }
    size_t required = transfer->size + incoming;
    size_t reported_content_length = 0;
    if (client != nullptr) {
      const int64_t length = esp_http_client_get_content_length(client);
      if (length > 0) reported_content_length = static_cast<uint64_t>(length) > maximum
          ? maximum + 1 : static_cast<size_t>(length);
    }
    // Wait for the six signature bytes if the first network chunk was split.
    // A correct GIF Content-Type can establish the limit even earlier.
    if (!transfer->gif_response && transfer->signature_size < sizeof(transfer->signature))
      reported_content_length = 0;
    if (reported_content_length > maximum) {
      transfer->size_limit_exceeded = true;
      ESP_LOGE(TAG, "Image response exceeds download limit: content_length=%lld limit=%zu format=%s",
               static_cast<long long>(esp_http_client_get_content_length(client)), maximum,
               transfer->gif_response ? "GIF" : "image");
      return ESP_FAIL;
    }
    if (required > transfer->capacity) {
      size_t next_capacity = p4_pipeline_transfer_capacity(
          transfer->capacity, required, reported_content_length, 16384,
          maximum);
      if (next_capacity == 0) {
        transfer->allocation_failed = true;
        return ESP_FAIL;
      }
      size_t reserve = transfer->gif_response ? IMAGE_PIPELINE_P4_GIF_PSRAM_HEADROOM_BYTES : 0;
#ifdef USE_ESPCONTROL_NEXT_COVER
      if (transfer->job->prefetch) reserve = IMAGE_PIPELINE_NEXT_COVER_PSRAM_HEADROOM_BYTES;
#endif
      if (reserve && !background_transfer_psram_growth_preserves_reserve(
            heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
            transfer->capacity, next_capacity, reserve)) {
        transfer->allocation_failed = true;
        ESP_LOGE(TAG, "Image download cannot preserve %zu bytes of free PSRAM", reserve);
        return ESP_FAIL;
      }
      uint8_t *resized = static_cast<uint8_t *>(heap_caps_realloc(
          transfer->data, next_capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (!resized) {
        transfer->allocation_failed = true;
        return ESP_FAIL;
      }
      transfer->data = resized;
      transfer->capacity = next_capacity;
    }
    memcpy(transfer->data + transfer->size, data, incoming);
    transfer->size += incoming;
    return ESP_OK;
  }

  esp_err_t perform_transfer_(P4PipelineTransfer &transfer) {
    // The worker owns every client operation, including cancellation/cleanup.
    // Explicit reads let us stop after a rejected chunk: esp_http_client_perform
    // does not propagate HTTP_EVENT_ON_DATA callback failures.
    for (unsigned redirects = 0; redirects <= 3; ++redirects) {
      if (transfer.job->cancelled.load()) return ESP_FAIL;
      const uint32_t started = millis();
      esp_err_t error = esp_http_client_open(this->client_, 0);
      if (error != ESP_OK) return error;
      if (transfer.job->cancelled.load()) return ESP_FAIL;
      const uint32_t opened = millis();
      const int64_t length = esp_http_client_fetch_headers(this->client_);
      if (length < 0) return ESP_ERR_HTTP_FETCH_HEADER;
      if (transfer.job->cancelled.load()) return ESP_FAIL;
      const int status = esp_http_client_get_status_code(this->client_);
      ESP_LOGD(TAG, "Snapshot HTTP status=%d open=%lu ms headers=%lu ms redirects=%u", status,
               static_cast<unsigned long>(opened - started), static_cast<unsigned long>(millis() - opened), redirects);
      if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
#ifdef USE_ESPCONTROL_NEXT_COVER
        if (transfer.job->prefetch) return ESP_ERR_HTTP_MAX_REDIRECT;
#endif
        if (redirects == 3) return ESP_ERR_HTTP_MAX_REDIRECT;
        error = esp_http_client_set_redirection(this->client_);
        esp_http_client_clear_response_buffer(this->client_);
        esp_http_client_close(this->client_);
        if (error != ESP_OK) return error;
        // A redirect's MIME type and body do not describe the final image.
        transfer.gif_response = false;
        transfer.response_ready_ms = 0;
        continue;
      }
#ifdef USE_ESPCONTROL_NEXT_COVER
      if (transfer.job->prefetch) {
        if (status != HTTP_CODE_OK) return ESP_FAIL;
        if (static_cast<uint64_t>(length) > IMAGE_PIPELINE_STANDARD_TRANSFER_LIMIT_BYTES)
          return ESP_ERR_INVALID_SIZE;
      }
#endif
      if (status >= 300) {
        // No image is needed for 304 or HTTP errors.
        return ESP_OK;
      }
      char scratch[1024];
      while (true) {
        if (transfer.job->cancelled.load()) return ESP_FAIL;
        if (transfer.size_limit_exceeded) return ESP_ERR_INVALID_SIZE;
        if (transfer.allocation_failed) return ESP_ERR_NO_MEM;
        const int received = esp_http_client_read(this->client_, scratch, sizeof(scratch));
        if (received < 0) return received == -ESP_ERR_HTTP_EAGAIN ? ESP_ERR_HTTP_READ_TIMEOUT : ESP_FAIL;
        // Drain bytes cached during fetch_headers even when IDF already marks
        // the network response complete, before reusing this client.
        if (received == 0)
          return esp_http_client_is_complete_data_received(this->client_) ? ESP_OK : ESP_ERR_HTTP_CONNECTION_CLOSED;
        error = append_response_data_(&transfer, this->client_, scratch, static_cast<size_t>(received));
        if (error != ESP_OK) return error;
      }
    }
    return ESP_ERR_HTTP_MAX_REDIRECT;
  }

  P4PipelineResult *perform_(P4PipelineJob *job) {
    if (!job || job->cancelled.load()) return nullptr;
    auto *result = new (std::nothrow) P4PipelineResult();
    if (!result) return nullptr;
    result->owner = job->owner;
    result->generation = job->generation;

    P4PipelineTransfer transfer;
    transfer.job = job;
    transfer.request_started_ms = millis();
    result->request_started_ms = transfer.request_started_ms;

    esp_err_t setup_error = ESP_OK;
#ifdef USE_ESPCONTROL_NEXT_COVER
    // Never reuse a foreground client's TLS settings for a predicted URL.
    if (job->prefetch) this->reset_client_();
#endif
    if (!this->client_) {
      esp_http_client_config_t config{};
      config.url = job->url;
      config.method = HTTP_METHOD_GET;
      config.timeout_ms = LOCAL_ARTWORK_HTTP_TIMEOUT_MS;
#ifdef USE_ESPCONTROL_NEXT_COVER
      if (job->prefetch) {
        // The worker checks cancellation between blocking calls. Keep each
        // speculative wait short so foreground requests can take over.
        config.timeout_ms = 1500;
        if (strncmp(job->url, "https://", 8) == 0) config.crt_bundle_attach = esp_crt_bundle_attach;
      }
#endif
      config.disable_auto_redirect = true;
      config.max_redirection_count = 3;
      config.auth_type = HTTP_AUTH_TYPE_NONE;
      config.event_handler = http_event_;
      config.user_data = &transfer;
      config.buffer_size = 8192;
      this->client_ = esp_http_client_init(&config);
    } else {
      // set_url may emit a disconnect event; replace the old stack context first.
      esp_http_client_set_user_data(this->client_, &transfer);
      setup_error = esp_http_client_set_url(this->client_, job->url);
      if (setup_error == ESP_OK) setup_error = esp_http_client_set_method(this->client_, HTTP_METHOD_GET);
    }
    if (!this->client_) {
      uint32_t completed_at = millis();
      result->error = ESP_ERR_NO_MEM;
      result->response_ready_ms = completed_at;
      result->first_byte_ms = completed_at;
      result->transfer_complete_ms = completed_at;
      return result;
    }
    if (setup_error != ESP_OK) {
      result->error = setup_error;
      this->reset_client_();
      return result;
    }

    for (const auto &header : job->headers) {
      esp_http_client_set_header(this->client_, header.name.c_str(), header.value.c_str());
    }

    if (job->cancelled.load()) {
      delete result;
      this->reset_client_();
      return nullptr;
    }

    esp_err_t error = this->perform_transfer_(transfer);
    uint32_t completed_at = millis();
    if (job->cancelled.load()) {
      heap_caps_free(transfer.data);
      delete result;
      this->reset_client_();
      return nullptr;
    }
    for (const auto &header : job->headers) {
      esp_http_client_delete_header(this->client_, header.name.c_str());
    }

    // Streaming requests must retire the connection explicitly, including
    // servers that close it after a successful response. Reuse client storage.
    if (error == ESP_OK) {
      esp_http_client_clear_response_buffer(this->client_);
      esp_http_client_close(this->client_);
    }
    result->status = esp_http_client_get_status_code(this->client_);
    result->error = transfer.size_limit_exceeded ? ESP_ERR_INVALID_SIZE
        : transfer.allocation_failed ? ESP_ERR_NO_MEM : error;
    result->data = transfer.data;
    result->size = transfer.size;
    result->request_started_ms = transfer.request_started_ms;
    result->response_ready_ms = transfer.response_ready_ms ? transfer.response_ready_ms : completed_at;
    result->first_byte_ms = transfer.first_byte_ms ? transfer.first_byte_ms : result->response_ready_ms;
    result->transfer_complete_ms = completed_at;
    // A persistent client must never retain a pointer into this stack frame.
    esp_http_client_set_user_data(this->client_, nullptr);
#ifdef USE_ESPCONTROL_NEXT_COVER
    if (job->prefetch) {
      this->reset_client_();
#ifdef USE_ARTWORK_IMAGE_JPEG_SUPPORT
      if (result->error == ESP_OK && result->status == HTTP_CODE_OK) {
        result->jpeg_target = job->jpeg_target;
        decode_p4_jpeg_in_background(result->data, result->size, job->jpeg_target, job->cancelled, result->jpeg);
      }
#endif
      // Only the prepared pixels and byte count are needed by the loop.
      heap_caps_free(result->release_data());
      return result;
    }
#endif
    if (result->error != ESP_OK) this->reset_client_();
    return result;
  }

  void cancel_locked_(ArtworkImage *owner) {
    for (size_t i = 0; i < this->pending_count_;) {
      if (this->pending_[i]->owner != owner) {
        i++;
        continue;
      }
      delete this->pending_[i];
      for (size_t next = i + 1; next < this->pending_count_; next++) {
        this->pending_[next - 1] = this->pending_[next];
      }
      this->pending_[--this->pending_count_] = nullptr;
    }
    if (this->active_ && this->active_->owner == owner) {
      this->active_->cancelled.store(true);
    }
    this->discard_completed_for_owner_locked_(owner);
    for (auto &failure : this->allocation_failures_) {
      if (failure.owner == owner) failure = P4PipelineAllocationFailure{};
    }
  }

  void record_allocation_failure_locked_(const P4PipelineJob *job) {
    if (!job) return;
    for (auto &failure : this->allocation_failures_) {
      if (failure.owner && failure.owner != job->owner) continue;
      failure.owner = job->owner;
      failure.generation = job->generation;
      return;
    }
    ESP_LOGE(TAG, "No slot available to report ESP32-P4 pipeline allocation failure");
  }

  void reset_client_() {
    if (!this->client_) return;
    esp_http_client_cleanup(this->client_);
    this->client_ = nullptr;
  }

  void lock_() { xSemaphoreTake(this->mutex_, portMAX_DELAY); }
  void unlock_() { xSemaphoreGive(this->mutex_); }

  SemaphoreHandle_t mutex_{nullptr};
  TaskHandle_t task_{nullptr};
  bool ready_{false};
  P4PipelineJob *pending_[P4_PIPELINE_PENDING_SLOTS]{};
  size_t pending_count_{0};
  P4PipelineJob *active_{nullptr};
  P4PipelineResult *completed_[P4_PIPELINE_COMPLETED_SLOTS]{};
  size_t completed_count_{0};
  P4PipelineAllocationFailure allocation_failures_[P4_PIPELINE_ALLOCATION_FAILURE_SLOTS]{};
  uint64_t next_sequence_{0};
  esp_http_client_handle_t client_{nullptr};
};
#endif

inline bool is_color_on(const Color &color) {
  // This produces the most accurate monochrome conversion, but is slightly slower.
  //  return (0.2125 * color.r + 0.7154 * color.g + 0.0721 * color.b) > 127;

  // Approximation using fast integer computations; produces acceptable results
  // Equivalent to 0.25 * R + 0.5 * G + 0.25 * B
  return ((color.r >> 2) + (color.g >> 1) + (color.b >> 2)) & 0x80;
}

ArtworkImage::ArtworkImage(const std::string &url, int width, int height, ImageFormat format,
                         ImageResizeMode resize_mode, ImageType type, image::Transparency transparency,
                         uint32_t download_buffer_size, bool is_big_endian, bool allow_insecure_local_urls)
    : Image(nullptr, 0, 0, type, transparency),
      buffer_(nullptr),
      download_buffer_(0),
      download_buffer_initial_size_(download_buffer_size),
      // Compressed JPEG/PNG data can be larger than the resized RGB565 output.
      // Keep the transfer limit independent from the decoded image dimensions.
      max_download_buffer_size_(ABSOLUTE_MAX_DOWNLOAD_BUFFER_SIZE),
      format_(format),
      resize_mode_(resize_mode),
      fixed_width_(width),
      fixed_height_(height),
      is_big_endian_(is_big_endian),
      allow_insecure_local_urls_(allow_insecure_local_urls),
      buffer_width_(0),
      buffer_height_(0),
      start_time_(0) {
  this->set_url(url);
}

ArtworkImage::~ArtworkImage() {
  this->stop_animation_();
  this->end_connection_();
  this->cancel_service_request_();
}

void ArtworkImage::draw(int x, int y, display::Display *display, Color color_on, Color color_off) {
  if (this->data_start_) {
    Image::draw(x, y, display, color_on, color_off);
  } else if (this->placeholder_) {
    this->placeholder_->draw(x, y, display, color_on, color_off);
  }
}

void ArtworkImage::release() {
  this->stop_animation_();
  this->update_pending_ = false;
  this->pending_url_.clear();
  this->end_connection_();
  this->cancel_service_request_();
  this->retire_active_buffer_();
  this->cleanup_retired_buffers_(true);
}

size_t ArtworkImage::resize_(int width_in, int height_in) {
  const auto [width, height, content_width, content_height, offset_x, offset_y] =
      image_resize_geometry(width_in, height_in, this->fixed_width_, this->fixed_height_,
                            this->resize_mode_ == ImageResizeMode::COVER);
  size_t new_size = this->get_buffer_size_(width, height);
  if (!this->retired_buffers_.empty()) {
    ESP_LOGI(TAG, "Freeing retired artwork buffers before next decode: need=%zu retired_bytes=%zu",
             new_size, this->retired_buffer_bytes_());
    this->cleanup_retired_buffers_(true);
  }
  if (this->decode_buffer_) {
    if (new_size <= this->get_decode_buffer_size_()) {
      const bool geometry_changed = this->decode_buffer_width_ != width || this->decode_buffer_height_ != height ||
          this->decode_content_width_ != content_width || this->decode_content_height_ != content_height ||
          this->decode_offset_x_ != offset_x || this->decode_offset_y_ != offset_y;
      this->decode_buffer_width_ = width;
      this->decode_buffer_height_ = height;
      this->decode_content_width_ = content_width;
      this->decode_content_height_ = content_height;
      this->decode_offset_x_ = offset_x;
      this->decode_offset_y_ = offset_y;
      this->initialize_decode_buffer_();
      if (geometry_changed) ESP_LOGI(TAG, "Artwork fit: source=%dx%d target=%dx%d content=%dx%d offset=%d,%d",
               width_in, height_in, width, height, content_width, content_height, offset_x, offset_y);
      return new_size;
    }
    this->allocator_.deallocate(this->decode_buffer_, this->get_decode_buffer_size_());
    this->decode_buffer_ = nullptr;
    this->decode_buffer_width_ = 0;
    this->decode_buffer_height_ = 0;
    this->decode_content_width_ = 0;
    this->decode_content_height_ = 0;
    this->decode_offset_x_ = 0;
    this->decode_offset_y_ = 0;
  }
  ESP_LOGV(TAG, "Allocating decode buffer of %zu bytes", new_size);
  this->decode_buffer_ = this->allocator_.allocate(new_size);
  if (this->decode_buffer_ == nullptr) {
    this->transfer_failure_ = TransferFailure::RESOURCE;
    ESP_LOGE(TAG, "allocation of %zu bytes failed. Biggest block in heap: %zu Bytes", new_size,
             this->allocator_.get_max_free_block_size());
    // Report failure after the decoder returns, preserving its stack frame.
    return 0;
  }
  this->decode_buffer_width_ = width;
  this->decode_buffer_height_ = height;
  this->decode_content_width_ = content_width;
  this->decode_content_height_ = content_height;
  this->decode_offset_x_ = offset_x;
  this->decode_offset_y_ = offset_y;
  this->initialize_decode_buffer_();
  ESP_LOGI(TAG, "Artwork fit: source=%dx%d target=%dx%d content=%dx%d offset=%d,%d",
           width_in, height_in, width, height, content_width, content_height, offset_x, offset_y);
  return new_size;
}

void ArtworkImage::initialize_decode_buffer_() {
  // The margin fill overwrites every byte above and below a fitted picture.
  // Clear just the content rows to avoid writing those PSRAM bands twice.
  // Packed binary rows also have padding bits, so clear their full storage.
  const bool letterboxed = this->resize_mode_ == ImageResizeMode::FIT && this->get_bpp() >= 8 &&
                           this->decode_content_height_ < this->decode_buffer_height_;
  const int first_row = letterboxed ? this->decode_offset_y_ : 0;
  const int rows = letterboxed ? this->decode_content_height_ : this->decode_buffer_height_;
  const size_t stride = this->get_buffer_size_(this->decode_buffer_width_, 1);
  memset(this->decode_buffer_ + first_row * stride, 0, rows * stride);
  this->fill_fit_background_();
}

void ArtworkImage::set_fit_background_color(uint32_t color) {
  color &= 0xFFFFFF;
  if (color == this->fit_background_color_) return;
  this->fit_background_color_ = color;
  // Repaint only the margins. Keep the photo, including a partially decoded
  // replacement, intact when the runtime palette changes.
  if (this->fill_fit_background_(this->buffer_, this->buffer_width_, this->buffer_height_,
                                this->buffer_content_width_, this->buffer_content_height_,
                                this->buffer_offset_x_, this->buffer_offset_y_)) {
    this->invalidate_lvgl_cache_();
  }
  this->fill_fit_background_();
}

void ArtworkImage::fill_fit_background_() {
  if (this->resize_mode_ != ImageResizeMode::FIT) return;
  this->fill_fit_background_(this->decode_buffer_, this->decode_buffer_width_, this->decode_buffer_height_,
                             this->decode_content_width_, this->decode_content_height_,
                             this->decode_offset_x_, this->decode_offset_y_);
}

bool ArtworkImage::fill_fit_background_(uint8_t *buffer, int width, int height,
                                       int content_width, int content_height,
                                       int offset_x, int offset_y) {
  if (!buffer || width <= 0 || height <= 0 || content_width <= 0 || content_height <= 0 ||
      (content_width >= width && content_height >= height)) return false;
  const int left = std::max(0, offset_x);
  const int top = std::max(0, offset_y);
  const int right = std::min(width, offset_x + content_width);
  const int bottom = std::min(height, offset_y + content_height);
  const Color background(
      static_cast<uint8_t>((this->fit_background_color_ >> 16) & 0xFF),
      static_cast<uint8_t>((this->fit_background_color_ >> 8) & 0xFF),
      static_cast<uint8_t>(this->fit_background_color_ & 0xFF), 0xFF);
  // Encode once so each margin uses the same byte order, alpha and chroma key
  // as image pixels. Packed binary rows still need individual bit updates.
  const int pixel_bytes = this->get_bpp() / 8;
  uint8_t pixel[4]{};
  if (pixel_bytes) this->draw_pixel_to_buffer_(pixel, 1, 0, 0, background);
  const bool uniform = pixel_bytes && std::all_of(pixel, pixel + pixel_bytes,
      [&](uint8_t value) { return value == pixel[0]; });
  auto fill_row = [&](int y, int start_x, int end_x) {
    if (start_x >= end_x) return;
    if (!pixel_bytes) {
      for (int x = start_x; x < end_x; ++x) this->draw_pixel_to_buffer_(buffer, width, x, y, background);
      return;
    }
    auto *row = buffer + (static_cast<size_t>(y) * width + start_x) * pixel_bytes;
    const size_t bytes = static_cast<size_t>(end_x - start_x) * pixel_bytes;
    if (uniform) {
      memset(row, pixel[0], bytes);
      return;
    }
    // Rows within each band have identical margins. Reuse the preceding
    // row once the first row of that band has been painted.
    if (y > 0 && y != top && y != bottom) {
      memcpy(row, row - static_cast<size_t>(width) * pixel_bytes, bytes);
      return;
    }
    memcpy(row, pixel, pixel_bytes);
    for (size_t filled = pixel_bytes; filled < bytes; filled *= 2)
      memcpy(row + filled, row, std::min(filled, bytes - filled));
  };
  for (int y = 0; y < height; y++) {
    if (y < top || y >= bottom) {
      fill_row(y, 0, width);
    } else {
      fill_row(y, 0, left);
      fill_row(y, right, width);
    }
  }
  return true;
}

bool ArtworkImage::claim_owner(ImageResultObserver& observer) {
  if (this->get_update_interval() != SCHEDULER_DONT_RUN || this->is_busy_() ||
      this->has_on_finished_callbacks() || this->has_on_error_callbacks() ||
      this->animation_visible_ || this->animation_redraw_ || this->animation_screen_active_)
    return false;
  return this->result_channel_.claim(observer);
}

bool ArtworkImage::request_owned_update(ImageResultObserver& observer, uint64_t request,
                                        const std::string& url, int max_source_dim) {
  if (!this->result_channel_.owned_by(observer) || request == 0) return false;
  this->cancel_update();
  // ImageService dispatches only from normal loop maintenance, so completion
  // cannot precede arming this token. The downloader owns its URL copy.
  if (this->request_update_url(url, max_source_dim).empty()) return false;
  return this->result_channel_.arm(observer, this->service_generation_, request);
}

void ArtworkImage::release_owner(ImageResultObserver& observer) {
  if (!this->result_channel_.owned_by(observer)) return;
  this->cancel_update();
  this->result_channel_.release(observer);
}

std::string ArtworkImage::request_update_url(const std::string& url, int max_source_dim) {
  this->result_channel_.clear();
  const int target_side = std::max(this->fixed_width_, this->fixed_height_);
  const int max_dim = max_source_dim > 0 ? max_source_dim : (target_side > 0 ? target_side : 600);
  auto sizing = ArtworkSizePolicy::CAP;
#ifdef USE_ESPCONTROL_NEXT_COVER
  if (this == prefetch_worker_owner) sizing = ArtworkSizePolicy::MATCH_VIEW;
#endif
  std::string effective_url = cap_artwork_url(url, max_dim, sizing);
  if (effective_url != url) {
    ESP_LOGI(TAG, "Requested sized artwork for a %dpx target", max_dim);
  }
  if (!this->validate_url_(effective_url)) {
    return "";
  }
  if (this->service_pending_) {
    this->url_ = effective_url;
    this->service_generation_++;
    ImageService::instance().request(this, this->service_generation_, this->request_priority_);
    ESP_LOGD(TAG, "Updated queued artwork request before it started");
    return effective_url;
  }
  if (this->is_busy_()) {
    if (effective_url == this->url_) {
      if (this->update_pending_) {
        this->update_pending_ = false;
        this->pending_url_.clear();
        ESP_LOGI(TAG, "Cancelled superseded queued artwork update after source returned to active URL");
      }
      ESP_LOGI(TAG, "Artwork update already in progress for URL; ignoring duplicate request");
      return effective_url;
    }
    this->queue_pending_update_(effective_url);
    return effective_url;
  }
  this->url_ = effective_url;
  this->update();
  return effective_url;
}

void ArtworkImage::cancel_update() {
  this->result_channel_.clear();
  this->update_pending_ = false;
  this->pending_url_.clear();
  if (this->is_busy_()) {
    ESP_LOGW(TAG, "Cancelling in-flight artwork update");
    this->end_connection_();
    this->cancel_service_request_();
  }
}

#ifdef USE_ESPCONTROL_NEXT_COVER
// Used only from the ESPHome loop. The speculative image is never attached to LVGL.
struct CoverPrediction {
  struct Hint {
    std::string player;
    uint64_t current{0}, track{0};
    std::string url;
    uint32_t received_at{0};
    bool retried{false}, started{false};

    bool valid(uint32_t now) const {
      return track && now - received_at < 15 * 60 * 1000;
    }
  };
  Hint pending, staged;
  std::string visible_player;
  uint64_t visible_track{0};
  int width{0}, height{0};
  bool cover{false};
  uint32_t generation{0};
};
static CoverPrediction next_cover;

// Metadata can overtake an image waiting in the service queue, even when
// the player's proxy URL never changes. Invalidate without doing I/O here.
void ArtworkImage::observe_cover_track(std::string_view player, uint64_t track) {
  auto &p = next_cover;
  if (!track) return;
  if (player == p.staged.player && track != p.staged.track &&
      (track != p.staged.current || (player == p.visible_player && p.visible_track == p.staged.track)))
    p.staged.track = 0;
  if (player == p.visible_player) {
    if (player == p.pending.player && p.visible_track == p.pending.current && track != p.pending.current)
      p.pending.track = 0;
    p.visible_track = track;
  }
}

// Only bypass metadata settling for pixels already available to this view.
// Probing must not change the active view or invalidate another request.
uint64_t ArtworkImage::prepared_cover_track(std::string_view player, int width, int height, bool cover) {
  const auto *src = prefetch_worker_owner;
  const auto &hint = next_cover.staged;
  if (!src || !src->decode_buffer_ || hint.player != player || !hint.valid(millis()) ||
      src->decode_buffer_width_ != width || src->decode_buffer_height_ != height ||
      (src->resize_mode_ == ImageResizeMode::COVER) != cover)
    return 0;
  return hint.track;
}

bool ArtworkImage::prepared_cover_matches(std::string_view player, uint64_t track) const {
  return track && track == prepared_cover_track(player, fixed_width_, fixed_height_,
                                                 resize_mode_ == ImageResizeMode::COVER);
}

bool ArtworkImage::just_applied_cover(uint64_t track) const {
  return track && applied_cover_track_ == track && this->has_image() && millis() - applied_cover_at_ < 2000;
}

uint32_t ArtworkImage::cover_ticket(std::string_view player, uint64_t track, int width, int height, bool cover) {
  auto &p = next_cover;
  observe_cover_track(player, track);
  p.visible_player.assign(player);
  p.visible_track = track;
  p.width = width;
  p.height = height;
  p.cover = cover;
  auto *src = prefetch_worker_owner;
  if (!src || !p.staged.valid(millis()) || player != p.staged.player) return 0;
  const bool same_view = src->fixed_width_ == width && src->fixed_height_ == height &&
                         (src->resize_mode_ == ImageResizeMode::COVER) == cover;
  if (!same_view && track == p.staged.current && !p.pending.track) {
    // Reuse the original URL so switching to a larger view can request a
    // larger thumbnail while the predicted item is still in the future.
    p.pending = std::exchange(p.staged, {});
    src->release();
    return 0;
  }
  if (!same_view || track != p.staged.track) return 0;
  if (src->p4_pipeline_pending_) src->consume_p4_pipeline_result_();
  return prepared_cover_track(player, width, height, cover) == track ? p.generation : 0;
}

void ArtworkImage::prefetch_cover(const std::string &player, uint64_t current, uint64_t track, const std::string &url) {
  auto &p = next_cover;
  if (player.empty() || player.size() > 255) return;
  const uint32_t now = millis();
  const bool valid = current && track && current != track && !url.empty() && url.size() <= 4096 &&
                     (this->can_use_p4_pipeline(url) || url.rfind("https://", 0) == 0);
  // B -> C may arrive before the display consumes B. A correction to A -> B
  // must revoke the old pixels immediately, even when only the URL changed.
  if (p.staged.valid(now) && p.staged.player == player && p.staged.track != current) {
    // Ignore a late A -> B once B -> C is underway.
    if (valid && p.staged.current == track && p.visible_player == player && p.visible_track == track) return;
    // A failing server or unsupported image must not make a repeating HA
    // trigger start another transfer every loop. Corrections still win.
    const bool recent_attempt = p.staged.started && now - this->request_started_ms_ < 30000;
    if (valid && p.staged.current == current && p.staged.track == track &&
        (this->is_busy_() || this->decode_buffer_ || recent_attempt) &&
        (p.staged.url == url ||
         cap_artwork_url(url, std::max(fixed_width_, fixed_height_), ArtworkSizePolicy::MATCH_VIEW) == this->get_url())) {
      // A duplicate A -> B must not erase an early B -> C.
      return;
    }
    this->release();
    p.staged = {};
  }
  if (!valid) {
    if (p.pending.player == player) p.pending = {};
    return;
  }
  if (p.pending.valid(now) && p.pending.player == player) {
    // Keep the original grace deadline even if HA repeats the same hint.
    if (p.pending.current == current && p.pending.track == track && p.pending.url == url) return;
    // The previous prediction can also arrive again just after the handoff.
    if (p.visible_player == player && p.visible_track == track && p.pending.current == track) return;
  }
  p.pending = {player, current, track, url, now};
  // Coalesce bursts and leave the API callback before starting work. The
  // periodic service still handles expiry, changed views and interruptions.
  this->defer("next_cover", [this]() { this->service_cover_hint(); });
}

void ArtworkImage::service_cover_hint() {
  auto &p = next_cover;
  const uint32_t now = millis();
  if (p.staged.current && !p.staged.valid(now)) {
    this->release();
    p.staged = {};
  }
  if (!p.pending.valid(now)) {
    if (p.pending.current) p.pending = {};
    return;
  }
  if (p.visible_player != p.pending.player || p.visible_track != p.pending.current || p.width <= 0 || p.height <= 0 ||
      p.width > 1280 || p.height > 1280) return;
  // A finished JPEG may still be waiting in the worker's result queue.
  if ((this->decode_buffer_ || this->p4_pipeline_pending_) && p.staged.player == p.pending.player &&
      p.staged.track == p.pending.current && now - p.pending.received_at < 4000) return;
  this->release();
  p.staged = {};
  prefetch_worker_owner = this;
  if (!++p.generation) ++p.generation;
  p.staged = std::exchange(p.pending, {});
  p.staged.started = false;
  this->set_target_size(p.width, p.height);
  this->set_resize_mode(p.cover ? ImageResizeMode::COVER : ImageResizeMode::FIT);
  this->request_update_url(p.staged.url);
}

void ArtworkImage::yield_cover_prefetch_() {
  // Queued background work already has lower priority. If the worker has
  // finished, collect its pixels before a foreground update can cancel it.
  if (!this->service_active_ || (this->p4_pipeline_pending_ && this->consume_p4_pipeline_result_())) return;
  auto &p = next_cover;
  this->cancel_update();
  if (!p.pending.track && !p.staged.retried && p.staged.valid(millis()) &&
      p.visible_player == p.staged.player && p.visible_track == p.staged.current) {
    p.pending = std::exchange(p.staged, {});
    p.pending.retried = true;
  }
}

void ArtworkImage::arm_cover_ticket(uint32_t ticket) {
  cover_ticket_ = this->service_pending_ ? ticket : 0;
  cover_request_generation_ = this->service_generation_;
}

bool ArtworkImage::take_prefetched_cover_() {
  auto &p = next_cover;
  auto *src = prefetch_worker_owner;
  if (!cover_ticket_ || cover_ticket_ != p.generation || cover_request_generation_ != service_generation_ ||
      !p.staged.valid(millis()) || !src || !src->decode_buffer_ || src == this || this->type_ != src->type_ ||
      this->transparency_ != src->transparency_ || this->is_big_endian_ != src->is_big_endian_ ||
      fixed_width_ != src->decode_buffer_width_ || fixed_height_ != src->decode_buffer_height_ ||
      resize_mode_ != src->resize_mode_)
    return false;
  this->discard_decode_buffer_();
  decode_buffer_ = std::exchange(src->decode_buffer_, nullptr);
  decode_buffer_width_ = src->decode_buffer_width_;
  decode_buffer_height_ = src->decode_buffer_height_;
  decode_content_width_ = src->decode_content_width_;
  decode_content_height_ = src->decode_content_height_;
  decode_offset_x_ = src->decode_offset_x_;
  decode_offset_y_ = src->decode_offset_y_;
  applied_cover_track_ = p.staged.track;
  applied_cover_at_ = millis();
  p.staged = {};
  if (p.pending.track) src->defer("next_cover", [src]() { src->service_cover_hint(); });
  cover_ticket_ = 0;
  this->fill_fit_background_();
  this->last_http_status_ = HTTP_CODE_OK;
  this->start_time_ = ::time(nullptr);
  ESP_LOGI(TAG, "Publishing prepared next cover");
  this->finish_download_();
  return true;
}
#endif

void ArtworkImage::update() {
#ifdef USE_ESPCONTROL_NEXT_COVER
  if (prefetch_worker_owner && prefetch_worker_owner != this) prefetch_worker_owner->yield_cover_prefetch_();
#endif
  this->result_channel_.clear();
  if (this->service_pending_) {
    this->service_generation_++;
    ImageService::instance().request(this, this->service_generation_, this->request_priority_);
    return;
  }
  if (this->service_active_ || this->downloader_ != nullptr || this->decoder_ != nullptr) {
    this->queue_pending_update_(this->url_);
    return;
  }
  this->service_generation_++;
  this->service_pending_ = true;
  ImageService::instance().request(this, this->service_generation_, this->request_priority_);
}

bool ArtworkImage::start_service_update_(uint32_t generation) {
  if (!this->service_pending_ || generation != this->service_generation_) return false;
#ifdef USE_ESPCONTROL_NEXT_COVER
  if (this == prefetch_worker_owner) {
    auto &p = next_cover;
    this->service_pending_ = false;
    if (!p.staged.valid(millis()) || p.visible_player != p.staged.player || p.visible_track != p.staged.current)
      return false;
    // A visible image may have consumed RAM while this job was queued.
    const size_t bytes = size_t(fixed_width_) * fixed_height_ * 2;
    multi_heap_info_t psram{};
    heap_caps_get_info(&psram, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (psram.largest_free_block < bytes ||
        psram.total_free_bytes < 3 * bytes + IMAGE_PIPELINE_NEXT_COVER_PSRAM_HEADROOM_BYTES)
      return false;
    p.staged.started = true;
  }
#endif
  this->service_pending_ = false;
  this->service_active_ = true;
  this->start_update_();
  return true;
}

void ArtworkImage::start_update_() {
  this->pause_animation_for_refresh_();
  this->max_download_buffer_size_ = ABSOLUTE_MAX_DOWNLOAD_BUFFER_SIZE;
  this->transfer_failure_ = TransferFailure::CONTENT;
  this->last_http_status_ = 0;
  this->last_error_was_ha_media_proxy_ = false;
  this->peak_download_buffer_size_ = this->download_buffer_.size();
  this->completed_transfer_bytes_ = 0;
  this->request_started_ms_ = millis();
  this->response_ready_ms_ = 0;
  this->first_byte_ms_ = 0;
  this->transfer_complete_ms_ = 0;
  this->decode_started_ms_ = 0;
#ifdef USE_ESPCONTROL_NEXT_COVER
  // Neither a speculative fetch nor a cache hit probes the HA endpoint.
  this->transfer_stamp_ = {};
  applied_cover_track_ = 0;
  if (this->take_prefetched_cover_()) return;
  if (this != prefetch_worker_owner)
#endif
    this->transfer_stamp_ = TransferObserver::instance().begin(this->url_, this->service_generation_);
  ESP_LOGI(TAG, "Updating image %s", sanitize_artwork_url_for_log(this->url_).c_str());
  ESP_LOGD(TAG, "Artwork URL source: %s", classify_artwork_url_for_log(this->url_));
  this->log_state_("request-start");

  std::vector<http_request::Header> headers = {};

  http_request::Header accept_header;
  accept_header.name = "Accept";
  std::string accept_mime_type;
  switch (this->format_) {
    case ImageFormat::AUTO:
      accept_mime_type = "image/jpeg, image/png, image/bmp, image/gif";
      break;
#ifdef USE_ARTWORK_IMAGE_JPEG_SUPPORT
    case ImageFormat::JPEG:
      accept_mime_type = "image/jpeg";
      break;
#endif  // USE_ARTWORK_IMAGE_JPEG_SUPPORT
#ifdef USE_ARTWORK_IMAGE_PNG_SUPPORT
    case ImageFormat::PNG:
      accept_mime_type = "image/png";
      break;
#endif  // USE_ARTWORK_IMAGE_PNG_SUPPORT
#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
    case ImageFormat::GIF:
      accept_mime_type = "image/gif";
      break;
#endif
#ifdef USE_ARTWORK_IMAGE_BMP_SUPPORT
    case ImageFormat::BMP:
      accept_mime_type = "image/bmp";
      break;
#endif
    default:
      accept_mime_type = "image/*";
  }
  accept_header.value = accept_mime_type + ",*/*;q=0.8";

  headers.push_back(accept_header);

  for (auto &header : this->request_headers_) {
    headers.push_back(http_request::Header{header.first, header.second.value()});
  }

#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
  const bool use_p4_pipeline = this->can_use_p4_pipeline(this->url_);
  if (use_p4_pipeline && this->start_p4_pipeline_(headers)) {
    ESP_LOGD(TAG, "Queued artwork on ESP32-P4 image pipeline");
    return;
  }
#ifdef USE_ESPCONTROL_NEXT_COVER
  if (this == prefetch_worker_owner) {
    this->fail_download_();
    return;
  }
#endif
  if (use_p4_pipeline)
    ESP_LOGW(TAG, "ESP32-P4 image pipeline unavailable; using loop-based downloader");
#endif

#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32S3)
  if (this->start_s3_transfer_(std::move(headers))) {
    ESP_LOGD(TAG, "Queued artwork on guarded ESP32-S3 transfer task");
    return;
  }
  this->transfer_failure_ = TransferFailure::RESOURCE;
  ESP_LOGE(TAG, "Guarded ESP32-S3 transfer task unavailable; refusing synchronous artwork request");
  this->fail_download_();
  return;
#endif

  if (this->should_use_local_idf_url_(this->url_)) {
    this->downloader_ = this->get_local_idf_(this->url_, headers);
  } else {
    this->downloader_ = this->parent_->get(this->url_, headers, {CONTENT_TYPE_HEADER_NAME});
  }

  if (this->downloader_ == nullptr) {
    if (this->transfer_failure_ != TransferFailure::RESOURCE)
      this->transfer_failure_ = TransferFailure::TRANSPORT;
    this->last_error_was_ha_media_proxy_ = is_ha_media_proxy_url(this->url_);
    ESP_LOGE(TAG, "Download failed before response; source=%s url=%s",
             classify_artwork_url_for_log(this->url_), sanitize_artwork_url_for_log(this->url_).c_str());
    this->fail_download_();
    return;
  }
  this->response_ready_ms_ = millis();

  int http_code = this->downloader_->status_code;
  this->last_http_status_ = http_code;
  this->log_state_("response-ready");
  if (http_code == HTTP_CODE_NOT_MODIFIED) {
    // Image hasn't changed on server. Skip download.
    ESP_LOGI(TAG, "Server returned HTTP 304 (Not Modified). Download skipped.");
    this->end_connection_();
    if (this->has_newer_pending_update_()) {
      this->complete_service_request_();
      return;
    }
    this->notify_result_(true, true);
    return;
  }
  if (http_code != HTTP_CODE_OK) {
    this->transfer_failure_ = TransferFailure::HTTP;
    this->last_http_status_ = http_code;
    this->last_error_was_ha_media_proxy_ = is_ha_media_proxy_url(this->url_);
    ESP_LOGE(TAG, "Artwork HTTP result: status=%d content_length=%zu content_type=%s source=%s url=%s",
             http_code, this->downloader_->content_length,
             response_header_for_log(this->downloader_.get(), CONTENT_TYPE_HEADER_NAME).c_str(),
             classify_artwork_url_for_log(this->url_), sanitize_artwork_url_for_log(this->url_).c_str());
    this->fail_download_();
    return;
  }

  ESP_LOGD(TAG, "Starting download");
  size_t total_size = this->get_sane_content_length_();

  if (this->format_ == ImageFormat::AUTO) {
    ESP_LOGD(TAG, "Deferring auto image format detection until magic bytes are available");
    this->log_state_("format-detect-wait");
    this->start_time_ = ::time(nullptr);
    this->last_data_millis_ = millis();
    this->enable_loop();
    return;
  }

  ImageFormat resolved = this->detect_format_();
  if (!this->create_decoder_(resolved, total_size)) {
    this->fail_download_();
    return;
  }
  this->log_state_("decoder-ready");
  ESP_LOGI(TAG, "Downloading image (Size: %zu)", total_size);
  this->start_time_ = ::time(nullptr);
  this->last_data_millis_ = millis();
  this->enable_loop();
}

bool ArtworkImage::can_use_p4_pipeline(const std::string &url) const {
#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
#ifdef USE_ESPCONTROL_NEXT_COVER
  if (this == prefetch_worker_owner && url.rfind("https://", 0) == 0) return true;
#endif
  return this->p4_pipeline_priority_ != P4_PIPELINE_DISABLED &&
         this->should_use_local_idf_url_(url);
#else
  (void) url;
  return false;
#endif
}

bool ArtworkImage::should_use_local_idf_url_(const std::string &url) const {
  bool is_http = url.rfind("http://", 0) == 0;
  bool is_https = url.rfind("https://", 0) == 0;
  if (!is_http && !(is_https && this->allow_insecure_local_urls_)) {
    return false;
  }

  size_t host_start = is_https ? 8 : 7;
  size_t host_end = url.find_first_of("/?#", host_start);
  std::string authority = url.substr(host_start, host_end == std::string::npos ? std::string::npos : host_end - host_start);
  size_t at = authority.rfind('@');
  if (at != std::string::npos) {
    authority = authority.substr(at + 1);
  }

  std::string host;
  if (!authority.empty() && authority.front() == '[') {
    size_t end = authority.find(']');
    host = end == std::string::npos ? authority : authority.substr(1, end - 1);
  } else {
    size_t colon = authority.find(':');
    host = colon == std::string::npos ? authority : authority.substr(0, colon);
  }

  std::transform(host.begin(), host.end(), host.begin(), [](unsigned char c) { return std::tolower(c); });
  return this->is_private_or_local_host_(host);
}

bool ArtworkImage::is_private_or_local_host_(const std::string &host) const {
  if (host == "localhost" || host == "homeassistant.local" ||
      (host.size() > 6 && host.compare(host.size() - 6, 6, ".local") == 0)) {
    return true;
  }
  if (host.rfind("fe80:", 0) == 0 || host == "::1") {
    return true;
  }

  int parts[4] = {-1, -1, -1, -1};
  const char *cursor = host.c_str();
  char *end = nullptr;
  for (int i = 0; i < 4; i++) {
    long value = std::strtol(cursor, &end, 10);
    if (end == cursor || value < 0 || value > 255) {
      return false;
    }
    parts[i] = static_cast<int>(value);
    if (i < 3) {
      if (*end != '.') return false;
      cursor = end + 1;
    } else if (*end != '\0') {
      return false;
    }
  }

  return parts[0] == 10 || parts[0] == 127 || (parts[0] == 192 && parts[1] == 168) ||
         (parts[0] == 172 && parts[1] >= 16 && parts[1] <= 31) || (parts[0] == 169 && parts[1] == 254);
}

std::shared_ptr<http_request::HttpContainer> ArtworkImage::get_local_idf_(
    const std::string &url, const std::vector<http_request::Header> &headers) {
#ifdef USE_ESP_IDF
  bool secure = url.rfind("https://", 0) == 0;
  std::string safe_url = sanitize_artwork_url_for_log(url);
  if (secure) {
    ESP_LOGW(TAG, "Using insecure TLS for local artwork URL: %s", safe_url.c_str());
  } else {
    ESP_LOGD(TAG, "Using guarded local artwork request: %s", safe_url.c_str());
  }
  esp_http_client_config_t config = {};
  config.url = url.c_str();
  config.method = HTTP_METHOD_GET;
  config.timeout_ms = std::min<int>(this->parent_->get_timeout(), LOCAL_ARTWORK_HTTP_TIMEOUT_MS);
  config.disable_auto_redirect = false;
  config.max_redirection_count = 3;
  config.auth_type = HTTP_AUTH_TYPE_NONE;
  config.event_handler = insecure_local_http_event_handler;

  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (client == nullptr) {
    this->transfer_failure_ = TransferFailure::RESOURCE;
    ESP_LOGE(TAG, "Local artwork request failed; client could not be initialized");
    return nullptr;
  }

  auto container = std::make_shared<LocalHttpContainer>(client);
  container->set_parent(this->parent_);
  container->set_secure(secure);
  esp_http_client_set_user_data(client, static_cast<void *>(container.get()));

  for (const auto &header : headers) {
    esp_http_client_set_header(client, header.name.c_str(), header.value.c_str());
  }

  const uint32_t start = millis();
  App.feed_wdt();
  esp_err_t err = esp_http_client_open(client, 0);
  App.feed_wdt();
  if (err != ESP_OK) {
    if (err == ESP_ERR_NO_MEM) this->transfer_failure_ = TransferFailure::RESOURCE;
    ESP_LOGE(TAG, "Local artwork request failed: %s source=%s url=%s", esp_err_to_name(err),
             classify_artwork_url_for_log(url), safe_url.c_str());
    container->end();
    return nullptr;
  }

  int64_t content_length = esp_http_client_fetch_headers(client);
  App.feed_wdt();
  container->content_length = content_length > 0 ? static_cast<size_t>(content_length) : 0;
  container->set_content_length_known(content_length > 0);
  container->set_chunked(esp_http_client_is_chunked_response(client));
  container->status_code = esp_http_client_get_status_code(client);
  if (container->status_code <= 0 && is_ha_media_proxy_url(url)) {
    ESP_LOGW(TAG, "Home Assistant media proxy returned an unknown HTTP status; trying artwork bytes anyway");
    container->status_code = HTTP_CODE_OK;
  }
  container->duration_ms = millis() - start;
  return container;
#else
  return this->parent_->get(url, headers, {CONTENT_TYPE_HEADER_NAME});
#endif
}

size_t ArtworkImage::get_sane_content_length_() const {
  if (!this->downloader_) {
    return 0;
  }
  size_t content_length = this->downloader_->content_length;
  if (content_length > this->max_download_buffer_size_) {
    ESP_LOGW(TAG, "Ignoring artwork content length beyond transfer limit: %zu > %zu",
             content_length, this->max_download_buffer_size_);
    return 0;
  }
  return content_length;
}

void ArtworkImage::loop() {
  this->loop_animation_();
  ImageService::instance().process_pending();
  this->cleanup_retired_buffers_(false);
  if (this->s3_transfer_pending_) {
    this->consume_s3_transfer_result_();
    return;
  }
  if (this->p4_pipeline_pending_) {
    this->consume_p4_pipeline_result_();
    return;
  }
  if (!this->decoder_ && !this->downloader_) {
    if (this->retired_buffers_.empty()
#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
        && !this->animation_
#endif
    ) {
      this->disable_loop();
    }
    return;
  }

  // Deferred decoder creation for AUTO format: read data for magic-byte detection
  if (!this->decoder_ && this->downloader_) {
    if (!this->ensure_download_buffer_capacity_()) {
      this->transfer_failure_ = TransferFailure::RESOURCE;
      this->fail_download_();
      return;
    }

    size_t available = std::min(this->download_buffer_.free_capacity(), this->download_buffer_initial_size_);
    uint8_t *target = this->download_buffer_.append();
    if (target == nullptr || available == 0) {
      ESP_LOGE(TAG, "Artwork download buffer became unavailable before format detection");
      this->fail_download_();
      return;
    }
    auto len = this->downloader_->read(target, available);
    bool transfer_complete = false;
    if (len > 0) {
      this->download_buffer_.write(len);
      this->last_data_millis_ = millis();
      this->note_response_bytes_();
    } else if (len < 0) {
      this->transfer_failure_ = TransferFailure::TRANSPORT;
      ESP_LOGE(TAG, "Download failed while detecting image format: %d", len);
      this->fail_download_();
      return;
    } else if (this->downloader_->is_read_complete()) {
      transfer_complete = true;
      if (this->download_buffer_.unread() < 12) {
        ESP_LOGE(TAG, "Download finished before enough data was received to detect image format");
        this->fail_download_();
        return;
      }
    }

    if (this->download_buffer_.unread() < 12) {
      if (millis() - this->last_data_millis_ > DOWNLOAD_STALL_TIMEOUT_MS) {
        this->transfer_failure_ = TransferFailure::TRANSPORT;
        ESP_LOGE(TAG, "Download stalled waiting for format detection bytes");
        this->fail_download_();
      }
      return;
    }

    ImageFormat resolved = this->detect_format_();
    if (resolved == ImageFormat::AUTO) {
      ESP_LOGE(TAG, "Could not determine image format from headers or file content; content_type=%s bytes=%zu source=%s",
               response_header_for_log(this->downloader_.get(), CONTENT_TYPE_HEADER_NAME).c_str(),
               this->download_buffer_.unread(), classify_artwork_url_for_log(this->url_));
      this->fail_download_();
      return;
    }

    size_t total_size = this->get_sane_content_length_();
    if (total_size == 0 && transfer_complete) {
      total_size = this->downloader_->get_bytes_read();
    }
    if (!this->create_decoder_(resolved, total_size)) {
      this->fail_download_();
      return;
    }
    this->log_state_("decoder-ready");
    ESP_LOGI(TAG, "Downloading image (Size: %zu)", total_size);

    // Feed already-buffered data to the newly created decoder
    if (!this->decode_buffered_data_()) {
      this->fail_download_();
      return;
    }
    if (this->decoder_->is_finished()) {
      this->finish_download_();
    }
    return;
  }

  if (this->decoder_->is_finished()) {
    this->finish_download_();
    return;
  }
  if (this->decoder_->is_decoding()) {
    if (!this->decode_buffered_data_()) {
      this->fail_download_();
      return;
    }
    if (this->decoder_->is_finished()) {
      this->finish_download_();
    }
    return;
  }
  if (this->downloader_ == nullptr) {
    ESP_LOGE(TAG, "Downloader not instantiated; cannot download");
    return;
  }

  if (!this->ensure_download_buffer_capacity_()) {
    this->transfer_failure_ = TransferFailure::RESOURCE;
    this->fail_download_();
    return;
  }

  size_t available = std::min(this->download_buffer_.free_capacity(), this->download_buffer_initial_size_);
  uint8_t *target = this->download_buffer_.append();
  if (target == nullptr || available == 0) {
    ESP_LOGE(TAG, "Artwork download buffer became unavailable before reading image data");
    this->fail_download_();
    return;
  }
  auto len = this->downloader_->read(target, available);
  if (len > 0) {
    this->download_buffer_.write(len);
    this->last_data_millis_ = millis();
    this->note_response_bytes_();
    if (!this->decode_buffered_data_()) {
      this->fail_download_();
      return;
    }
    if (this->decoder_->is_finished()) {
      this->finish_download_();
    }
    return;
  }

  if (len < 0) {
    this->transfer_failure_ = TransferFailure::TRANSPORT;
    ESP_LOGE(TAG, "Download failed while reading image data: %d", len);
    this->fail_download_();
    return;
  }

  if (this->downloader_->is_read_complete()) {
    if (this->transfer_complete_ms_ == 0) this->transfer_complete_ms_ = millis();
    if (this->decoder_->has_unknown_download_size()) {
      this->decoder_->set_download_size(this->downloader_->get_bytes_read());
      ESP_LOGD(TAG, "HTTP transfer complete; inferred image size: %zu bytes", this->downloader_->get_bytes_read());
    }
    if (!this->decode_buffered_data_()) {
      this->fail_download_();
      return;
    }
    if (this->decoder_->is_finished()) {
      this->finish_download_();
      return;
    }
    if (this->decoder_->is_decoding()) {
      return;
    }
    ESP_LOGE(TAG, "HTTP transfer finished before image decoder completed");
    this->fail_download_();
    return;
  }

  if (millis() - this->last_data_millis_ > DOWNLOAD_STALL_TIMEOUT_MS) {
    this->transfer_failure_ = TransferFailure::TRANSPORT;
    ESP_LOGE(TAG, "Download stalled: no data received for %" PRIu32 "ms (buffered %zu bytes)",
             DOWNLOAD_STALL_TIMEOUT_MS, this->download_buffer_.unread());
    this->fail_download_();
    return;
  }
}

bool ArtworkImage::start_s3_transfer_(
    std::vector<http_request::Header> &&headers) {
#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32S3)
  this->download_buffer_.reset();
  ++this->s3_transfer_generation_;
  const int timeout_ms = this->parent_ ? this->parent_->get_timeout() : 10000;
  const size_t replacement_bytes =
      this->fixed_width_ > 0 && this->fixed_height_ > 0
          ? this->get_buffer_size_(this->fixed_width_, this->fixed_height_)
          : 0;
  const size_t reserved_free_bytes =
      replacement_bytes + IMAGE_PIPELINE_S3_PSRAM_HEADROOM_BYTES;
  if (!S3ArtworkTransferService::instance().submit(
          this, this->s3_transfer_generation_, this->url_, std::move(headers),
          this->allow_insecure_local_urls_, timeout_ms, reserved_free_bytes,
          replacement_bytes)) {
    return false;
  }
  this->s3_transfer_pending_ = true;
  this->start_time_ = ::time(nullptr);
  this->last_data_millis_ = millis();
  this->enable_loop();
  return true;
#else
  (void) headers;
  return false;
#endif
}

bool ArtworkImage::consume_s3_transfer_result_() {
#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32S3)
  bool allocation_failed = false;
  S3ArtworkTransferResult *result =
      S3ArtworkTransferService::instance().take(
          this, this->s3_transfer_generation_, &allocation_failed);
  if (allocation_failed) {
    this->transfer_failure_ = TransferFailure::RESOURCE;
    this->s3_transfer_pending_ = false;
    ESP_LOGE(TAG, "ESP32-S3 artwork transfer could not allocate its result");
    this->log_state_("s3-transfer-allocation-failed");
    this->fail_download_();
    return true;
  }
  if (!result) return false;

  this->s3_transfer_pending_ = false;
  this->last_http_status_ = result->status;
  this->last_error_was_ha_media_proxy_ = is_ha_media_proxy_url(this->url_);
  this->request_started_ms_ = result->request_started_ms;
  this->response_ready_ms_ = result->response_ready_ms;
  this->first_byte_ms_ = result->first_byte_ms;
  this->transfer_complete_ms_ = result->transfer_complete_ms;
  this->completed_transfer_bytes_ = result->size;

  const bool status_ok = p4_pipeline_http_status_is_success(
      result->status, this->last_error_was_ha_media_proxy_);
  const bool publishable = background_transfer_result_can_publish(
      this->s3_transfer_generation_, result->generation, false,
      result->error == ESP_OK, result->error != ESP_ERR_NO_MEM, status_ok,
      result->status == HTTP_CODE_NOT_MODIFIED, result->size,
      this->max_download_buffer_size_);
  if (!publishable) {
    this->transfer_failure_ = result->error == ESP_ERR_NO_MEM ? TransferFailure::RESOURCE
        : result->status >= 400 ? TransferFailure::HTTP
        : result->error == ESP_ERR_INVALID_SIZE || result->error == ESP_ERR_INVALID_ARG ||
          result->error == ESP_ERR_INVALID_RESPONSE
            ? TransferFailure::CONTENT
        : result->error != ESP_OK ? TransferFailure::TRANSPORT : TransferFailure::CONTENT;
    ESP_LOGE(TAG,
             "ESP32-S3 artwork transfer failed: error=%s status=%d bytes=%zu source=%s url=%s",
             esp_err_to_name(result->error), result->status, result->size,
             classify_artwork_url_for_log(this->url_),
             sanitize_artwork_url_for_log(this->url_).c_str());
    delete result;
    this->log_state_("s3-transfer-failed");
    this->fail_download_();
    return true;
  }
  if (result->status <= 0 && this->last_error_was_ha_media_proxy_) {
    ESP_LOGW(TAG,
             "Home Assistant media proxy returned an unknown HTTP status; trying artwork bytes anyway");
    this->last_http_status_ = HTTP_CODE_OK;
  }
  if (result->status == HTTP_CODE_NOT_MODIFIED) {
    delete result;
    this->log_timing_("not-modified", 0);
    if (this->has_newer_pending_update_()) {
      this->complete_service_request_();
      return true;
    }
    this->notify_result_(true, true);
    return true;
  }
  if (result->size < 12 || result->size > this->max_download_buffer_size_) {
    ESP_LOGE(TAG, "ESP32-S3 artwork transfer returned an invalid image size: %zu",
             result->size);
    delete result;
    this->fail_download_();
    return true;
  }

  const size_t result_size = result->size;
  uint8_t *result_data = result->release_data();
  if (!this->download_buffer_.adopt(result_data, result_size)) {
    heap_caps_free(result_data);
    ESP_LOGE(TAG, "ESP32-S3 artwork transfer returned an invalid transfer buffer");
    delete result;
    this->fail_download_();
    return true;
  }
  this->peak_download_buffer_size_ =
      std::max(this->peak_download_buffer_size_, result_size);
  delete result;

  const ImageFormat resolved = this->detect_format_();
  if (resolved == ImageFormat::AUTO ||
      !this->create_decoder_(resolved, this->completed_transfer_bytes_)) {
    ESP_LOGE(TAG,
             "ESP32-S3 artwork transfer could not create a decoder for the response");
    this->fail_download_();
    return true;
  }
  this->log_state_("s3-transfer-decoder-ready");
  if (!this->decode_buffered_data_()) {
    this->fail_download_();
    return true;
  }
  if (this->decoder_->is_finished()) {
    this->finish_download_();
  } else if (background_transfer_decode_is_incomplete(
                 this->decoder_->is_finished(), this->decoder_->is_decoding())) {
    ESP_LOGE(TAG,
             "ESP32-S3 artwork transfer finished before image decoder completed");
    this->fail_download_();
  }
  return true;
#else
  return false;
#endif
}

void ArtworkImage::cancel_s3_transfer_() {
#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32S3)
  if (this->s3_transfer_pending_) {
    S3ArtworkTransferService::instance().cancel(this);
  }
#endif
  this->s3_transfer_pending_ = false;
  ++this->s3_transfer_generation_;
}

bool ArtworkImage::start_p4_pipeline_(std::vector<http_request::Header> &headers) {
#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
  this->download_buffer_.reset();
  this->p4_pipeline_generation_++;
  if (!P4ImagePipeline::instance().submit(
          this, this->p4_pipeline_generation_, static_cast<uint8_t>(this->p4_pipeline_priority_),
          this->url_, headers
#if defined(USE_ESPCONTROL_NEXT_COVER) && defined(USE_ARTWORK_IMAGE_JPEG_SUPPORT)
          , p4_next_cover_target(*this, this->format_)
#endif
          )) {
    return false;
  }
  this->p4_pipeline_pending_ = true;
  this->start_time_ = ::time(nullptr);
  this->last_data_millis_ = millis();
  this->enable_loop();
  return true;
#else
  (void) headers;
  return false;
#endif
}

bool ArtworkImage::consume_p4_pipeline_result_() {
#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
  bool allocation_failed = false;
  P4PipelineResult *result =
      P4ImagePipeline::instance().take(this, this->p4_pipeline_generation_,
                                       &allocation_failed);
  if (allocation_failed) {
    this->transfer_failure_ = TransferFailure::RESOURCE;
    this->p4_pipeline_pending_ = false;
    ESP_LOGE(TAG, "ESP32-P4 image pipeline could not allocate its result");
    this->fail_download_();
    return true;
  }
  if (!result) return false;

  this->p4_pipeline_pending_ = false;
  this->last_http_status_ = result->status;
  this->last_error_was_ha_media_proxy_ = is_ha_media_proxy_url(this->url_);
  this->request_started_ms_ = result->request_started_ms;
  this->response_ready_ms_ = result->response_ready_ms;
  this->first_byte_ms_ = result->first_byte_ms;
  this->transfer_complete_ms_ = result->transfer_complete_ms;
  this->completed_transfer_bytes_ = result->size;

  bool status_ok = p4_pipeline_http_status_is_success(
      result->status, this->last_error_was_ha_media_proxy_);
  if (result->error != ESP_OK || !status_ok) {
    this->transfer_failure_ = result->error == ESP_ERR_NO_MEM ? TransferFailure::RESOURCE
        : result->status >= 400 ? TransferFailure::HTTP
        : result->error == ESP_ERR_INVALID_SIZE || result->error == ESP_ERR_INVALID_ARG ||
          result->error == ESP_ERR_INVALID_RESPONSE
            ? TransferFailure::CONTENT
        : result->error != ESP_OK ? TransferFailure::TRANSPORT : TransferFailure::CONTENT;
    ESP_LOGE(TAG, "ESP32-P4 image pipeline request failed: error=%s status=%d bytes=%zu",
             esp_err_to_name(result->error), result->status, result->size);
    delete result;
    this->fail_download_();
    return true;
  }
  if (result->status <= 0 && this->last_error_was_ha_media_proxy_) {
    ESP_LOGW(TAG, "Home Assistant media proxy returned an unknown HTTP status; trying artwork bytes anyway");
    result->status = HTTP_CODE_OK;
    this->last_http_status_ = HTTP_CODE_OK;
  }
  if (result->status == HTTP_CODE_NOT_MODIFIED) {
    delete result;
    this->log_timing_("not-modified", 0);
    if (this->has_newer_pending_update_()) {
      this->complete_service_request_();
      return true;
    }
    this->notify_result_(true, true);
    return true;
  }
  this->max_download_buffer_size_ = image_pipeline_transfer_limit(
      true, image_pipeline_gif_signature(result->data, result->size));
  if (result->size < 12 || result->size > this->max_download_buffer_size_) {
    ESP_LOGE(TAG, "ESP32-P4 image pipeline returned an invalid image size: %zu", result->size);
    delete result;
    this->fail_download_();
    return true;
  }

#if defined(USE_ESPCONTROL_NEXT_COVER) && defined(USE_ARTWORK_IMAGE_JPEG_SUPPORT)
  if (result->jpeg.data && result->jpeg_target == p4_next_cover_target(*this, this->format_)) {
    this->cleanup_retired_buffers_(true);
    this->discard_decode_buffer_();
    const auto &geometry = result->jpeg.geometry;
    this->decode_buffer_ = std::exchange(result->jpeg.data, nullptr);
    this->decode_buffer_width_ = geometry.width;
    this->decode_buffer_height_ = geometry.height;
    this->decode_content_width_ = geometry.content_width;
    this->decode_content_height_ = geometry.content_height;
    this->decode_offset_x_ = geometry.offset_x;
    this->decode_offset_y_ = geometry.offset_y;
    this->decode_started_ms_ = result->jpeg.started_ms;
    this->peak_download_buffer_size_ = std::max(this->peak_download_buffer_size_, result->size);
    delete result;
    // This private component never draws. Leave the pixels in staging
    // until the real view applies its own margins and publishes them once.
    this->log_timing_("prepared", this->completed_transfer_bytes_);
    this->complete_service_request_();
    return true;
  }
#endif

#ifdef USE_ESPCONTROL_NEXT_COVER
  // Unsupported/progressive JPEGs remain eligible for normal foreground decoding.
  if (this == prefetch_worker_owner) {
    delete result;
    this->fail_download_();
    return true;
  }
#endif
  size_t result_size = result->size;
  uint8_t *result_data = result->release_data();
  if (!this->download_buffer_.adopt(result_data, result_size)) {
    heap_caps_free(result_data);
    ESP_LOGE(TAG, "ESP32-P4 image pipeline returned an invalid transfer buffer");
    delete result;
    this->fail_download_();
    return true;
  }
  this->peak_download_buffer_size_ =
      std::max(this->peak_download_buffer_size_, result_size);
  delete result;

  ImageFormat resolved = this->detect_format_();
  if (resolved == ImageFormat::AUTO || !this->create_decoder_(resolved, this->completed_transfer_bytes_)) {
    ESP_LOGE(TAG, "ESP32-P4 image pipeline could not create a decoder for the response");
    this->fail_download_();
    return true;
  }
  this->log_state_("p4-pipeline-decoder-ready");
  if (!this->decode_buffered_data_()) {
    this->fail_download_();
    return true;
  }
  if (this->decoder_->is_finished()) this->finish_download_();
  return true;
#else
  return false;
#endif
}

void ArtworkImage::cancel_p4_pipeline_() {
#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
  if (this->p4_pipeline_pending_) P4ImagePipeline::instance().cancel(this);
#endif
  this->p4_pipeline_pending_ = false;
  this->p4_pipeline_generation_++;
}

void ArtworkImage::map_chroma_key(Color &color) {
  if (this->transparency_ == image::TRANSPARENCY_CHROMA_KEY) {
    if (color.g == 1 && color.r == 0 && color.b == 0) {
      color.g = 0;
    }
    if (color.w < 0x80) {
      color.r = 0;
      color.g = this->type_ == ImageType::IMAGE_TYPE_RGB565 ? 4 : 1;
      color.b = 0;
    }
  }
}

void ArtworkImage::draw_pixel_(int x, int y, Color color) {
  if (!this->decode_buffer_) {
    ESP_LOGE(TAG, "Decode buffer not allocated!");
    return;
  }
  if (x < 0 || y < 0 || x >= this->decode_buffer_width_ || y >= this->decode_buffer_height_) {
    ESP_LOGE(TAG, "Tried to paint a pixel (%d,%d) outside the image!", x, y);
    return;
  }
  this->draw_pixel_to_buffer_(this->decode_buffer_, this->decode_buffer_width_, x, y, color);
}

void ArtworkImage::draw_pixel_to_buffer_(uint8_t *buffer, int width, int x, int y, Color color) {
  uint32_t pos = (x + y * width) * this->get_bpp() / 8;
  switch (this->type_) {
    case ImageType::IMAGE_TYPE_BINARY: {
      const uint32_t width_8 = ((width + 7u) / 8u) * 8u;
      pos = x + y * width_8;
      auto bitno = 0x80 >> (pos % 8u);
      pos /= 8u;
      auto on = is_color_on(color);
      if (this->has_transparency() && color.w < 0x80)
        on = false;
      if (on) {
        buffer[pos] |= bitno;
      } else {
        buffer[pos] &= ~bitno;
      }
      break;
    }
    case ImageType::IMAGE_TYPE_GRAYSCALE: {
      auto gray = static_cast<uint8_t>(0.2125 * color.r + 0.7154 * color.g + 0.0721 * color.b);
      if (this->transparency_ == image::TRANSPARENCY_CHROMA_KEY) {
        if (gray == 1) {
          gray = 0;
        }
        if (color.w < 0x80) {
          gray = 1;
        }
      } else if (this->transparency_ == image::TRANSPARENCY_ALPHA_CHANNEL) {
        if (color.w != 0xFF)
          gray = color.w;
      }
      buffer[pos] = gray;
      break;
    }
    case ImageType::IMAGE_TYPE_RGB565: {
      this->map_chroma_key(color);
      uint16_t col565 = display::ColorUtil::color_to_565(color);
      if (this->is_big_endian_) {
        buffer[pos + 0] = static_cast<uint8_t>((col565 >> 8) & 0xFF);
        buffer[pos + 1] = static_cast<uint8_t>(col565 & 0xFF);
      } else {
        buffer[pos + 0] = static_cast<uint8_t>(col565 & 0xFF);
        buffer[pos + 1] = static_cast<uint8_t>((col565 >> 8) & 0xFF);
      }
      if (this->transparency_ == image::TRANSPARENCY_ALPHA_CHANNEL) {
        buffer[pos + 2] = color.w;
      }
      break;
    }
    case ImageType::IMAGE_TYPE_RGB: {
      this->map_chroma_key(color);
      buffer[pos + 0] = color.r;
      buffer[pos + 1] = color.g;
      buffer[pos + 2] = color.b;
      if (this->transparency_ == image::TRANSPARENCY_ALPHA_CHANNEL) {
        buffer[pos + 3] = color.w;
      }
      break;
    }
    default:
      // Configuration restricts artwork to the formats handled above.
      break;
  }
}

ImageFormat ArtworkImage::detect_format_() {
  if (this->format_ != ImageFormat::AUTO) {
    return this->format_;
  }

  // Prefer magic bytes because Home Assistant proxy headers can be stale for
  // identical media_player_proxy paths whose cache parameter points at new art.
  if (this->download_buffer_.unread() >= 4) {
    const uint8_t *data = this->download_buffer_.data();
    if (data[0] == 0xFF && data[1] == 0xD8) {
      if (this->detect_progressive_jpeg_()) {
        ESP_LOGW(TAG, "Detected progressive JPEG from magic bytes; attempting native JPEG decoder");
      } else {
        ESP_LOGV(TAG, "Detected JPEG from magic bytes; decoder will report baseline/progressive from the header");
      }
      return ImageFormat::JPEG;
    }
    if (data[0] == 0x89 && data[1] == 0x50 && data[2] == 0x4E && data[3] == 0x47) {
      ESP_LOGD(TAG, "Detected PNG from magic bytes");
      return ImageFormat::PNG;
    }
    if (data[0] == 'B' && data[1] == 'M') {
      ESP_LOGD(TAG, "Detected BMP from magic bytes");
      return ImageFormat::BMP;
    }
    if (this->detect_heic_()) {
      ESP_LOGW(TAG, "Detected HEIC/HEIF from file signature");
      return ImageFormat::HEIC;
    }
  }

  if (this->download_buffer_.unread() >= 6) {
    const auto *data = this->download_buffer_.data();
    if (memcmp(data, "GIF87a", 6) == 0 || memcmp(data, "GIF89a", 6) == 0) return ImageFormat::GIF;
  }

  // Fallback: Content-Type header
  if (this->downloader_) {
    std::string ct = str_lower_case(this->downloader_->get_response_header(CONTENT_TYPE_HEADER_NAME));
    if (ct.find("image/jpeg") != std::string::npos || ct.find("image/jpg") != std::string::npos) {
      ESP_LOGD(TAG, "Detected JPEG from Content-Type: %s", ct.c_str());
      return ImageFormat::JPEG;
    }
    if (ct.find("image/png") != std::string::npos) {
      ESP_LOGD(TAG, "Detected PNG from Content-Type: %s", ct.c_str());
      return ImageFormat::PNG;
    }
    if (ct.find("image/gif") != std::string::npos) return ImageFormat::GIF;
    if (ct.find("image/bmp") != std::string::npos || ct.find("image/x-ms-bmp") != std::string::npos) {
      ESP_LOGD(TAG, "Detected BMP from Content-Type: %s", ct.c_str());
      return ImageFormat::BMP;
    }
    if (ct.find("image/heic") != std::string::npos || ct.find("image/heif") != std::string::npos) {
      ESP_LOGW(TAG, "Detected HEIC/HEIF from Content-Type: %s", ct.c_str());
      return ImageFormat::HEIC;
    }
  }

  return ImageFormat::AUTO;
}

bool ArtworkImage::detect_progressive_jpeg_() {
  size_t len = this->download_buffer_.unread();
  const uint8_t *data = this->download_buffer_.data();
  if (len < 4 || data[0] != 0xFF || data[1] != 0xD8) {
    return false;
  }

  size_t pos = 2;
  while (pos + 3 < len) {
    while (pos < len && data[pos] != 0xFF) pos++;
    while (pos < len && data[pos] == 0xFF) pos++;
    if (pos >= len) break;

    uint8_t marker = data[pos++];
    if (marker == 0xDA || marker == 0xD9) {
      break;
    }
    if (marker >= 0xD0 && marker <= 0xD7) {
      continue;
    }
    if (pos + 1 >= len) break;
    uint16_t segment_len = (static_cast<uint16_t>(data[pos]) << 8) | data[pos + 1];
    if (segment_len < 2) break;

    if (marker == 0xC2) {
      return true;
    }
    if (marker == 0xC0) {
      return false;
    }
    pos += segment_len;
  }
  return false;
}

bool ArtworkImage::detect_heic_() {
  size_t len = this->download_buffer_.unread();
  const uint8_t *data = this->download_buffer_.data();
  if (len < 12) {
    return false;
  }
  if (data[4] != 'f' || data[5] != 't' || data[6] != 'y' || data[7] != 'p') {
    return false;
  }

  for (size_t pos = 8; pos + 3 < len && pos < 64; pos += 4) {
    if ((data[pos] == 'h' && data[pos + 1] == 'e' && data[pos + 2] == 'i' &&
         (data[pos + 3] == 'c' || data[pos + 3] == 'x')) ||
        (data[pos] == 'h' && data[pos + 1] == 'e' && data[pos + 2] == 'v' &&
         (data[pos + 3] == 'c' || data[pos + 3] == 'x')) ||
        (data[pos] == 'm' && data[pos + 1] == 'i' && data[pos + 2] == 'f' && data[pos + 3] == '1') ||
        (data[pos] == 'm' && data[pos + 1] == 's' && data[pos + 2] == 'f' && data[pos + 3] == '1')) {
      return true;
    }
  }
  return false;
}

bool ArtworkImage::create_decoder_(ImageFormat format, size_t total_size) {
  this->gif_decoding_ = false;
#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
  if (format == ImageFormat::GIF) {
#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
    this->max_download_buffer_size_ = image_pipeline_transfer_limit(true, true);
    if (total_size == 0 && this->downloader_) total_size = this->get_sane_content_length_();
#endif
    this->suspend_hidden_animations_();
    this->decoder_ = make_unique<GifDecoder>(this);
    this->gif_decoding_ = true;
  }
#endif
  if (format == ImageFormat::HEIC) {
    ESP_LOGE(TAG, "HEIC/HEIF artwork detected, but no native HEIC decoder is bundled for this firmware; source=%s",
             classify_artwork_url_for_log(this->url_));
    return false;
  }
#ifdef USE_ARTWORK_IMAGE_JPEG_SUPPORT
  if (format == ImageFormat::JPEG) {
    ESP_LOGV(TAG, "Allocating JPEG decoder");
    this->decoder_ = esphome::make_unique<JpegDecoder>(this);
  }
#endif
#ifdef USE_ARTWORK_IMAGE_PNG_SUPPORT
  if (format == ImageFormat::PNG) {
    ESP_LOGD(TAG, "Allocating PNG decoder");
    this->decoder_ = make_unique<PngDecoder>(this);
  }
#endif
#ifdef USE_ARTWORK_IMAGE_BMP_SUPPORT
  if (format == ImageFormat::BMP) {
    ESP_LOGD(TAG, "Allocating BMP decoder");
    this->decoder_ = make_unique<BmpDecoder>(this);
  }
#endif
  if (!this->decoder_) {
    ESP_LOGE(TAG, "Could not instantiate decoder. Image format unsupported: %d", format);
    return false;
  }
  const int prepared = this->decoder_->prepare(total_size);
  if (prepared < 0) {
    if (prepared == DECODE_ERROR_OUT_OF_MEMORY) this->transfer_failure_ = TransferFailure::RESOURCE;
    this->decoder_.reset();
    return false;
  }
  return true;
}

void ArtworkImage::discard_decode_buffer_() {
  if (this->decode_buffer_) {
    this->allocator_.deallocate(this->decode_buffer_, this->get_decode_buffer_size_());
    this->decode_buffer_ = nullptr;
  }
  this->decode_buffer_width_ = 0;
  this->decode_buffer_height_ = 0;
  this->decode_content_width_ = 0;
  this->decode_content_height_ = 0;
  this->decode_offset_x_ = 0;
  this->decode_offset_y_ = 0;
}

void ArtworkImage::invalidate_lvgl_cache_() {
#ifdef USE_LVGL
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
  lv_image_cache_drop(&this->dsc_);
#else
  lv_img_cache_invalidate_src(&this->dsc_);
#endif
#endif
}

bool ArtworkImage::promote_decode_buffer_() {
  if (!this->decode_buffer_) {
    ESP_LOGE(TAG, "Decode finished without a decoded image buffer");
    return false;
  }
  if (this->decode_buffer_width_ <= 0 || this->decode_buffer_height_ <= 0) {
    ESP_LOGE(TAG, "Decode finished with invalid dimensions: %dx%d", this->decode_buffer_width_,
             this->decode_buffer_height_);
    return false;
  }

  this->retire_active_buffer_();
  this->buffer_ = this->decode_buffer_;
#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
  // Keep the classification with the published pixels even when playback
  // cannot claim an animation slot or a later fetch fails.
  this->buffer_is_animated_ = this->gif_decoding_ && this->decoder_ &&
                             static_cast<GifDecoder *>(this->decoder_.get())->is_animated();
#endif
  this->buffer_width_ = this->decode_buffer_width_;
  this->buffer_height_ = this->decode_buffer_height_;
  this->buffer_content_width_ = this->decode_content_width_;
  this->buffer_content_height_ = this->decode_content_height_;
  this->buffer_offset_x_ = this->decode_offset_x_;
  this->buffer_offset_y_ = this->decode_offset_y_;
  ESP_LOGI(TAG, "Artwork buffer ready: image=%dx%d content=%dx%d offset=%d,%d",
           this->buffer_width_, this->buffer_height_, this->buffer_content_width_, this->buffer_content_height_,
           this->buffer_offset_x_, this->buffer_offset_y_);
  this->decode_buffer_ = nullptr;
  this->decode_buffer_width_ = 0;
  this->decode_buffer_height_ = 0;
  this->decode_content_width_ = 0;
  this->decode_content_height_ = 0;
  this->decode_offset_x_ = 0;
  this->decode_offset_y_ = 0;

  this->data_start_ = this->buffer_;
  this->width_ = this->buffer_width_;
  this->height_ = this->buffer_height_;
  this->invalidate_lvgl_cache_();
#ifdef USE_LVGL
  memset(&this->dsc_, 0, sizeof(this->dsc_));
#endif
  return true;
}

void ArtworkImage::retire_active_buffer_() {
  if (!this->buffer_) {
    return;
  }
  this->retired_buffers_.push_back(RetiredBuffer{this->buffer_, this->get_buffer_size_(), millis()});
  this->buffer_ = nullptr;
  this->data_start_ = nullptr;
  this->buffer_is_animated_ = false;
  this->buffer_width_ = 0;
  this->buffer_height_ = 0;
  this->buffer_content_width_ = 0;
  this->buffer_content_height_ = 0;
  this->buffer_offset_x_ = 0;
  this->buffer_offset_y_ = 0;
  this->width_ = 0;
  this->height_ = 0;
  this->invalidate_lvgl_cache_();
#ifdef USE_LVGL
  memset(&this->dsc_, 0, sizeof(this->dsc_));
#endif
  this->limit_retired_buffers_();
  this->cleanup_retired_buffers_(false);
  if (!this->retired_buffers_.empty()) {
    this->enable_loop();
  }
}

void ArtworkImage::cleanup_retired_buffers_(bool force) {
  uint32_t now = millis();
  auto it = this->retired_buffers_.begin();
  size_t freed_bytes = 0;
  while (it != this->retired_buffers_.end()) {
    if (force || now - it->retired_at >= RETIRED_BUFFER_GRACE_MS) {
      freed_bytes += it->size;
      this->allocator_.deallocate(it->data, it->size);
      it = this->retired_buffers_.erase(it);
    } else {
      ++it;
    }
  }
  if (freed_bytes > 0) {
    size_t remaining_bytes = 0;
    for (const auto &buffer : this->retired_buffers_) {
      remaining_bytes += buffer.size;
    }
    ESP_LOGI(TAG, "Freed retired artwork buffers: freed=%zu remaining=%zu remaining_bytes=%zu",
             freed_bytes, this->retired_buffers_.size(), remaining_bytes);
  }
}

size_t ArtworkImage::retired_buffer_bytes_() const {
  size_t retired_bytes = 0;
  for (const auto &buffer : this->retired_buffers_) {
    retired_bytes += buffer.size;
  }
  return retired_bytes;
}

void ArtworkImage::limit_retired_buffers_() {
  while (this->retired_buffers_.size() > MAX_RETIRED_IMAGE_BUFFERS) {
    auto it = this->retired_buffers_.begin();
    ESP_LOGW(TAG, "Forcing retired artwork buffer cleanup: size=%zu remaining=%zu",
             it->size, this->retired_buffers_.size() - 1);
    this->allocator_.deallocate(it->data, it->size);
    this->retired_buffers_.erase(it);
  }
}

bool ArtworkImage::ensure_download_buffer_capacity_() {
  if (this->download_buffer_.free_capacity() > 0) {
    return true;
  }

  size_t current_size = this->download_buffer_.size();
  size_t target_size = current_size == 0 ? this->download_buffer_initial_size_ : current_size * 2;
  if (target_size > this->max_download_buffer_size_) {
    target_size = this->max_download_buffer_size_;
  }
  if (target_size <= current_size) {
    ESP_LOGE(TAG, "Artwork download exceeded transfer limit of %zu bytes",
             this->max_download_buffer_size_);
    return false;
  }

  ESP_LOGD(TAG, "Growing download buffer from %zu to %zu bytes", current_size, target_size);
#if defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32P4)
  if (this->gif_decoding_ && !background_transfer_psram_growth_preserves_reserve(
        heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
        current_size, target_size, IMAGE_PIPELINE_P4_GIF_PSRAM_HEADROOM_BYTES)) {
    ESP_LOGE(TAG, "GIF download cannot preserve %zu bytes of free PSRAM",
             IMAGE_PIPELINE_P4_GIF_PSRAM_HEADROOM_BYTES);
    return false;
  }
#endif
  bool resized = this->download_buffer_.resize(target_size) == target_size;
  if (resized) this->peak_download_buffer_size_ = std::max(this->peak_download_buffer_size_, target_size);
  return resized;
}

bool ArtworkImage::decode_buffered_data_() {
  if (!this->decoder_ || this->download_buffer_.unread() == 0) {
    return true;
  }

  size_t unread = this->download_buffer_.unread();
  if (this->decode_started_ms_ == 0) this->decode_started_ms_ = millis();
  auto fed = this->decoder_->decode(this->download_buffer_.data(), unread);
  if (fed < 0) {
    if (fed == DECODE_ERROR_OUT_OF_MEMORY) this->transfer_failure_ = TransferFailure::RESOURCE;
    ESP_LOGE(TAG, "Error when decoding image.");
    return false;
  }
  if (static_cast<size_t>(fed) > unread) {
    ESP_LOGE(TAG, "Decoder consumed %d bytes, but only %zu were buffered", fed, unread);
    return false;
  }
  this->download_buffer_.read(fed);
  return true;
}

void ArtworkImage::note_response_bytes_() {
  uint32_t now = millis();
  if (this->first_byte_ms_ == 0) this->first_byte_ms_ = now;
  if (this->downloader_ && this->downloader_->content_length > 0 &&
      this->downloader_->get_bytes_read() >= this->downloader_->content_length) {
    this->transfer_complete_ms_ = now;
  }
}

void ArtworkImage::log_timing_(const char *result, size_t bytes_read) const {
  if (this->request_started_ms_ == 0) return;
  uint32_t now = millis();
  uint32_t response_ready = this->response_ready_ms_ ? this->response_ready_ms_ : now;
  uint32_t first_byte = this->first_byte_ms_ ? this->first_byte_ms_ : response_ready;
  uint32_t transfer_complete = this->transfer_complete_ms_ ? this->transfer_complete_ms_ : now;
  uint32_t decode_started = this->decode_started_ms_ ? this->decode_started_ms_ : transfer_complete;
  ESP_LOGI(TAG,
           "Timing result=%s response=%lu first_byte=%lu transfer=%lu decode=%lu total=%lu bytes=%zu target=%dx%d",
           result ? result : "unknown",
           static_cast<unsigned long>(response_ready - this->request_started_ms_),
           static_cast<unsigned long>(first_byte - this->request_started_ms_),
           static_cast<unsigned long>(transfer_complete - first_byte),
           static_cast<unsigned long>(now - decode_started),
           static_cast<unsigned long>(now - this->request_started_ms_), bytes_read,
           this->fixed_width_, this->fixed_height_);
}

void ArtworkImage::finish_download_() {
  if (this->has_newer_pending_update_()) {
    ESP_LOGI(TAG, "Discarding completed artwork because a newer URL is queued");
    this->end_connection_();
    this->complete_service_request_();
    return;
  }
#if defined(USE_ARTWORK_IMAGE_GIF_SUPPORT) && defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32S3)
  const uint32_t admission_generation = this->service_generation_;
  const size_t playback_bytes = this->get_decode_buffer_size_();
  auto free_playback = [this, playback_bytes](uint8_t *data) {
    if (data) this->allocator_.deallocate(data, playback_bytes);
  };
  std::unique_ptr<uint8_t, decltype(free_playback)> playback(nullptr, free_playback);
  if (this->gif_decoding_ && this->animation_visible_ && this->decoder_ &&
      static_cast<GifDecoder *>(this->decoder_.get())->is_animated() &&
      this->prepare_animation_slot_(true) >= 0) {
    // The first surface cannot establish admission on its own: every later
    // frame needs a separate surface while LVGL still owns the visible one.
    playback.reset(this->allocator_.allocate(playback_bytes));
    if (!playback || heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) <
                         IMAGE_PIPELINE_S3_PSRAM_HEADROOM_BYTES) {
      this->transfer_failure_ = TransferFailure::RESOURCE;
      ESP_LOGW(TAG, "GIF playback cannot reserve staging and PSRAM headroom");
      this->fail_download_();
      return;
    }
  }
#endif
  if (!this->promote_decode_buffer_()) {
    this->fail_download_();
    return;
  }
  const size_t bytes_read = this->downloader_ ? this->downloader_->get_bytes_read()
                                              : this->completed_transfer_bytes_;
  if (this->transfer_complete_ms_ == 0) this->transfer_complete_ms_ = millis();
  this->log_timing_("success", bytes_read);
  this->log_state_("download-complete");
  ESP_LOGV(TAG, "Image fully downloaded: bytes=%zu image=%dx%d peak_download_buffer=%zu budget=%zu",
           bytes_read, this->width_, this->height_, this->peak_download_buffer_size_,
           this->max_download_buffer_size_);
  ESP_LOGV(TAG, "Total time: %" PRIu32 "s", (uint32_t) (::time(nullptr) - this->start_time_));
  this->replace_animation_();
  this->end_connection_();
#if defined(USE_ARTWORK_IMAGE_GIF_SUPPORT) && defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32S3)
  if (admission_generation != this->service_generation_) return;
  if (playback && this->animation_) {
    // Cleanup above retires the previous request's staging. Transfer this
    // reservation only after cleanup, before publishing a successful result.
    this->decode_buffer_ = playback.release();
    this->decode_buffer_width_ = this->buffer_width_;
    this->decode_buffer_height_ = this->buffer_height_;
    this->decode_content_width_ = this->buffer_content_width_;
    this->decode_content_height_ = this->buffer_content_height_;
    this->decode_offset_x_ = this->buffer_offset_x_;
    this->decode_offset_y_ = this->buffer_offset_y_;
  }
#endif
  this->log_state_("download-resources-released");
  App.feed_wdt();
#ifdef USE_LVGL
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 4, 0)
  this->get_lv_image_dsc();
#else
  this->get_lv_img_dsc();
#endif
#endif
  this->log_state_("lvgl-descriptor-ready");
  App.feed_wdt();
  this->notify_result_(true, false);
  App.feed_wdt();
  this->log_state_("download-callback-finished");
}

void ArtworkImage::fail_download_() {
  if (this->has_newer_pending_update_()) {
    ESP_LOGW(TAG, "Skipping stale artwork failure because a newer URL is queued");
    this->end_connection_();
    this->complete_service_request_();
    return;
  }
  const size_t bytes_read = this->downloader_ ? this->downloader_->get_bytes_read()
                                              : this->completed_transfer_bytes_;
  this->log_state_("request-failed");
  this->log_timing_("error", bytes_read);
  this->end_connection_();
  this->notify_result_(false, false);
}

void ArtworkImage::notify_result_(bool success, bool cached) {
  const uint32_t generation = this->service_generation_;
  TransferObserver::instance().complete(this->transfer_stamp_, generation, this->last_http_status_,
                                        success ? TransferFailure::NONE : this->transfer_failure_);
  // Both observers run on the main loop and may cancel/rebind the component.
  // A completed request must never notify or complete a replacement request.
  if (generation != this->service_generation_ || !this->service_active_) return;
  if (this->result_channel_.claimed()) {
    this->result_channel_.deliver(generation, success, cached);
  } else if (success) {
    this->download_finished_callback_.call(cached);
  } else {
    this->download_error_callback_.call();
  }
  if (generation == this->service_generation_) this->complete_service_request_();
}

void ArtworkImage::complete_service_request_() {
  if (!this->service_active_) return;
  if (this->update_pending_ && !this->pending_url_.empty()) {
    this->url_ = this->pending_url_;
    this->pending_url_.clear();
    this->update_pending_ = false;
    this->service_generation_++;
    this->service_pending_ = true;
    this->service_active_ = false;
    ESP_LOGI(TAG, "Re-queued latest artwork update");
    ImageService::instance().complete_and_request(this, this->service_generation_, this->request_priority_);
    return;
  }
  this->service_active_ = false;
  ImageService::instance().complete(this);
}

void ArtworkImage::cancel_service_request_() {
  this->result_channel_.clear();
  if (!this->service_pending_ && !this->service_active_) return;
  ++this->service_generation_;
  this->service_pending_ = false;
  this->service_active_ = false;
  ImageService::instance().cancel(this);
}

void ArtworkImage::queue_pending_update_(const std::string& url) {
  if (!this->validate_url_(url)) {
    return;
  }
  bool replaced = this->update_pending_ && this->pending_url_ != url;
  this->pending_url_ = url;
  this->update_pending_ = true;
  ESP_LOGW(TAG, "Artwork update %s while busy; latest URL will run after current work finishes",
           replaced ? "re-queued" : "queued");
  this->log_state_("update-queued");
}

void ArtworkImage::log_state_(const char *stage) {
  // A single image can emit four of these snapshots during publication.
  // Heap walks and sending the full dumps at 115200 baud both block the
  // display loop. Keep the per-image timing summary at the normal level.
#if ESPHOME_LOG_LEVEL >= ESPHOME_LOG_LEVEL_VERBOSE
  size_t heap_free = 0;
  size_t heap_largest;
  size_t internal_free = 0;
  size_t internal_largest = 0;
  size_t psram_free = 0;
  size_t psram_largest = 0;
#ifdef USE_ESP32
  heap_free = heap_caps_get_free_size(MALLOC_CAP_8BIT);
  heap_largest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  internal_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  internal_largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  psram_largest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  heap_largest = this->allocator_.get_max_free_block_size();
#endif
  size_t bytes_read = this->downloader_ ? this->downloader_->get_bytes_read() : 0;
  size_t content_length = this->downloader_ ? this->downloader_->content_length : 0;
  size_t retired_bytes = this->retired_buffer_bytes_();
  ESP_LOGV(TAG,
           "State %-24s url_len=%zu http=%zu/%zu dl_buf=%zu/%zu image=%dx%d content=%dx%d@%d,%d decode=%dx%d content=%dx%d@%d,%d retired=%zu retired_bytes=%zu heap_free=%zu heap_largest=%zu internal_free=%zu internal_largest=%zu psram_free=%zu psram_largest=%zu pending=%s",
           stage, this->url_.size(), bytes_read, content_length, this->download_buffer_.unread(),
           this->download_buffer_.size(), this->buffer_width_, this->buffer_height_, this->buffer_content_width_,
           this->buffer_content_height_, this->buffer_offset_x_, this->buffer_offset_y_, this->decode_buffer_width_,
           this->decode_buffer_height_, this->decode_content_width_, this->decode_content_height_,
           this->decode_offset_x_, this->decode_offset_y_, this->retired_buffers_.size(), retired_bytes, heap_free,
           heap_largest, internal_free, internal_largest, psram_free,
           psram_largest, this->update_pending_ ? "yes" : "no");
#else
  (void) stage;
#endif
}

void ArtworkImage::end_connection_() {
  this->cancel_s3_transfer_();
  this->cancel_p4_pipeline_();
  if (this->downloader_) {
    this->downloader_->end();
    this->downloader_ = nullptr;
  }
  this->decoder_.reset();
  this->gif_decoding_ = false;
  this->discard_decode_buffer_();
  this->download_buffer_.reset();
  // Staging memory belongs to the active service request only. Completed image
  // surfaces stay resident, but compressed transfer bytes are returned to PSRAM.
  this->download_buffer_.shrink_to(0);
}

void ArtworkImage::pause_animation_for_refresh_() {
#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
  if (!this->animation_) return;
  // The request shares the staging surface with playback. Preserve the source
  // and compositor, but restart an interrupted resize if this request fails.
  this->animation_->reset_render_target(this->animation_frame_ready_);
  this->animation_frame_ready_ = false;
  if (gif_playing == this) gif_playing = nullptr;
  this->discard_decode_buffer_();
#endif
}

void ArtworkImage::replace_animation_() {
  // Called only after a complete replacement has been promoted successfully.
  this->stop_animation_();
  this->retain_animation_();
}

int ArtworkImage::prepare_animation_slot_(bool replacing) {
#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
  const int slot = this->animation_fullscreen_ || this->p4_pipeline_priority_ == P4_PIPELINE_MODAL ? 1 : 0;
  auto *owner = gif_slots[slot];
  if (!owner || (replacing && owner == this)) return slot;
  const bool hidden_fullscreen = slot == 1 && this->animation_fullscreen_ &&
      this->animation_screen_active_ && this->animation_screen_active_() &&
      owner->animation_visible_ && !owner->animation_visible_();
  const bool inactive_card = slot == 0 && this->animation_screen_active_ &&
      this->animation_screen_active_() && owner->animation_screen_active_ && !owner->animation_screen_active_();
  if (hidden_fullscreen || inactive_card) {
    // Reclaim an eligible hidden owner before admission. Its displayed surface
    // remains intact, and its cache cannot unnecessarily block a takeover.
    owner->stop_animation_();
    if (slot == 0) owner->animation_reload_pending_ = true;
    return slot;
  }
#else
  (void) replacing;
#endif
  return -1;
}

void ArtworkImage::retain_animation_() {
#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
  if (!this->gif_decoding_ || !this->animation_visible_) return;
  auto *gif_decoder = static_cast<GifDecoder *>(this->decoder_.get());
  if (!gif_decoder || !gif_decoder->is_animated()) return;
  // One card keeps playback data on the dashboard. Reserve the second slot
  // for expanded images and the camera screensaver, preserving the card.
  const int slot = this->prepare_animation_slot_();
  if (slot < 0) {
    this->animation_reload_pending_ = true;
    ESP_LOGI(TAG, "GIF animation already retained for this view; keeping a still frame");
    return;
  }
  if (gif_decoder->retain_source(this->download_buffer_)) {
    this->decoder_.release();
    this->animation_.reset(gif_decoder);
    gif_slots[slot] = this;
    this->animation_frame_started_ms_ = millis();
    this->animation_frame_delay_ms_ = gif_decoder->delay_ms();
    this->animation_frame_pending_ = false;
    this->animation_frame_ready_ = false;
  }
#endif
}

bool ArtworkImage::animation_needs_reload() const {
#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
  if (!this->animation_reload_pending_ || this->animation_ || this->service_active_ ||
      this->animation_fullscreen_ || this->p4_pipeline_priority_ == P4_PIPELINE_MODAL ||
      !this->animation_visible_ || !this->animation_visible_()) return false;
  auto *owner = gif_slots[0];
  return !owner || (owner->animation_screen_active_ && !owner->animation_screen_active_());
#else
  return false;
#endif
}

void ArtworkImage::stop_animation_() {
  this->animation_reload_pending_ = false;
#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
  if (!this->animation_) return;
  if (gif_playing == this) gif_playing = nullptr;
  for (auto &slot : gif_slots) if (slot == this) slot = nullptr;
  this->animation_.reset();
  this->animation_frame_pending_ = false;
  this->animation_frame_ready_ = false;
  this->discard_decode_buffer_();
#endif
}

void ArtworkImage::suspend_animation_workspace_() {
#if defined(USE_ARTWORK_IMAGE_GIF_SUPPORT) && defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32S3)
  if (!this->animation_ || this->service_active_ || this->decoder_ || this->downloader_ ||
      this->p4_pipeline_pending_ || this->s3_transfer_pending_ ||
      !this->animation_->suspend_working_state(this->animation_frame_ready_)) return;
  this->animation_frame_pending_ = false;
  this->animation_frame_ready_ = false;
  this->discard_decode_buffer_();
  if (gif_playing == this) gif_playing = nullptr;
#endif
}

void ArtworkImage::suspend_hidden_animations_() {
#if defined(USE_ARTWORK_IMAGE_GIF_SUPPORT) && defined(USE_ESP_IDF) && defined(CONFIG_IDF_TARGET_ESP32S3)
  const bool selected = (this->animation_screen_active_ && this->animation_screen_active_()) ||
                        (this->animation_visible_ && this->animation_visible_());
  if (!selected && !this->animation_fullscreen_ && this->p4_pipeline_priority_ != P4_PIPELINE_MODAL) return;
  for (auto *owner : gif_slots) {
    if (owner && owner != this && owner->animation_visible_ && !owner->animation_visible_())
      owner->suspend_animation_workspace_();
  }
#endif
}

void ArtworkImage::loop_animation_() {
#ifdef USE_ARTWORK_IMAGE_GIF_SUPPORT
  if (!this->animation_) return;
  if (this->service_active_ || this->decoder_ || this->downloader_ ||
      this->p4_pipeline_pending_ || this->s3_transfer_pending_) {
    this->animation_->pause();
    return;
  }
  if (!this->animation_visible_ || !this->animation_visible_()) {
    this->animation_->pause();
    this->suspend_animation_workspace_();
    if (gif_playing == this) gif_playing = nullptr;
    this->animation_frame_started_ms_ = millis();
    return;
  }
  if (gif_playing && gif_playing != this) {
    if (gif_playing->animation_visible_ && gif_playing->animation_visible_()) {
      this->animation_->pause();
      return;
    }
    gif_playing = nullptr;
  }
  this->suspend_hidden_animations_();
  gif_playing = this;
  if (!this->animation_frame_ready_) {
    // Prepare the next frame during the displayed frame's delay. Keep its
    // complete staging surface until that delay expires, rather than adding
    // decoding time after every delay. The active surface remains untouched.
    this->animation_frame_pending_ = true;
    const auto result = this->animation_->advance();
    if (result == gif::Player::Result::MORE) return;
    if (result != gif::Player::Result::FRAME) {
      if (result == gif::Player::Result::ERROR) ESP_LOGW(TAG, "Invalid GIF frame; keeping the last completed image");
      this->stop_animation_();
      return;
    }
    this->animation_frame_ready_ = true;
  }
  const uint32_t now = millis();
  if (now - this->animation_frame_started_ms_ < this->animation_frame_delay_ms_) return;
  // The LVGL descriptor keeps its stable allocation. Publish only a complete
  // resized frame; playback never fires network/cache completion callbacks.
  if (!this->decode_buffer_ || this->get_decode_buffer_size_() != this->get_buffer_size_()) {
    this->stop_animation_();
    return;
  }
  memcpy(this->buffer_, this->decode_buffer_, this->get_buffer_size_());
  ESP_LOGD(TAG, "GIF frame published: interval=%lu ms delay=%lu ms",
           static_cast<unsigned long>(now - this->animation_frame_started_ms_),
           static_cast<unsigned long>(this->animation_frame_delay_ms_));
  this->invalidate_lvgl_cache_();
  this->animation_frame_pending_ = false;
  this->animation_frame_ready_ = false;
  this->animation_frame_delay_ms_ = this->animation_->delay_ms();
  this->animation_frame_started_ms_ = now;
  if (this->animation_redraw_) this->animation_redraw_();
#endif
}

bool ArtworkImage::validate_url_(const std::string &url) {
  if ((url.length() < 8) || !url.starts_with("http") || (url.find("://") == std::string::npos)) {
    ESP_LOGE(TAG, "URL is invalid and/or must be prefixed with 'http://' or 'https://'");
    return false;
  }
  return true;
}

}  // namespace artwork_image
}  // namespace esphome
