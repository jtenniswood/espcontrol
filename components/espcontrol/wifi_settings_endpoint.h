#pragma once
#if defined(USE_WEBSERVER) && defined(USE_CAPTIVE_PORTAL)
#include <nvs.h>
#include <algorithm>
#include <cstring>
#include "device_reset.h"
#include "panel_identity.h"
#include "esphome/components/json/json_util.h"
#include "esphome/components/wifi/scan_list.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/components/web_server_idf/web_server_idf.h"

namespace espcontrol {
class WifiSettingsHandler final : public esphome::web_server_idf::AsyncWebHandler {
  using Request = esphome::web_server_idf::AsyncWebServerRequest;
  using Station = esphome::wifi::SavedWifiSettings;

  // Use the record selected at boot, including the factory-reset override.
  // The captive portal and customization reset both operate on this record.
  static bool read_station(const char *key, Station &station) {
    nvs_handle_t handle;
    auto err = nvs_open("esphome", NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return true;
    if (err != ESP_OK) return false;
    size_t size = sizeof(station);
    err = nvs_get_blob(handle, key, &station, &size);
    nvs_close(handle);
    return err == ESP_ERR_NVS_NOT_FOUND || (err == ESP_OK && size == sizeof(station) &&
        station.ssid[32] == 0 && station.password[64] == 0);
  }

  static bool write_station(const char *key, const Station &station) {
    nvs_handle_t handle;
    if (nvs_open("esphome", NVS_READWRITE, &handle) != ESP_OK) return false;
    const bool saved = nvs_set_blob(handle, key, &station, sizeof(station)) == ESP_OK &&
                       nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    return saved;
  }

 public:
  bool canHandle(Request *request) const override {
    char path[Request::URL_BUF_SIZE];
    return request->url_to(path) == "/api/v1/wifi" &&
           (request->method() == HTTP_GET || request->method() == HTTP_POST);
  }

  void handleRequest(Request *request) override {
    if (!panel_identity || !panel_identity->ready() || !reset::ready()) {
      request->send(503, "text/plain", "Wi-Fi settings are starting."); return;
    }
#ifdef USE_WEBSERVER_AUTH
    if (!request->authenticate(panel_identity->username(), panel_identity->password())) {
      request->requestAuthentication(); return;
    }
#endif
    Station station{};
    const auto key = std::to_string(reset::station_preference_key());
    if (!read_station(key.c_str(), station)) {
      request->send(500, "text/plain", "Could not read Wi-Fi settings."); return;
    }
    if (request->method() == HTTP_POST) {
      const auto origin = request->get_header("Origin");
      const auto host = request->get_header("Host");
      if (!origin || !host || (*origin != "http://" + *host && *origin != "https://" + *host) ||
          request->get_header("X-EspControl-Request").value_or("") != "wifi") {
        request->send(403, "text/plain", "Open the display setup page to change Wi-Fi."); return;
      }
      reset::ConfigurationWriteLease lease;
      if (!lease.ready()) { request->send(409, "text/plain", "Device is busy."); return; }
      const auto ssid = request->arg("ssid");
      const bool keep = request->arg("keep_password") == "1";
      const auto password = keep ? std::string(station.password) : request->arg("password");
      const bool hex_key = password.size() == 64 && password.find_first_not_of("0123456789abcdefABCDEF") == password.npos;
      if (ssid.empty() || ssid.size() > 32 || ssid.find('\0') != ssid.npos ||
          (keep ? ssid != station.ssid : !request->hasArg("password")) ||
          password.find('\0') != password.npos ||
          (!password.empty() && !hex_key && (password.size() < 8 || password.size() > 63))) {
        request->send(400, "text/plain", "Check the network name and password."); return;
      }
      Station next{};
      std::memcpy(next.ssid, ssid.data(), ssid.size());
      std::memcpy(next.password, password.data(), password.size());
      if (!write_station(key.c_str(), next)) {
        request->send(500, "text/plain", "Could not save Wi-Fi settings."); return;
      }
      request->send(200, "application/json", "{}"); return;
    }
    const auto payload = esphome::json::build_json([&](JsonObject root) {
      root["ssid"] = std::string(station.ssid);
      root["password_saved"] = station.password[0] != 0;
      auto networks = root["networks"].to<JsonArray>();
      auto *wifi = esphome::wifi::global_wifi_component;
      esphome::wifi::ScanResultsLock lock(wifi);
      const auto &results = wifi->get_scan_result();
      for (const auto &entry : results) {
        bool secured = false;
        if (esphome::wifi::should_show_scan_entry(results, entry, secured)) {
          networks.add(std::string(entry.get_ssid().c_str()));
          if (networks.size() == 12) break;
        }
      }
    });
    auto *response = request->beginResponse(200, "application/json", payload.c_str());
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
  }
};
}  // namespace espcontrol
#endif
