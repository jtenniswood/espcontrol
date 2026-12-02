#ifdef USE_ESP32

#include "card_asset_http_api.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "card_asset_service.h"
#include "configuration_main_loop.h"
#include "panel_config_http_context.h"
#include "../web_server_idf/utils.h"
#include "../web_server_idf/request_uri.h"
#include "../web_server_idf/web_server_idf.h"
#include "esphome/core/log.h"
#include "esphome/components/json/json_util.h"

namespace espcontrol::card_asset_http {
namespace {

using esphome::card_image_store::CARD_IMAGE_FORMAT_VERSION;
using esphome::card_image_store::CARD_IMAGE_MAX_BYTES;
using esphome::card_image_store::CardImageInfo;
using esphome::card_image_store::CardImageStore;
using esphome::card_image_store::CardImageUpload;
using esphome::web_server_idf::AsyncWebServerRequest;
using esphome::web_server_idf::query_key_value;
using esphome::web_server_idf::request_get_header;
using esphome::web_server_idf::strcasestr_n;

const char *auth_username = "";
const char *auth_password = "";

static const char *const TAG = "card_asset_http";
static constexpr const char *API_PREFIX = "/api/card-images/";
static constexpr const char *RESTORE_PREFIX = "/api/card-images/restore/";

#ifndef HTTPD_409
#define HTTPD_409 "409 Conflict"
#endif
#ifndef HTTPD_503
#define HTTPD_503 "503 Service Unavailable"
#endif

void send_unavailable(httpd_req_t *request) {
  httpd_resp_set_status(request, HTTPD_503);
  httpd_resp_set_type(request, "text/plain");
  httpd_resp_sendstr(request, "Card image service is unavailable");
}

bool id_valid(const std::string &id) { return CardImageStore::id_valid(id); }

std::string id_from_url(const std::string &url, const char *prefix) {
  std::string rest = url.substr(strlen(prefix));
  if (rest.size() > 4 && rest.compare(rest.size() - 4, 4, ".jpg") == 0) {
    rest.resize(rest.size() - 4);
  }
  return id_valid(rest) ? rest : "";
}

void write_image_json(JsonObject object, const CardImageInfo &image) {
  object["id"] = image.id;
  object["name"] = image.name;
  object["size"] = image.size;
  object["url"] = "/card-images/" + image.id + ".jpg";
}

std::string item_json(const CardImageInfo &image) {
  return esphome::json::build_json([&](JsonObject root) { write_image_json(root, image); });
}

std::string request_query_value(httpd_req_t *request, const char *key) {
  const size_t length = httpd_req_get_url_query_len(request);
  if (length == 0) return "";
  std::string query(length + 1, '\0');
  if (httpd_req_get_url_query_str(request, query.data(), query.size()) != ESP_OK) return "";
  const auto value = query_key_value(query.c_str(), length, key);
  return value.has_value() ? value.value() : "";
}

std::string list_json() {
  auto *assets = card_asset_service();
  const bool available = assets != nullptr && assets->available();
  const size_t storage_bytes = assets != nullptr ? assets->capacity() : 0;
  const size_t used_bytes = assets != nullptr ? assets->used_bytes() : 0;
  const size_t free_bytes = assets != nullptr ? assets->free_bytes() : 0;
  return esphome::json::build_json([&](JsonObject root) {
    root["available"] = available;
    root["requires_usb_flash"] = !available;
    root["format_version"] = CARD_IMAGE_FORMAT_VERSION;
    root["reference_transactions"] = true;
    root["restore_transactions"] = true;
#ifdef ESPCONTROL_CARD_BACKGROUND_MAX_ACTIVE
    root["max_active_backgrounds"] = ESPCONTROL_CARD_BACKGROUND_MAX_ACTIVE;
#elif defined(ESPCONTROL_MAX_GRID_SLOTS)
    root["max_active_backgrounds"] = ESPCONTROL_MAX_GRID_SLOTS;
#else
    root["max_active_backgrounds"] = 0;
#endif
    root["storage_bytes"] = storage_bytes;
    root["used_bytes"] = used_bytes;
    root["free_bytes"] = free_bytes;
    root["max_bytes"] = CARD_IMAGE_MAX_BYTES;
    auto images = root["images"].to<JsonArray>();
    if (assets != nullptr)
      for (const auto &image : assets->list()) write_image_json(images.add<JsonObject>(), image);
  });
}

bool handle_get(AsyncWebServerRequest *request) {
  if (request->method() != HTTP_GET) return false;
  char url_buffer[AsyncWebServerRequest::URL_BUF_SIZE];
  std::string url(request->url_to(url_buffer));
  if (url == "/api/card-images") {
    if (card_asset_service() == nullptr) {
      send_unavailable(*request);
      return true;
    }
    httpd_resp_set_hdr(*request, "Cache-Control", "no-store");
    const std::string body = list_json();
    request->send(200, "application/json", body.c_str());
    return true;
  }
  if (url.rfind("/card-images/", 0) != 0) return false;
  const std::string id = id_from_url(url, "/card-images/");
  if (id.empty()) {
    request->send(404, "text/plain", "Not found");
    return true;
  }
  auto *assets = card_asset_service();
  if (assets == nullptr) {
    request->send(503, "text/plain", "Card image service is unavailable");
    return true;
  }
  CardImageInfo image;
  if (!assets->find(id, image)) {
    request->send(404, "text/plain", "Not found");
    return true;
  }
  auto reader = assets->open(id);
  if (!reader) {
    request->send(500, "text/plain", "Image read failed");
    return true;
  }
  httpd_req_t *raw = *request;
  httpd_resp_set_status(raw, HTTPD_200);
  httpd_resp_set_type(raw, "image/jpeg");
  httpd_resp_set_hdr(raw, "Cache-Control", "no-store");
  auto buffer = std::make_unique<char[]>(1024);
  size_t remaining = image.size;
  while (remaining > 0) {
    const size_t chunk = std::min<size_t>(remaining, 1024);
    const int count = reader->read(reinterpret_cast<uint8_t *>(buffer.get()), chunk);
    if (count <= 0) {
      httpd_resp_send_chunk(raw, nullptr, 0);
      return true;
    }
    if (httpd_resp_send_chunk(raw, buffer.get(), static_cast<size_t>(count)) != ESP_OK) return true;
    remaining -= static_cast<size_t>(count);
  }
  reader->end();
  httpd_resp_send_chunk(raw, nullptr, 0);
  return true;
}

bool handle_delete(AsyncWebServerRequest *request) {
  if (request->method() != HTTP_DELETE) return false;
  char url_buffer[AsyncWebServerRequest::URL_BUF_SIZE];
  const std::string url(request->url_to(url_buffer));
  if (url.rfind(API_PREFIX, 0) != 0) return false;
  const std::string id = id_from_url(url, API_PREFIX);
  if (id.empty()) {
    request->send(404, "text/plain", "Not found");
    return true;
  }
  auto *assets = card_asset_service();
  if (assets == nullptr) {
    request->send(503, "text/plain", "Card image service is unavailable");
    return true;
  }
  if (!assets->available()) {
    request->send(503, "text/plain",
                  "Card image storage is unavailable. Reflash this device over USB once to install it.");
    return true;
  }
  CardAssetDeleteResult result = CardAssetDeleteResult::BUSY;
  if (configuration::panel_config_http_context_ready())
    configuration::panel_config_http_context().transactions->run([&] { result = assets->delete_with_references(id); });
  switch (result) {
    case CardAssetDeleteResult::SUCCESS:
      request->send(200, "application/json", "{\"ok\":true}");
      break;
    case CardAssetDeleteResult::NOT_FOUND:
      request->send(404, "text/plain", "Not found");
      break;
    case CardAssetDeleteResult::BUSY:
      request->send(409, "text/plain", "Image deletion is already in progress; try again");
      break;
    case CardAssetDeleteResult::REFERENCES_UNAVAILABLE:
      request->send(503, "text/plain", "Card settings are still starting; try again");
      break;
    case CardAssetDeleteResult::PERSISTENCE_FAILED:
      request->send(500, "text/plain",
                    "Card changes could not be saved, so the image was not deleted.");
      break;
    case CardAssetDeleteResult::STORAGE_FAILED:
      request->send(500, "text/plain", "Image could not be deleted.");
      break;
  }
  return true;
}

esp_err_t handle_upload(httpd_req_t *request) {
  auto content_type = request_get_header(request, "Content-Type");
  if (!content_type.has_value() ||
      strcasestr_n(content_type.value().c_str(), content_type.value().size(), "image/jpeg") == nullptr) {
    httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "JPEG required");
    return ESP_OK;
  }
  if (request->content_len == 0 || request->content_len > CARD_IMAGE_MAX_BYTES) {
    httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Image too large");
    return ESP_OK;
  }
  auto *assets = card_asset_service();
  if (assets == nullptr) {
    send_unavailable(request);
    return ESP_OK;
  }
  if (!assets->available()) {
    httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                        "Card image storage is unavailable. Reflash this device over USB once to install the image storage partition.");
    return ESP_OK;
  }
  CardImageUpload upload;
  const std::string restore_session = request_query_value(request, "restore");
  esp_err_t error = assets->begin_upload(request->content_len, upload);
  if (error == ESP_ERR_NO_MEM) {
    httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Not enough image storage space");
    return ESP_OK;
  }
  if (error != ESP_OK) {
    httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Could not start image upload");
    return ESP_OK;
  }
  const std::string upload_id = upload.id;
  if (!restore_session.empty() && !assets->stage_restored_asset(restore_session, upload_id)) {
    assets->abort_upload(upload);
    httpd_resp_set_status(request, HTTPD_409);
    httpd_resp_set_type(request, "text/plain");
    httpd_resp_sendstr(request, "Restore session is unavailable");
    return ESP_OK;
  }
  auto buffer = std::make_unique<char[]>(1024);
  for (size_t remaining = request->content_len; remaining > 0;) {
    const size_t wanted = std::min<size_t>(remaining, 1024);
    const int received = httpd_req_recv(request, buffer.get(), wanted);
    if (received <= 0) {
      assets->abort_upload(upload);
      assets->unstage_restored_asset(restore_session, upload_id);
      httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Upload failed");
      return ESP_OK;
    }
    error = assets->write_upload(upload, reinterpret_cast<const uint8_t *>(buffer.get()),
                                 static_cast<size_t>(received));
    if (error != ESP_OK) {
      assets->abort_upload(upload);
      assets->unstage_restored_asset(restore_session, upload_id);
      ESP_LOGE(TAG, "Failed to write card image chunk: %s", esp_err_to_name(error));
      httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Upload failed");
      return ESP_OK;
    }
    remaining -= static_cast<size_t>(received);
  }
  CardImageInfo image;
  error = assets->commit_upload(upload, image);
  if (error != ESP_OK) {
    assets->abort_upload(upload);
    assets->unstage_restored_asset(restore_session, upload_id);
    ESP_LOGE(TAG, "Failed to commit card image: %s", esp_err_to_name(error));
    httpd_resp_send_err(request,
                        error == ESP_ERR_INVALID_ARG ? HTTPD_400_BAD_REQUEST : HTTPD_500_INTERNAL_SERVER_ERROR,
                        error == ESP_ERR_INVALID_ARG ? "Invalid JPEG" : "Upload failed");
    return ESP_OK;
  }
  const std::string body = item_json(image);
  httpd_resp_set_type(request, "application/json");
  httpd_resp_sendstr(request, body.c_str());
  return ESP_OK;
}

