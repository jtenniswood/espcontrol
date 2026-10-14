#pragma once
#ifdef USE_ESP32

#include "esphome/core/defines.h"
#include "esphome/core/helpers.h"
#include "esphome/core/string_ref.h"
#include "esphome/core/version.h"
#include "request_body_context.h"
#include <esp_http_server.h>

#include <array>
#include <atomic>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 12, 0)
#include "esphome/components/web_server_base/stream_head.h"
struct iovec;
#elif defined(USE_WEBSERVER)
#include "esphome/components/json/json_util.h"
#include "esphome/components/web_server/list_entities.h"
#endif

namespace esphome {
#ifdef USE_WEBSERVER
namespace web_server {
class WebServer;
};  // namespace web_server
#endif
namespace web_server_idf {

class AsyncWebParameter {
 public:
  AsyncWebParameter(std::string name, std::string value) : name_(std::move(name)), value_(std::move(value)) {}
  const std::string &name() const { return this->name_; }
  const std::string &value() const { return this->value_; }

 protected:
  std::string name_;
  std::string value_;
};

class AsyncWebServerRequest;

class AsyncWebServerResponse {
 public:
  AsyncWebServerResponse(const AsyncWebServerRequest *req) : req_(req) {}
  virtual ~AsyncWebServerResponse() {}

  // NOLINTNEXTLINE(readability-identifier-naming)
  void addHeader(const char *name, const char *value);

  virtual const char *get_content_data() const = 0;
  virtual size_t get_content_size() const = 0;

 protected:
  const AsyncWebServerRequest *req_;
};

class AsyncWebServerResponseEmpty : public AsyncWebServerResponse {
 public:
  AsyncWebServerResponseEmpty(const AsyncWebServerRequest *req) : AsyncWebServerResponse(req) {}

  const char *get_content_data() const override { return nullptr; };
  size_t get_content_size() const override { return 0; };
};

class AsyncWebServerResponseContent : public AsyncWebServerResponse {
 public:
  AsyncWebServerResponseContent(const AsyncWebServerRequest *req, std::string content)
      : AsyncWebServerResponse(req), content_(std::move(content)) {}

  const char *get_content_data() const override { return this->content_.c_str(); };
  size_t get_content_size() const override { return this->content_.size(); };

 protected:
  std::string content_;
};

class AsyncResponseStream : public AsyncWebServerResponse {
 public:
  AsyncResponseStream(const AsyncWebServerRequest *req) : AsyncWebServerResponse(req) {}

  const char *get_content_data() const override { return this->content_.c_str(); };
  size_t get_content_size() const override { return this->content_.size(); };

  void print(const char *str) { this->content_.append(str); }
  void print(const std::string &str) { this->content_.append(str); }
  void print(float value);
  void printf(const char *fmt, ...) __attribute__((format(printf, 2, 3)));
  void write(uint8_t c) { this->content_.push_back(static_cast<char>(c)); }

 protected:
  std::string content_;
};

class AsyncWebServerResponseProgmem : public AsyncWebServerResponse {
 public:
  AsyncWebServerResponseProgmem(const AsyncWebServerRequest *req, const uint8_t *data, const size_t size)
      : AsyncWebServerResponse(req), data_(data), size_(size) {}

  const char *get_content_data() const override { return reinterpret_cast<const char *>(this->data_); };
  size_t get_content_size() const override { return this->size_; };

 protected:
  const uint8_t *data_;
  size_t size_;
};

class AsyncWebServerRequest {
  friend class AsyncWebServer;

 public:
  ~AsyncWebServerRequest();

  RequestBodyContext *body_context() const { return body_context_.get(); }
  void set_body_context(std::unique_ptr<RequestBodyContext> context) {
    body_context_ = std::move(context);
  }

