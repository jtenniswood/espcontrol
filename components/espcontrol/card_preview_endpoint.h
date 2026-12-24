#pragma once
#ifdef USE_WEBSERVER
#include "configuration_main_loop.h"
#include "panel_config_http_context.h"
#include "esphome/components/web_server_idf/web_server_idf.h"

namespace espcontrol::configuration {
class CardPreviewHandler final : public esphome::web_server_idf::AsyncWebHandler {
 public:
  bool canHandle(esphome::web_server_idf::AsyncWebServerRequest *request) const override {
    char path[esphome::web_server_idf::AsyncWebServerRequest::URL_BUF_SIZE];
    return request->method() == HTTP_POST && request->url_to(path) == "/api/v1/card-message/test";
  }
  void handleRequest(esphome::web_server_idf::AsyncWebServerRequest *request) override {
    httpd_req_t *raw = *request;
    if (!panel_config_http_context_ready()) {
      httpd_resp_set_status(raw, "503 Service Unavailable");
      httpd_resp_sendstr(raw, "not_ready");
      return;
    }
    auto &context = panel_config_http_context();
#ifdef USE_WEBSERVER_AUTH
    if (!request->authenticate(context.username, context.password)) {
      request->requestAuthentication();
      return;
    }
#endif
    const auto id = request->get_header("X-EspControl-Card");
    if (!id || id->size() != 21) {
      httpd_resp_send_err(raw, HTTPD_400_BAD_REQUEST, "Expected card ID");
      return;
    }
    const auto *status = context.transactions->preview_card(id->c_str());
    httpd_resp_set_type(raw, "text/plain");
    httpd_resp_sendstr(raw, status);
  }
};
}  // namespace espcontrol::configuration
#endif