esp_err_t handle_restore(httpd_req_t *request) {
  std::string url(request->uri);
  const size_t query = url.find('?');
  if (query != std::string::npos) url.resize(query);
  auto *assets = card_asset_service();
  if (assets == nullptr) {
    send_unavailable(request);
    return ESP_OK;
  }
  if (url == std::string(RESTORE_PREFIX) + "begin") {
    const std::string session = assets->begin_restore_session();
    if (session.empty()) {
      httpd_resp_set_status(request, HTTPD_409);
      httpd_resp_set_type(request, "text/plain");
      httpd_resp_sendstr(request, "Another backup restore is already active");
      return ESP_OK;
    }
    const std::string body = "{\"session\":\"" + session + "\"}";
    httpd_resp_set_type(request, "application/json");
    httpd_resp_sendstr(request, body.c_str());
    return ESP_OK;
  }
  if (url.rfind(RESTORE_PREFIX, 0) != 0) return ESP_ERR_NOT_FOUND;
  const std::string rest = url.substr(strlen(RESTORE_PREFIX));
  const size_t slash = rest.find('/');
  if (slash == std::string::npos) return ESP_ERR_NOT_FOUND;
  const std::string session = rest.substr(0, slash);
  const std::string action = rest.substr(slash + 1);
  CardAssetRestoreResult result = CardAssetRestoreResult::INVALID_SESSION;
  if (action == "commit") result = assets->commit_restore_session(session);
  else if (action == "rollback") {
    result = CardAssetRestoreResult::ROLLBACK_FAILED;
    if (configuration::panel_config_http_context_ready())
      configuration::panel_config_http_context().transactions->run([&] { result = assets->rollback_restore_session(session); });
  }
  if (result == CardAssetRestoreResult::SUCCESS) {
    httpd_resp_set_type(request, "application/json");
    httpd_resp_sendstr(request, "{\"ok\":true}");
  } else if (result == CardAssetRestoreResult::INVALID_SESSION) {
    httpd_resp_set_status(request, HTTPD_409);
    httpd_resp_set_type(request, "text/plain");
    httpd_resp_sendstr(request, "Restore session is unavailable");
  } else {
    httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                        action == "rollback" ? "Restore rollback is incomplete"
                                             : "Restore could not be committed");
  }
  return ESP_OK;
}