  http_method method() const { return static_cast<http_method>(this->req_->method); }
  static constexpr size_t URL_BUF_SIZE = CONFIG_HTTPD_MAX_URI_LEN + 1;  ///< Buffer size for url_to()
  /// Write URL (without query string) to buffer, returns StringRef pointing to buffer.
  /// URL is decoded (e.g., %20 -> space).
  StringRef url_to(std::span<char, URL_BUF_SIZE> buffer) const;
  // Remove before 2026.9.0
  ESPDEPRECATED("Use url_to() instead. Removed in 2026.9.0", "2026.3.0")
  std::string url() const {
    char buffer[URL_BUF_SIZE];
    return std::string(this->url_to(buffer));
  }
  // NOLINTNEXTLINE(readability-identifier-naming)
  size_t contentLength() const { return this->req_->content_len; }

#ifdef USE_WEBSERVER_AUTH
  bool authenticate(const char *username, const char *password) const;
  // NOLINTNEXTLINE(readability-identifier-naming)
  void requestAuthentication() const;
#endif

  void redirect(const std::string &url);

  inline void ESPHOME_ALWAYS_INLINE send(AsyncWebServerResponse *response) {
    httpd_resp_send(*this, response->get_content_data(), response->get_content_size());
  }
  inline void ESPHOME_ALWAYS_INLINE send(int code, const char *content_type = nullptr, const char *content = nullptr) {
    this->init_response_(nullptr, code, content_type);
    if (content) {
      httpd_resp_send(*this, content, HTTPD_RESP_USE_STRLEN);
    } else {
      httpd_resp_send(*this, nullptr, 0);
    }
  }
  // NOLINTNEXTLINE(readability-identifier-naming)
  AsyncWebServerResponse *beginResponse(int code, const char *content_type) {
    auto *res = new AsyncWebServerResponseEmpty(this);  // NOLINT(cppcoreguidelines-owning-memory)
    this->init_response_(res, code, content_type);
    return res;
  }
  // NOLINTNEXTLINE(readability-identifier-naming)
  AsyncWebServerResponse *beginResponse(int code, const char *content_type, const std::string &content) {
    auto *res = new AsyncWebServerResponseContent(this, content);  // NOLINT(cppcoreguidelines-owning-memory)
    this->init_response_(res, code, content_type);
    return res;
  }
  // NOLINTNEXTLINE(readability-identifier-naming)
  AsyncWebServerResponse *beginResponse(int code, const char *content_type, const uint8_t *data, size_t data_size);
  // NOLINTNEXTLINE(readability-identifier-naming)
  AsyncResponseStream *beginResponseStream(const char *content_type) {
    auto *res = new AsyncResponseStream(this);  // NOLINT(cppcoreguidelines-owning-memory)
    this->init_response_(res, 200, content_type);
    return res;
  }

  // NOLINTNEXTLINE(readability-identifier-naming)
  bool hasParam(const char *name) { return this->getParam(name) != nullptr; }
  // NOLINTNEXTLINE(readability-identifier-naming)
  bool hasParam(const std::string &name) { return this->getParam(name.c_str()) != nullptr; }
  // NOLINTNEXTLINE(readability-identifier-naming)
  AsyncWebParameter *getParam(const char *name);
  // NOLINTNEXTLINE(readability-identifier-naming)
  AsyncWebParameter *getParam(const std::string &name) { return this->getParam(name.c_str()); }

  // NOLINTNEXTLINE(readability-identifier-naming)
  bool hasArg(const char *name);
  std::string arg(const char *name);
  std::string arg(const std::string &name) { return this->arg(name.c_str()); }

#ifdef USE_WEBSERVER_OTA
  /// Run cleanup when this request ends, including interrupted uploads.
  void onDisconnect(std::function<void()> callback) { this->on_disconnect_ = std::move(callback); }
#endif

  operator httpd_req_t *() const { return this->req_; }
  optional<std::string> get_header(const char *name) const;
  /// Return the header length, 0 if absent, or SIZE_MAX if it does not fit.
  size_t get_header_to(const char *name, std::span<char> buf) const;
  // NOLINTNEXTLINE(readability-identifier-naming)
  bool hasHeader(const char *name) const;

