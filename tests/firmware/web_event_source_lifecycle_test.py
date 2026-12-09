"""Exercise production SSE delivery, backpressure and HTTP-server cleanup."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
header = (ROOT / "components/web_server_idf/web_server_idf.h").read_text()
source = (ROOT / "components/web_server_idf/web_server_idf.cpp").read_text()
classes = header.split("#ifdef USE_WEBSERVER\nclass AsyncEventSource;", 1)[1]
classes = "class AsyncEventSource;" + classes.split("#endif  // USE_WEBSERVER", 1)[0]
implementation = source.split("#ifdef USE_WEBSERVER\nAsyncEventSource::~", 1)[1]
implementation = "AsyncEventSource::~" + implementation.split("\n#endif\n\n#ifdef USE_WEBSERVER_OTA", 1)[0]

harness = r'''
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>
#define VERSION_CODE(major, minor, patch) (major * 10000 + minor * 100 + patch)
template<typename... T> void log_message(T &&...) {}
#define ESP_LOGD(...) log_message(__VA_ARGS__)
#define ESP_LOGW(...) log_message(__VA_ARGS__)
#define ESP_LOGV(...) log_message(__VA_ARGS__)
#define ESP_LOGE(...) log_message(__VA_ARGS__)
#define CRLF_STR "\r\n"
constexpr const char *TAG = "web_server_idf";
bool configuration_known = false;
uint32_t configuration_generation = 0;
bool read_configuration_generation(uint32_t *value) {
  *value = configuration_generation;
  return configuration_known;
}
bool (*espcontrol_native_configuration_generation)(uint32_t *) = read_configuration_generation;
using httpd_handle_t = void *;
constexpr int ESP_OK = 0, ESP_FAIL = -1;
constexpr int HTTP_GET = 1, HTTPD_SOCK_ERR_TIMEOUT = -3;
constexpr int HTTPD_SOCK_ERR_FAIL = -2, HTTPD_SOCK_ERR_INVALID = -1;
constexpr const char *HTTPD_200 = "200 OK";
constexpr size_t CRLF_LEN = 2;
struct httpd_req_t {
  httpd_handle_t handle = reinterpret_cast<void *>(1);
  void *sess_ctx = nullptr;
  void (*free_ctx)(void *) = nullptr;
  int fd = 17;
};
int httpd_resp_set_status(httpd_req_t *, const char *) { return ESP_OK; }
int httpd_resp_set_type(httpd_req_t *, const char *) { return ESP_OK; }
int httpd_resp_set_hdr(httpd_req_t *, const char *, const char *) { return ESP_OK; }
int httpd_resp_send_chunk(httpd_req_t *, const char *, size_t) { return ESP_OK; }
int httpd_req_to_sockfd(httpd_req_t *req) { return req->fd; }
template<typename T> void httpd_sess_set_send_override(httpd_handle_t, int, T) {}
int nonblocking_send(httpd_handle_t, int, const char *, size_t, int) { return 0; }
uint32_t now_ms = 100;
uint32_t millis() { return now_ms; }
int lru_updates = 0;
int httpd_sess_update_lru_counter(httpd_handle_t, int fd) {
  assert(fd == 17);
  ++lru_updates;
  return ESP_OK;
}
int send_result = 100000, sends = 0, queue_attempts = 0, queued_callbacks = 0;
bool queue_available = true;
int shutdowns = 0;
void *session_context = nullptr;
std::vector<std::pair<void (*)(void *), void *>> httpd_work;
constexpr int SHUT_RDWR = 2;
int shutdown(int fd, int how) { assert(fd == 17 && how == SHUT_RDWR); ++shutdowns; return 0; }
void *httpd_sess_get_ctx(httpd_handle_t, int fd) { assert(fd == 17); return session_context; }
void run_httpd_work() {
  auto pending = std::move(httpd_work);
  httpd_work.clear();
  for (auto &work : pending) work.first(work.second);
}
std::string received;
int httpd_socket_send(httpd_handle_t, int fd, const char *data, size_t size, int) {
  assert(fd == 17);
  ++sends;
  if (send_result <= 0) return send_result;
  const int count = std::min(size, static_cast<size_t>(send_result));
  received.append(data, count);
  return count;
}
int httpd_queue_work(httpd_handle_t, void (*callback)(void *), void *arg) {
  ++queue_attempts;
  if (!queue_available) return ESP_FAIL;
  ++queued_callbacks;
  httpd_work.emplace_back(callback, arg);
  // As in IDF, acceptance does not free sess_ctx synchronously.
  return ESP_OK;
}
namespace esphome {
namespace json {
template<typename... T> using SerializationBuffer = std::string;
struct JsonBuilder { std::string serialize() { return "{}"; } };
}
namespace web_server {
struct WebServer {
  bool include_internal_ = true;
  std::vector<std::function<void()>> pending;
  std::string get_config_json() { return "{}"; }
  void run_deferred() {
    auto callbacks = std::move(pending);
    for (auto &callback : callbacks) callback();
  }
  void enable_loop_soon_any_context() {}
};
struct ListEntitiesIterator {
  int advances = 0;
  bool done = true;
  template<typename T> ListEntitiesIterator(WebServer *, T *) {}
  void begin(bool) {}
  bool completed() const { return done; }
  std::function<void()> on_advance;
  void try_advance(int) {
    ++advances;
    if (on_advance) on_advance();
  }
};
}
struct Scheduler {
  void set_timeout(web_server::WebServer *ws, const char *name, uint32_t timeout,
                   std::function<void()> callback) {
    assert(name == nullptr && timeout == 0);  // Never cancel another pending client.
    ws->pending.push_back(std::move(callback));
  }
};
struct Application { Scheduler scheduler; } App;
namespace web_server_idf {
class AsyncWebServerRequest {
 public:
  static constexpr size_t URL_BUF_SIZE = 513;
  httpd_req_t *req;
  operator httpd_req_t *() const { return req; }
  int method() const { return HTTP_GET; }
  std::string url_to(std::span<char, URL_BUF_SIZE>) const { return "/events"; }
};
class AsyncWebHandler {
 public:
  virtual ~AsyncWebHandler() = default;
  virtual bool canHandle(AsyncWebServerRequest *) const { return false; }
  virtual void handleRequest(AsyncWebServerRequest *) {}
};
struct HttpHeader { const char *name; const char *value; };
struct DefaultHeaders {
  std::vector<HttpHeader> headers_;
  static DefaultHeaders &Instance() { static DefaultHeaders headers; return headers; }
};
''' + classes.replace(" protected:", " public:") + '\n' + implementation + r'''
}  // namespace web_server_idf
}  // namespace esphome
using namespace esphome::web_server_idf;
int generated = 0;
std::vector<void *> generated_sources;
void record_source(void *source) {
  ++generated;
  generated_sources.push_back(source);
}
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 10, 0)
void generate(esphome::web_server::WebServer *, void *source, esphome::json::JsonBuilder &) { record_source(source); }
#else
std::string generate(esphome::web_server::WebServer *, void *source) { record_source(source); return "{}"; }
#endif
struct Connection {
  esphome::web_server::WebServer ws;
  httpd_req_t raw;
  AsyncWebServerRequest request{&raw};
  AsyncEventSource events{"/events", &ws};
  explicit Connection(bool handoff = true) {
    now_ms = 100;
    lru_updates = 0;
    send_result = 100000;
    sends = queue_attempts = queued_callbacks = generated = shutdowns = 0;
    generated_sources.clear();
    assert(httpd_work.empty());
    queue_available = true;
    events.handleRequest(&request);
    session_context = raw.sess_ctx;
    assert(events.count() == 0);  // httpd must not mutate the main-loop vector.
    if (handoff) ws.run_deferred();
    received.clear();
  }
  AsyncEventSourceResponse *session() { return events.sessions_.front(); }
  void server_closed() {
    assert(raw.sess_ctx != nullptr && raw.free_ctx != nullptr);
    raw.free_ctx(raw.sess_ctx);
    raw.sess_ctx = nullptr;
    session_context = nullptr;
    run_httpd_work();
    assert(!events.loop());
  }
  ~Connection() { if (raw.sess_ctx != nullptr) server_closed(); }
};
void retained_until_server_close(Connection &c) {
  assert(c.events.count() == 1);
  assert(c.session()->fd_.load() == 17);
  assert(queued_callbacks == 1);
  const int previous_sends = sends;
  c.session()->entities_iterator_.done = false;
  c.session()->deferrable_send_state(&c, "state_detail_all", generate);
  assert(!c.session()->try_send_nodefer("new", 3, "state"));
  for (int i = 0; i < 10; ++i) assert(c.events.loop());
  assert(c.events.count() == 1 && queued_callbacks == 1);
  assert(sends == previous_sends && generated == 0);
  assert(c.session()->entities_iterator_.advances == 0);
  assert(shutdowns == 0);
  run_httpd_work();
  assert(shutdowns == 1);
  c.server_closed();
}
int main() {
  {
    Connection c;
    now_ms = 1000;
    c.events.loop();
    now_ms = 2000;
    c.events.loop();
    assert(httpd_work.size() == 1 && lru_updates == 0);  // One queued refresh at a time.
    run_httpd_work();
    assert(lru_updates == 1);
    queue_available = false;
    c.events.loop();
    queue_available = true;
    c.events.loop();
    assert(httpd_work.empty());  // No tight retries on a full queue.
    now_ms = 3000;
    c.events.loop();
    assert(httpd_work.size() == 1);
    session_context = &c;  // The descriptor now identifies another session.
    run_httpd_work();
    assert(lru_updates == 1);
  }
  {
    Connection c;
    send_result = HTTPD_SOCK_ERR_TIMEOUT;
    c.session()->try_send_nodefer("pending", 7, "state");
    now_ms = 1000;
    c.events.loop();
    assert(httpd_work.empty());  // Never promote stalled clients over readers.
    send_result = 100000;
    c.events.loop();
    assert(httpd_work.size() == 1);
    c.raw.free_ctx(c.raw.sess_ctx);
    c.raw.sess_ctx = nullptr;
    assert(c.events.loop() && c.events.count() == 1);
    run_httpd_work();
    assert(lru_updates == 0 && !c.events.loop());
  }
  {
    // ESPHome's iterator calls back through the shared event source. Each
    // listing must go only to its owner, even with concurrent page loads.
    Connection c;
    httpd_req_t second;
    AsyncWebServerRequest request{&second};
    c.events.handleRequest(&request);
    c.ws.run_deferred();
    auto *first = c.session();
    auto *other = c.events.sessions_.back();
    first->entities_iterator_.done = other->entities_iterator_.done = false;
    first->entities_iterator_.on_advance = [&] {
      c.events.deferrable_send_state(first, true, generate);
    };
    other->entities_iterator_.on_advance = [&] {
      c.events.deferrable_send_state(other, "state_detail_all", generate);
    };
    c.events.loop();
    assert((generated_sources == std::vector<void *>{first, first, first, first, other, other, other, other}));
    first->entities_iterator_.done = true;
    c.events.loop();
    assert(generated == 12 && generated_sources.back() == other);
    c.events.deferrable_send_state(&c, false, generate);
    assert(generated == 13);  // Only the first tab is ready for bare updates.
    other->entities_iterator_.done = true;
    c.events.deferrable_send_state(&c, "state", generate);
    assert(generated == 15);  // Live updates still reach both.
    second.free_ctx(second.sess_ctx);
    assert(c.events.loop() && c.events.count() == 1);
  }
  {
    Connection c;
    auto &iterator = c.session()->entities_iterator_;
    iterator.done = false;
    send_result = HTTPD_SOCK_ERR_TIMEOUT;
    assert(c.session()->try_send_nodefer("pending", 7, "state"));
    c.events.deferrable_send_state(&c, nullptr, generate);
    for (int i = 0; i < 10; ++i) c.events.loop();
    assert(iterator.advances == 0 && generated == 0);
    send_result = 100000;
    c.events.loop();
    assert(iterator.advances == 4);
    iterator.on_advance = [&] {
      send_result = HTTPD_SOCK_ERR_TIMEOUT;
      c.events.deferrable_send_state(&c, true, generate);
    };
    c.events.loop();
    assert(iterator.advances == 5 && generated == 1);
    assert(c.session()->deferred_queue_.empty());  // No listing backlog after a blocked send.
  }
  {
    Connection c;
    send_result = HTTPD_SOCK_ERR_TIMEOUT;
    assert(c.session()->try_send_nodefer("pending", 7, "state"));
    const int before = sends;
    int sources[64]{};
    for (int &source : sources) {
      c.events.deferrable_send_state(&source, false, generate);
      c.events.deferrable_send_state(&source, false, generate);
    }
    assert(generated == 0 && sends == before);
    for (int i = 0; i < 100; ++i) c.events.loop();
    assert(generated == 0 && sends == before + 100);
    send_result = 100000;
    c.events.loop();
    assert(generated == 4);
    // The first source changed again after being delivered. The last is
    // still queued and should be serialized only once, with its latest state.
    c.events.deferrable_send_state(&sources[0], false, generate);
    c.events.deferrable_send_state(&sources[63], false, generate);
    for (int i = 0; i < 16; ++i) c.events.loop();
    assert(generated_sources.size() == 65 && generated_sources.back() == &sources[0]);
    for (int i = 0; i < 64; ++i) assert(generated_sources[i] == &sources[i]);
    assert(c.session()->deferred_queue_.empty());
  }
  {
    // A partial write owns its bytes. Do not regenerate it or serialize the
    // next event until the previous chunk is fully on the wire.
    Connection c;
    send_result = 3;
    c.events.deferrable_send_state(&c, false, generate);
    c.events.deferrable_send_state(&c.ws, false, generate);
    c.events.loop();
    assert(generated == 1);
    for (int i = 0; i < 50; ++i) c.events.loop();
    assert(generated == 2 && c.session()->deferred_queue_.empty());
    const std::string chunk = "0000001a\r\nevent: state\r\ndata: {}\r\n\r\n\r\n";
    assert(received == chunk + chunk);
  }
  {
    Connection c;
    c.events.loop();
    assert(received.empty());  // No native configuration yet.
    configuration_known = true; configuration_generation = 7;
    c.events.loop();
    assert(received.find("event: panel-config\r\ndata: {\"generation\":7}") != std::string::npos);
    received.clear(); c.events.loop();
    assert(received.empty());  // Unchanged text and generation stay quiet.
    send_result = HTTPD_SOCK_ERR_TIMEOUT;
    c.session()->try_send_nodefer("busy", 4, "state");
    configuration_generation = 8; c.events.loop();
    assert(c.session()->configuration_generation_ == 7);
    configuration_generation = 9; c.events.loop();
    send_result = 100000; c.events.loop();
    assert(received.find("{\"generation\":9}") != std::string::npos);
    assert(received.find("{\"generation\":8}") == std::string::npos);
    assert(c.session()->configuration_generation_ == 9);
    // A busy catch-up queue must not starve a newer configuration.
    send_result = HTTPD_SOCK_ERR_TIMEOUT;
    c.session()->try_send_nodefer("busy", 4, "state");
    int sources[8]{};
    for (int &source : sources) c.events.deferrable_send_state(&source, false, generate);
    configuration_generation = 10;
    send_result = 100000;
    c.events.loop();
    assert(generated == 4 && !c.session()->deferred_queue_.empty());
    assert(received.find("{\"generation\":10}") != std::string::npos);
    configuration_known = false;
  }
  {
    Connection c;
    send_result = HTTPD_SOCK_ERR_FAIL;
    c.session()->try_send_nodefer("broken", 6, "state");
    c.raw.free_ctx(c.raw.sess_ctx);
    c.raw.sess_ctx = nullptr;
    assert(c.events.loop() && c.events.count() == 1);  // Queued callback still owns the response.
    httpd_req_t replacement;
    AsyncWebServerRequest request{&replacement};
    send_result = 100000;
    c.events.handleRequest(&request);
    session_context = replacement.sess_ctx;
    c.ws.run_deferred();
    run_httpd_work();
    assert(shutdowns == 0 && c.events.loop() && c.events.count() == 1);
    replacement.free_ctx(replacement.sess_ctx);
    session_context = nullptr;
    assert(!c.events.loop());
  }
  {
    Connection c;
    send_result = HTTPD_SOCK_ERR_FAIL;
    c.session()->try_send_nodefer("broken", 6, "state");
    session_context = &c;  // Reused fd with a different session identity.
    run_httpd_work();
    assert(shutdowns == 0);
  }
  {
    Connection c(false);
    httpd_req_t second;
    AsyncWebServerRequest request{&second};
    c.events.handleRequest(&request);
    assert(c.events.count() == 0 && c.ws.pending.size() == 2);
    c.ws.run_deferred();
    assert(c.events.count() == 2);
    c.raw.free_ctx(c.raw.sess_ctx);
    c.raw.sess_ctx = nullptr;
    assert(c.events.loop() && c.events.count() == 1);
    second.free_ctx(second.sess_ctx);
    assert(!c.events.loop());
  }
  {
    Connection c(false);
    int connected = 0;
    c.events.onConnect([&](AsyncEventSourceClient *) { ++connected; });
    c.ws.run_deferred();
    assert(connected == 1 && c.events.count() == 1);
  }
  {
    Connection c(false);
    int connected = 0;
    c.events.onConnect([&](AsyncEventSourceClient *) { ++connected; });
    c.raw.free_ctx(c.raw.sess_ctx);  // Disconnect before main-loop handoff.
    c.raw.sess_ctx = nullptr;
    c.ws.run_deferred();
    assert(connected == 0 && !c.events.loop());
  }
  {
    Connection c;
    send_result = HTTPD_SOCK_ERR_TIMEOUT;
    assert(c.session()->try_send_nodefer("stalled", 7, "state"));
    // This path used to zero fd_ and delete the object while raw.sess_ctx
    // still pointed to it; the HTTP server would later call free_ctx on it.
    for (int i = 0; i < 2600; ++i) assert(c.events.loop());
    retained_until_server_close(c);
  }
  for (int failure : {HTTPD_SOCK_ERR_FAIL, HTTPD_SOCK_ERR_INVALID, 0}) {
    Connection c;
    send_result = failure;
    c.session()->try_send_nodefer("broken", 6, "state");
    // Fatal sends used to leave the socket open indefinitely.
    retained_until_server_close(c);
  }
  {
    Connection c;
    send_result = HTTPD_SOCK_ERR_FAIL;
    c.session()->deferrable_send_state(&c, "state_detail_all", generate);
    assert(c.session()->deferred_queue_.empty());
    generated = 0;
    retained_until_server_close(c);
  }
  {
    Connection c;
    queue_available = false;
    send_result = HTTPD_SOCK_ERR_FAIL;
    c.session()->try_send_nodefer("retry", 5, "state");
    assert(queue_attempts == 1 && queued_callbacks == 0);
    const int previous_sends = sends;
    for (int i = 0; i < 3; ++i) assert(c.events.loop());
    assert(queue_attempts == 4 && sends == previous_sends);
    queue_available = true;
    assert(c.events.loop());
    retained_until_server_close(c);
  }
  {
    Connection c;
    send_result = 3;
    assert(c.session()->try_send_nodefer("one\ntwo", 7, "state"));
    for (int i = 0; i < 100; ++i) c.events.loop();
    assert(received == "00000026\r\nevent: state\r\ndata: one\r\ndata: two\r\n\r\n\r\n");
    assert(queued_callbacks == 0);
  }
  {
    Connection c;
    send_result = HTTPD_SOCK_ERR_TIMEOUT;
    c.session()->try_send_nodefer("pending", 7, "state");
    c.session()->deferrable_send_state(&c, "state_detail_all", generate);
    assert(c.session()->deferred_queue_.size() == 1);
    send_result = HTTPD_SOCK_ERR_FAIL;
    // The loop retries the pending chunk before touching the queued source.
    c.events.loop();
    assert(generated == 0);
    retained_until_server_close(c);
  }
  {
    Connection c;
    send_result = HTTPD_SOCK_ERR_TIMEOUT;
    assert(c.session()->try_send_nodefer("recover", 7, "state"));
    for (int i = 0; i < 100; ++i) c.events.loop();
    send_result = 100000;
    c.events.loop();
    assert(c.session()->consecutive_send_failures_ == 0);
    assert(c.session()->event_buffer_.empty() && queued_callbacks == 0);
    assert(c.session()->try_send_nodefer("next", 4, "state"));
  }
  {
    Connection c;
    send_result = HTTPD_SOCK_ERR_TIMEOUT;
    c.session()->try_send_nodefer("pending", 7, "state");
    c.session()->deferrable_send_state(&c, "state_detail_all", generate);
    assert(c.session()->deferred_queue_.size() == 1);
    generated = 0;
    const int previous_sends = sends;
    c.raw.free_ctx(c.raw.sess_ctx);  // Browser disconnects with data pending.
    c.raw.sess_ctx = nullptr;
    assert(!c.events.loop());
    assert(sends == previous_sends && queued_callbacks == 0 && generated == 0);
  }
}
'''
with tempfile.TemporaryDirectory(prefix="web-event-source-") as tmp:
    cpp = Path(tmp) / "test.cpp"
    cpp.write_text(harness)
    for version in (20260901, 20261000):
        binary = Path(tmp) / str(version)
        command = shlex.split(os.environ.get("CXX", "c++"))
        command += ["-std=c++20", "-Wall", "-Wextra", "-Werror", "-fsanitize=address",
                    "-fno-omit-frame-pointer", f"-DESPHOME_VERSION_CODE={version}"]
        subprocess.run(command + [str(cpp), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
print("Web event-source lifecycle tests passed (ESPHome 2026.9 and 2026.10).")
