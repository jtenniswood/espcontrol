#pragma once

#ifdef USE_WEBSERVER
#include "clock_bar_configuration.h"
#include "panel_config_http_context.h"
#include "panel_config_representation.h"
#include "panel_entity_references.h"

namespace espcontrol::configuration {

inline void send_panel_entity_references(httpd_req_t *response, PanelConfigHttpContext &context,
    const uint8_t *document, size_t size, uint32_t generation) {
  PanelConfigV2Reader reader(document, size);
  size_t workspace_size = 0;
  if (reader.workspace_bytes(&workspace_size) != PanelConfigStatus::OK) {
    httpd_resp_send_err(response, HTTPD_500_INTERNAL_SERVER_ERROR, "Invalid panel layout");
    return;
  }
  ConfigurationBuffer workspace(context.allocate, context.release);
  auto *index = workspace.allocate(workspace_size);
  if (!index || !clockbar::configuration().ready()) {
    httpd_resp_set_status(response, "503 Service Unavailable");
    httpd_resp_send(response, "Layout references unavailable", HTTPD_RESP_USE_STRLEN);
    return;
  }
  if (reader.validate(index, workspace_size) != PanelConfigStatus::OK) {
    httpd_resp_send_err(response, HTTPD_500_INTERNAL_SERVER_ERROR, "Invalid panel layout");
    return;
  }
  const auto clock_items = clockbar::configuration().reference_items();
  httpd_resp_set_type(response, "application/json");
  httpd_resp_set_hdr(response, "Cache-Control", "no-store");
  auto send = [response](std::string_view part) {
    return httpd_resp_send_chunk(response, part.data(), part.size()) == ESP_OK;
  };
  if (!send("{\"version\":1,\"generation\":" + std::to_string(generation) + ",\"references\":[")) return;

  bool first = true;
  constexpr size_t max_label_bytes = 128;
  auto emit = [&](const std::string &location, std::string_view label,
      std::string_view field, std::string_view entity) {
    std::string row = first ? "{" : ",{";
    first = false;
    row += location;
    auto append = [&row](std::string_view part) { row.append(part); return true; };
    if (!label.empty() && label.size() <= max_label_bytes) {
      row += ",\"label\":";
      backup::write_backup_json_string(label, append);
    }
    row += ",\"field\":";
    backup::write_backup_json_string(field, append);
    row += ",\"entity_id\":";
    backup::write_backup_json_string(entity, append);
    row += "}";
    return send(row);
  };
  if (!visit_panel_entity_references(reader, [&](uint16_t page, uint16_t card, uint16_t slot,
      std::string_view label, std::string_view field, std::string_view entity) {
    return emit("\"page\":" + std::to_string(page) + ",\"card\":" + std::to_string(card) +
        ",\"slot\":" + std::to_string(slot), label, field, entity);
  })) return;
  for (const auto &item : clock_items) {
    if (item.source != "ha" || !is_ha_reference(item.entity)) continue;
    std::string location = "\"clock_item\":";
    auto append = [&location](std::string_view part) { location.append(part); return true; };
    backup::write_backup_json_string(item.id, append);
    if (!emit(location, item.label, "clock_bar", item.entity)) return;
  }
  // Share each folder path across its cards to keep the reference report compact.
  if (!send("],\"page_paths\":{\"0\":[\"Home\"]")) return;
  for (size_t i = 0; i < reader.record_count(); ++i) {
    PanelConfigV2Record page;
    if (!reader.record(i, &page)) return;
    if (page.kind != PanelConfigV2Kind::PAGE || page.id == 0) continue;
    const auto path = panel_entity_reference_path(reader, page.id);
    std::string row = ",\"" + std::to_string(page.id) + "\":[\"Home\"";
    auto append = [&row](std::string_view part) { row.append(part); return true; };
    for (size_t j = path.folder_count; j > 0; --j) {
      const auto &folder = path.folders[j - 1];
      const std::string fallback = "Folder " + std::to_string(folder.slot);
      row += ",";
      backup::write_backup_json_string(
          folder.label.empty() || folder.label.size() > max_label_bytes
              ? std::string_view(fallback) : folder.label, append);
    }
    row += "]";
    if (!send(row)) return;
  }
  if (send("}}")) httpd_resp_send_chunk(response, nullptr, 0);
}

class PanelEntityReferencesHandler final : public esphome::web_server_idf::AsyncWebHandler {
 public:
  bool canHandle(esphome::web_server_idf::AsyncWebServerRequest *request) const override {
    char path[esphome::web_server_idf::AsyncWebServerRequest::URL_BUF_SIZE];
    return request->method() == HTTP_GET && request->url_to(path) == "/api/v1/entity-references";
  }

  void handleRequest(esphome::web_server_idf::AsyncWebServerRequest *request) override {
    auto &context = panel_config_http_context();
    httpd_req_t *raw = *request;
    auto unavailable = [raw]() {
      httpd_resp_set_status(raw, "503 Service Unavailable");
      httpd_resp_send(raw, "Layout references unavailable", HTTPD_RESP_USE_STRLEN);
    };
    if (!panel_config_http_context_ready()) { unavailable(); return; }
#ifdef USE_WEBSERVER_AUTH
    if (!request->authenticate(context.username, context.password)) {
      request->requestAuthentication();
      return;
    }
#endif
    ConfigurationBuffer buffer(context.allocate, context.release);
    auto *document = buffer.allocate(context.document_capacity);
    if (!document) { unavailable(); return; }
    const auto transaction = context.transactions->load(document, context.document_capacity);
    const auto loaded = transaction.result;
    if (transaction.dispatch != ConfigurationDispatchStatus::COMPLETED || !loaded.ok()) {
      unavailable();
      return;
    }
    PanelConfigRepresentation converted(context.allocate, context.release);
    if (loaded.document_version == 2) {
      send_panel_entity_references(raw, context, document, loaded.document_size, loaded.generation);
    } else if (converted.convert(loaded.document_version, 2, document, loaded.document_size,
                                PANEL_CONFIG_V2_HTTP_MAX_BYTES) == PanelConfigRepresentationStatus::OK) {
      send_panel_entity_references(raw, context, converted.data(), converted.size(), loaded.generation);
    } else {
      unavailable();
    }
  }
};

inline void register_panel_entity_references(esphome::web_server_idf::AsyncWebServer &server) {
  static bool registered = false;
  if (!registered) {
    server.addHandler(new PanelEntityReferencesHandler());
    registered = true;
  }
}

}  // namespace espcontrol::configuration
#endif