 protected:
  std::unique_ptr<RequestBodyContext> body_context_;
  httpd_req_t *req_;
  AsyncWebServerResponse *rsp_{};
  // Use vector instead of map/unordered_map: most requests have 0-3 params, so linear search
  // is faster than tree/hash overhead. AsyncWebParameter stores both name and value to avoid
  // duplicate storage. Only successful lookups are cached to prevent cache pollution when
  // handlers check for optional parameters that don't exist.
  optional<std::string> find_query_value_(const char *name) const;
  std::vector<AsyncWebParameter *> params_;
  std::string post_query_;
#ifdef USE_WEBSERVER_OTA
  std::function<void()> on_disconnect_;
#endif
#ifdef USE_WEBSERVER_AUTH_DIGEST
  mutable bool digest_nonce_stale_{false};
  // A raw-body handler may authenticate once before receiving the body and
  // again before applying it. Remember only the replay-ledger acceptance for
  // this request; authenticate() still verifies the complete Digest response
  // on every call.
  mutable bool digest_nonce_accepted_for_request_{false};
#endif
  AsyncWebServerRequest(httpd_req_t *req) : req_(req) {}
  AsyncWebServerRequest(httpd_req_t *req, std::string post_query) : req_(req), post_query_(std::move(post_query)) {}
  void init_response_(AsyncWebServerResponse *rsp, int code, const char *content_type,
                      const char *etag = nullptr);
};

class AsyncWebHandler;

class AsyncWebServer;
inline AsyncWebServer *&global_async_web_server() {
  static AsyncWebServer *ptr = nullptr;
  return ptr;
}

class AsyncWebServer {
 public:
  AsyncWebServer(uint16_t port) : port_(port){};
  ~AsyncWebServer() { this->end(); }

  // NOLINTNEXTLINE(readability-identifier-naming)
  void onNotFound(std::function<void(AsyncWebServerRequest *request)> &&fn) { on_not_found_ = std::move(fn); }

  void begin();
  void end();

  // NOLINTNEXTLINE(readability-identifier-naming)
  AsyncWebHandler &addHandler(AsyncWebHandler *handler) {
    this->handlers_.push_back(handler);
    return *handler;
  }

  httpd_handle_t get_server() { return this->server_; }
  uint16_t get_port() const { return this->port_; }

 protected:
  uint16_t port_{};
  httpd_handle_t server_{};
  static esp_err_t request_handler(httpd_req_t *r);
  static esp_err_t request_post_handler(httpd_req_t *r);
  esp_err_t request_handler_(AsyncWebServerRequest *request) const;
  esp_err_t handle_raw_body_(httpd_req_t *r, const char *content_type);
  static void safe_close_with_shutdown(httpd_handle_t hd, int sockfd);
#ifdef USE_WEBSERVER_OTA
  esp_err_t handle_multipart_upload_(httpd_req_t *r, const char *content_type);
#endif
  std::vector<AsyncWebHandler *> handlers_;
  std::function<void(AsyncWebServerRequest *request)> on_not_found_{};
};

class AsyncWebHandler {
 public:
  virtual ~AsyncWebHandler() {}
  // NOLINTNEXTLINE(readability-identifier-naming)
  virtual bool canHandle(AsyncWebServerRequest *request) const { return false; }
  // NOLINTNEXTLINE(readability-identifier-naming)
  virtual void handleRequest(AsyncWebServerRequest *request) {}
  // Opt-in streaming endpoint. Return true after consuming/responding to the
  // raw request; false retains normal form and bounded-body dispatch.
  virtual bool handleRawRequest(AsyncWebServerRequest *request) { return false; }
  // NOLINTNEXTLINE(readability-identifier-naming)
  virtual void handleUpload(AsyncWebServerRequest *request, const std::string &filename, size_t index, uint8_t *data,
                            size_t len, bool final) {}
  virtual void handleUploadAbort(AsyncWebServerRequest *request) {}
  // NOLINTNEXTLINE(readability-identifier-naming)
  virtual void handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {}
  virtual size_t maximumBodySize() const { return SIZE_MAX; }
  virtual bool canReceiveBody(AsyncWebServerRequest *request) { return true; }
  // NOLINTNEXTLINE(readability-identifier-naming)
  virtual bool isRequestHandlerTrivial() const { return true; }
#ifdef USE_WEBSERVER_AUTH
  // ESPHome's AuthMiddlewareHandler overrides this virtual hook, allowing
  // shortcut routes to reuse the configured Basic credentials.
  virtual bool check_auth(AsyncWebServerRequest * /*request*/) { return true; }
#endif
};

#if defined(USE_WEBSERVER) && ESPHOME_VERSION_CODE < VERSION_CODE(2026, 12, 0)
class AsyncEventSource;
class AsyncEventSourceResponse;

#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 10, 0)
using message_generator_t = void(esphome::web_server::WebServer *, void *, json::JsonBuilder &);
#else
using message_generator_t = json::SerializationBuffer<>(esphome::web_server::WebServer *, void *);
#endif

/*
  This class holds a pointer to the source component that wants to publish a state event, and a pointer to a function
  that will lazily generate that event.  The two pointers allow dedup in the deferred queue if multiple publishes for
  the same component are backed up, and take up only two pointers of memory.  The entry in the deferred queue (a
  std::vector) is the DeferredEvent instance itself (not a pointer to one elsewhere in heap) so still only two pointers
  per entry (and no heap fragmentation).  Even 100 backed up events (you'd have to have at least 100 sensors publishing
  because of dedup) would take up only 0.8 kB.
*/
struct DeferredEvent {
  friend class AsyncEventSourceResponse;