esp_err_t handle_rename(httpd_req_t *request) {
  static constexpr const char *suffix = "/rename";
  std::string url(request->uri);
  const char *query = strchr(url.c_str(), '?');
  if (query != nullptr) url.resize(static_cast<size_t>(query - url.c_str()));
  if (url.rfind(API_PREFIX, 0) != 0 || url.size() <= strlen(API_PREFIX) + strlen(suffix) ||
      url.compare(url.size() - strlen(suffix), strlen(suffix), suffix) != 0) {
    return ESP_ERR_NOT_FOUND;
  }
  const std::string id = url.substr(strlen(API_PREFIX),
                                    url.size() - strlen(API_PREFIX) - strlen(suffix));
  if (!id_valid(id)) {
    httpd_resp_send_err(request, HTTPD_404_NOT_FOUND, "Not found");
    return ESP_OK;
  }
  if (request->content_len > 256) {
    httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Name too long");
    return ESP_OK;
  }
  std::string body(request->content_len, '\0');
  size_t received = 0;
  while (received < request->content_len) {
    const int count = httpd_req_recv(request, &body[received], request->content_len - received);
    if (count <= 0) {
      httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Rename failed");
      return ESP_OK;
    }
    received += static_cast<size_t>(count);
  }
  const auto parsed_name = query_key_value(body.c_str(), body.size(), "name");
  const std::string name = CardImageStore::normalize_name(parsed_name.has_value() ? parsed_name.value() : "");
  auto *assets = card_asset_service();
  if (assets == nullptr) {
    send_unavailable(request);
    return ESP_OK;
  }
  CardImageInfo image;
  const esp_err_t error = assets->rename(id, name, image);
  if (error == ESP_ERR_NOT_FOUND) {
    httpd_resp_send_err(request, HTTPD_404_NOT_FOUND, "Not found");
  } else if (error == ESP_ERR_INVALID_STATE) {
    httpd_resp_set_status(request, HTTPD_409);
    httpd_resp_set_type(request, "text/plain");
    httpd_resp_sendstr(request, "Image is currently in use; try again");
  } else if (error != ESP_OK) {
    ESP_LOGE(TAG, "Failed to update card image name: %s", esp_err_to_name(error));
    httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Rename failed");
  } else {
    const std::string response = item_json(image);
    httpd_resp_set_type(request, "application/json");
    httpd_resp_sendstr(request, response.c_str());
  }
  return ESP_OK;
}

}  // namespace

