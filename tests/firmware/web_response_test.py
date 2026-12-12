"""Run the production response builder with an in-memory ESP-IDF request."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

SERVER = Path(__file__).resolve().parents[2] / "components/web_server_idf"
header = (SERVER / "web_server_idf.h").read_text()
source = (SERVER / "web_server_idf.cpp").read_text()


def section(text, start, end):
    offset = text.index(start)
    return text[offset:text.index(end, offset)]


harness = r'''
#include <cassert>
#include <cfloat>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>
#define ESPDEPRECATED(...)
#define ESPHOME_ALWAYS_INLINE
#define CONFIG_HTTPD_MAX_URI_LEN 512
#define HTTPD_RESP_USE_STRLEN -1
#define HTTPD_200 "200 OK"
#define HTTPD_404 "404 Not Found"
#define HTTPD_409 "409 Conflict"
#define HTTPD_500 "500 Internal Server Error"
#define ESP_OK 0
#define HTTP_GET 1
#define HTTP_POST 2
#define ESPCONTROL_EDITOR_ETAG "W/\"abc123\""
constexpr uint8_t ESPHOME_WEBSERVER_JS_INCLUDE[] = {1, 2, 3};
using std::optional;
using StringRef = std::string_view;
using http_method = int;
struct RequestBodyContext {};
struct httpd_req_t {
  int method = HTTP_GET;
  size_t content_len = 0;
  std::string validator, status, body;
  std::map<std::string, std::string> headers;
};
void httpd_resp_set_status(httpd_req_t *r, const char *status) { r->status = status; }
void httpd_resp_set_type(httpd_req_t *, const char *) {}
void httpd_resp_set_hdr(httpd_req_t *r, const char *key, const char *value) { r->headers[key] = value; }
void httpd_resp_send(httpd_req_t *r, const char *data, int length) {
  // Match ESP-IDF httpd_resp_send, including its headers-only null buffer.
  r->content_len = length == -1 ? strlen(data) : length;
  if (data) r->body.assign(data, r->content_len);
}
size_t httpd_req_get_hdr_value_len(httpd_req_t *r, const char *name) {
  assert(!strcmp(name, "If-None-Match"));
  return r->validator.size();
}
int httpd_req_get_hdr_value_str(httpd_req_t *r, const char *, char *buf, size_t size) {
  assert(size > r->validator.size());
  strcpy(buf, r->validator.c_str());
  return ESP_OK;
}
struct DefaultHeaders {
  struct Header { const char *name, *value; };
  std::vector<Header> headers_{{"X-Default", "yes"}};
  static DefaultHeaders &Instance() { static DefaultHeaders headers; return headers; }
};
''' + section(header, "class AsyncWebParameter {", "class AsyncWebHandler;").replace(" protected:", " public:") + (
    section(source, "void apply_no_cache_headers(", "// Non-blocking send")
    + section(source, "AsyncWebServerRequest::~", "bool AsyncWebServerRequest::hasHeader")
    + section(source, "size_t AsyncWebServerRequest::get_header_to(", "StringRef AsyncWebServerRequest::url_to(")
    + section(source, "AsyncWebServerResponse *AsyncWebServerRequest::beginResponse(", "#ifdef USE_WEBSERVER_AUTH")
    + section(source, "void AsyncWebServerResponse::addHeader(", "void AsyncResponseStream::printf(")
    + section(source, "void AsyncResponseStream::printf(", "\n}\n")
    + "\n}\n"
) + r'''
int main() {
  constexpr uint8_t other[] = {4, 5, 6};
  for (const auto *data : {ESPHOME_WEBSERVER_JS_INCLUDE, other}) {
    for (int status : {200, 401}) {
      for (int method : {HTTP_GET, HTTP_POST}) {
        for (const char *tag : {"", "W/\"old123\"", ESPCONTROL_EDITOR_ETAG, ESPCONTROL_EDITOR_ETAG " extra"}) {
          httpd_req_t raw;
          raw.method = method;
          raw.validator = tag;
          AsyncWebServerRequest request(&raw);
          auto *response = request.beginResponse(status, "text/javascript", data, 3);
          response->addHeader("Content-Encoding", "gzip");
          request.send(response);
          bool cacheable = false;
#ifdef USE_WEBSERVER_JS_INCLUDE
          cacheable = data == ESPHOME_WEBSERVER_JS_INCLUDE && method == HTTP_GET && status == 200;
#endif
          const bool hit = cacheable && raw.validator == ESPCONTROL_EDITOR_ETAG;
          assert(raw.status == (hit ? "304 Not Modified" : status == 200 ? HTTPD_200 : "401 Unauthorized"));
          assert(raw.content_len == 3);
          assert(raw.body == (hit ? "" : std::string(reinterpret_cast<const char *>(data), 3)));
          assert(raw.headers["Content-Encoding"] == "gzip" && raw.headers["X-Default"] == "yes");
          if (cacheable) {
            assert(raw.headers["Cache-Control"] == "private, no-cache");
            assert(raw.headers["ETag"] == ESPCONTROL_EDITOR_ETAG);
            assert(!raw.headers.count("Pragma") && !raw.headers.count("Expires"));
          } else {
            assert(raw.headers["Cache-Control"].starts_with("no-store"));
            assert(!raw.headers.count("ETag"));
          }
        }
      }
    }
  }
  httpd_req_t raw;
  AsyncWebServerRequest request(&raw);
  auto *stream = request.beginResponseStream("text/plain");
  std::string expected = "prefix";
  stream->print("prefix");
  for (int size : {1, 95, 96, 97, 512}) {
    std::string field(size, 'x');
    stream->printf("%s", field.c_str());
    expected += field;
  }
  stream->print(-FLT_MAX);
  char number[64];
  snprintf(number, sizeof(number), "%f", -FLT_MAX);
  request.send(stream);
  assert(raw.body == expected + number && raw.headers["Cache-Control"].starts_with("no-store"));
}
'''

with tempfile.TemporaryDirectory(prefix="web-response-") as tmp:
    cpp = Path(tmp) / "test.cpp"
    cpp.write_text(harness)
    for embedded in (False, True):
        binary = Path(tmp) / ("embedded" if embedded else "plain")
        command = shlex.split(os.environ.get("CXX", "c++"))
        command += ["-std=c++20", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined"]
        if embedded:
            command.append("-DUSE_WEBSERVER_JS_INCLUDE")
        subprocess.run(command + [str(cpp), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
print("Web response tests passed with and without an embedded editor.")