 protected:
  void *source_;
  message_generator_t *message_generator_;

 public:
  DeferredEvent(void *source, message_generator_t *message_generator)
      : source_(source), message_generator_(message_generator) {}
  bool operator==(const DeferredEvent &test) const {
    return (source_ == test.source_ && message_generator_ == test.message_generator_);
  }
};
static_assert(sizeof(DeferredEvent) == sizeof(void *) + sizeof(message_generator_t *),
              "DeferredEvent should have no padding");

class AsyncEventSourceResponse {
  friend class AsyncEventSource;

 public:
  bool try_send_nodefer(const char *message, size_t message_len, const char *event = nullptr, uint32_t id = 0,
                        uint32_t reconnect = 0);
  void deferrable_send_state(void *source, const char *event_type, message_generator_t *message_generator);
  void loop();

 protected:
  AsyncEventSourceResponse(const AsyncWebServerRequest *request, esphome::web_server_idf::AsyncEventSource *server,
                           esphome::web_server::WebServer *ws);

  void deq_push_back_with_dedup_(void *source, message_generator_t *message_generator);
  json::SerializationBuffer<> generate_state_json_(void *source, message_generator_t *message_generator);
  void process_deferred_queue_();
  bool ready_to_send_() const { return fd_.load() != 0 && !close_requested_ && event_buffer_.empty(); }
  void process_buffer_();
  void refresh_lru_();
  static void refresh_lru_callback_(void *arg);
  void close_();
  static void close_callback_(void *arg);

  static void destroy(void *p);
  AsyncEventSource *server_;
  httpd_handle_t hd_{};
  std::atomic<int> fd_{};
  std::vector<DeferredEvent> deferred_queue_;
  size_t deferred_head_{0};
  // Bound listing and catch-up work per connection so the display can keep rendering.
  static constexpr size_t MAX_STATES_PER_LOOP = 4;
  esphome::web_server::WebServer *web_server_;
  esphome::web_server::ListEntitiesIterator entities_iterator_;
  std::string event_buffer_{""};
  size_t event_bytes_sent_{0};
  uint16_t consecutive_send_failures_{0};
  uint32_t configuration_generation_{0};
  bool configuration_generation_sent_{false};
  bool close_requested_{false};
  bool close_queued_{false};
  std::atomic<bool> close_work_pending_{false};
  std::atomic<bool> lru_work_pending_{false};
  uint32_t last_lru_refresh_ms_{0};
  static constexpr uint32_t LRU_REFRESH_INTERVAL_MS = 1000;
  static constexpr uint16_t MAX_CONSECUTIVE_SEND_FAILURES = 2500;  // ~20 seconds at 125Hz loop rate
};

using AsyncEventSourceClient = AsyncEventSourceResponse;

class AsyncEventSource : public AsyncWebHandler {
  friend class AsyncEventSourceResponse;
  using connect_handler_t = std::function<void(AsyncEventSourceClient *)>;