esp_err_t handle_post(httpd_req_t *request) {
  if (strncmp(request->uri, RESTORE_PREFIX, strlen(RESTORE_PREFIX)) == 0) {
    return handle_restore(request);
  }
  if (esphome::web_server_idf::request_uri_path_equals(request->uri, "/api/card-images")) {
    return handle_upload(request);
  }
  if (strncmp(request->uri, API_PREFIX, strlen(API_PREFIX)) == 0) return handle_rename(request);
  return ESP_ERR_NOT_FOUND;
}

class CardAssetHandler final : public esphome::web_server_idf::AsyncWebHandler {
 public:
  bool canHandle(AsyncWebServerRequest *request) const override {
    char path[AsyncWebServerRequest::URL_BUF_SIZE];
    const std::string url(request->url_to(path));
    if (request->method() == HTTP_GET)
      return url == "/api/card-images" || url.rfind("/card-images/", 0) == 0;
    if (request->method() == HTTP_POST)
      return url == "/api/card-images" || url.rfind(API_PREFIX, 0) == 0;
    return request->method() == HTTP_DELETE && url.rfind(API_PREFIX, 0) == 0;
  }
  bool handleRawRequest(AsyncWebServerRequest *request) override {
    if (request->method() != HTTP_POST) return false;
    if (!authorize(request)) return true;
    if (handle_post(*request) == ESP_ERR_NOT_FOUND) request->send(404, "text/plain", "Not found");
    return true;
  }
  void handleRequest(AsyncWebServerRequest *request) override {
    if (!authorize(request)) return;
    if (!handle_get(request) && !handle_delete(request)) request->send(404, "text/plain", "Not found");
  }
 private:
  bool authorize(AsyncWebServerRequest *request) {
#ifdef USE_WEBSERVER_AUTH
    if (!request->authenticate(auth_username, auth_password)) {
      request->requestAuthentication();
      return false;
    }
#else
    (void) request;
#endif
    return true;
  }
};

void set_auth_credentials(const char *username, const char *password) {
  auth_username = username == nullptr ? "" : username;
  auth_password = password == nullptr ? "" : password;
}

void register_endpoints(esphome::web_server_idf::AsyncWebServer &server) {
  server.addHandler(new CardAssetHandler());
}

}  // namespace espcontrol::card_asset_http

#endif