 public:
  AsyncEventSource(std::string url, esphome::web_server::WebServer *ws) : url_(std::move(url)), web_server_(ws) {}
  ~AsyncEventSource() override;

  // NOLINTNEXTLINE(readability-identifier-naming)
  bool canHandle(AsyncWebServerRequest *request) const override {
    if (request->method() != HTTP_GET)
      return false;
    char url_buf[AsyncWebServerRequest::URL_BUF_SIZE];
    return request->url_to(url_buf) == this->url_;
  }
  // NOLINTNEXTLINE(readability-identifier-naming)
  void handleRequest(AsyncWebServerRequest *request) override;
  // NOLINTNEXTLINE(readability-identifier-naming)
  void onConnect(connect_handler_t &&cb) { this->on_connect_ = std::move(cb); }

  void try_send_nodefer(const char *message, size_t message_len, const char *event = nullptr, uint32_t id = 0,
                        uint32_t reconnect = 0);
  void deferrable_send_state(void *source, const char *event_type, message_generator_t *message_generator);
  // ESPHome 2026.11 passes a detail flag instead of an event name.
  void deferrable_send_state(void *source, bool detail_all, message_generator_t *message_generator) {
    this->deferrable_send_state(source, detail_all ? "state_detail_all" : "state", message_generator);
  }
  /// Returns true if there are sessions remaining (including pending cleanup).
  bool loop();
  bool empty() { return this->count() == 0; }

  size_t count() const { return this->sessions_.size(); }

 protected:
  std::string url_;
  // Use vector instead of set: SSE sessions are typically 1-5 connections (browsers, dashboards).
  // Linear search is faster than red-black tree overhead for this small dataset.
  // Only operations needed: add session, remove session, iterate sessions - no need for sorted order.
  std::vector<AsyncEventSourceResponse *> sessions_;
  // ListEntitiesIterator calls back through the shared source synchronously.
  // Only its owning session needs those details. Live changes still go to all sessions.
  AsyncEventSourceResponse *listing_session_{nullptr};
  connect_handler_t on_connect_{};
  esphome::web_server::WebServer *web_server_;
};
#endif  // USE_WEBSERVER

#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 12, 0)
using web_server_base::HttpHeader;
using web_server_base::StallClock;

/// A response that keeps its connection open and is written from the main loop, such as an event stream or
/// an audio stream. Use it directly or derive from it. Call loop() and delete the object only through the type
/// it was created as: subclasses hide loop() instead of overriding it, and the destructor is not virtual.
///
/// Lifecycle:
///  1. Httpd task, inside handleRequest(): create it and call begin(), then hand the pointer to the main loop.
///  2. Main loop: once is_attached() is true, write() may go through. Call loop() on every pass.
///  3. Main loop: delete it once safe_to_delete() is true. httpd owns the socket throughout.
class AsyncStreamResponse {
 public:
  /// Httpd task, once. Sends the status line (for example HTTPD_200), Content-Type, headers, the default headers
  /// and body (a C string or null, sent as is), then makes this object the session context. A chunked response
  /// passes {"Transfer-Encoding", "chunked"} as its first header and frames each chunk itself. On an HTTPS server
  /// it answers 501 instead and the stream never attaches.
  void begin(AsyncWebServerRequest *request, const char *status, const char *content_type,
             std::span<const HttpHeader> headers, const char *body = nullptr);

  /// Main loop. Non-blocking gather write. Returns the bytes accepted, which may be fewer than offered: the caller
  /// keeps the rest and continues from there. 0 means the socket is full or not ours yet; -1 means the stream failed
  /// and is closing. Refused writes for SEND_STALL_TIMEOUT_MS in a row also close it.
  ssize_t write(struct iovec *iov, int iovcnt);
  ssize_t write(const void *data, size_t len);
  /// Main loop. Shuts the connection down through httpd; safe to call more than once.
  void close();
  /// Main loop, every pass. Keeps the session fresh in httpd's LRU and retries a pending close.
  void loop();
  /// Httpd task, from the server's close_fn: no write() reaches the socket after this returns.
  static void socket_closing(httpd_handle_t hd, int fd);

  /// httpd holds this response as the session context; begin() has sent the whole head by then.
  bool is_attached() const { return this->owns_session_(this->fd_.load()); }
  /// The client is still connected; httpd has not freed the session.
  bool is_connected() const { return this->fd_.load() != 0; }
  bool is_closing() const { return this->loop_flags_.close_requested; }
  /// The socket fd, for log lines only
  int log_id() const { return this->fd_.load(); }
  /// The session is gone and no queued httpd work still references this object.
  bool safe_to_delete() const {
    return this->fd_.load() == 0 && !this->close_work_queued_.load(std::memory_order_acquire) &&
           !this->lru_work_queued_.load(std::memory_order_acquire);
  }

  static constexpr uint32_t SEND_STALL_TIMEOUT_MS = 20000;

 protected:
  void process_close_();
  static void close_session_work(void *arg);
  void refresh_lru_();
  static void refresh_lru_work(void *arg);
  // httpd closes the socket before it clears the session, so this can still match a closed fd; write() also checks
  // socket_closed_
  bool owns_session_(int fd) const { return fd != 0 && httpd_sess_get_ctx(this->hd_, fd) == this; }
  static void destroy(void *p);
  // Starts the stall clock; once it has run SEND_STALL_TIMEOUT_MS, logs reason and closes. True when it closed.
  bool stall_or_close_(const LogString *reason);

#ifdef USE_WEBSERVER
  bool panel_events_{false};
  bool configuration_generation_sent_{false};
  uint32_t configuration_generation_{0};
#endif
  httpd_handle_t hd_{};
  std::atomic<int> fd_{};
  // Runs while sends make no progress; a running clock keeps its start time
  StallClock stall_;
  uint32_t next_close_attempt_ms_{0};
  uint32_t last_lru_refresh_ms_{0};
  // Set on the main loop before queueing close work, cleared by the HTTPD-task callback when done.
  std::atomic<bool> close_work_queued_{false};
  std::atomic<bool> lru_work_queued_{false};
  // Guarded by the stream send mutex
  bool socket_closed_{false};
  // Main-loop only; the HTTPD task never reads or writes these flags.
  // One byte, so the stream's flags share a word on 32-bit targets
  struct LoopFlags {
    uint8_t close_requested : 1;
    uint8_t close_retry_warning_logged : 1;
    uint8_t reserved : 6;
  } loop_flags_{};

  static constexpr uint32_t CLOSE_RETRY_INTERVAL_MS = 250;
  static constexpr uint32_t CLOSE_CONFIRM_INTERVAL_MS = 1000;
  static constexpr uint32_t LRU_REFRESH_INTERVAL_MS = 1000;
};

#else
struct HttpHeader {
  const char *name;
  const char *value;
};

#endif

class DefaultHeaders {
  friend class AsyncWebServerRequest;
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 12, 0)
  friend class AsyncStreamResponse;
#elif defined(USE_WEBSERVER)
  friend class AsyncEventSourceResponse;
#endif

 public:
  // NOLINTNEXTLINE(readability-identifier-naming)
  void addHeader(const char *name, const char *value) { this->headers_.push_back({name, value}); }

  // NOLINTNEXTLINE(readability-identifier-naming)
  static DefaultHeaders &Instance();

 protected:
  // Stack-allocated, no reallocation machinery. Count defined in web_server_base where headers are added.
  StaticVector<HttpHeader, WEB_SERVER_DEFAULT_HEADERS_COUNT> headers_;
};

}  // namespace web_server_idf
}  // namespace esphome

using namespace esphome::web_server_idf;  // NOLINT(google-global-names-in-headers)

#endif  // !defined(USE_ESP32)
