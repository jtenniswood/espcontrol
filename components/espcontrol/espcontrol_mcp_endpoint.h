#pragma once
#ifdef USE_WEBSERVER
#include <array>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <strings.h>

#include <esp_random.h>

#include "configuration_main_loop.h"
#include "device_reset.h"
#include "device_ui_limits.h"
#include "esphome/components/json/json_util.h"
#include "esphome/components/network/util.h"
#include "esphome/components/web_server_idf/web_server_idf.h"
#include "esphome/core/hal.h"
#include "mcp_screen_rotation.h"
#include "panel_config_http_context.h"
#include "panel_config_projection.h"

namespace espcontrol::mcp {
using namespace espcontrol::configuration;
using Request = esphome::web_server_idf::AsyncWebServerRequest;
using View = std::string_view;
constexpr View MCP_PATH = "/api/v1/espcontrol/mcp";
constexpr View DRAFT_PATH = "/api/v1/espcontrol/draft";
constexpr size_t DRAFT_ID_LENGTH = 32;
constexpr size_t MAX_BODY = 2048;
constexpr size_t MAX_CHANGES = 16;

inline bool has_json_media_type(View content_type) {
  auto type = content_type.substr(0, content_type.find(';'));
  constexpr View whitespace = " \t";
  const auto first = type.find_first_not_of(whitespace);
  if (first == View::npos) return false;
  type = type.substr(first, type.find_last_not_of(whitespace) - first + 1);
  constexpr View json = "application/json";
  return type.size() == json.size() && strncasecmp(type.data(), json.data(), json.size()) == 0;
}

struct Grid {
  uint16_t rotation;
  uint8_t columns, cells;
};

inline Grid current_grid() {
  const uint16_t rotation = screen_rotation.load(std::memory_order_relaxed);
  const bool portrait = rotation == 90 || rotation == 270;
  return {rotation,
          portrait ? DEVICE_UI_LIMITS.portrait_columns : DEVICE_UI_LIMITS.grid_columns,
          portrait ? DEVICE_UI_LIMITS.portrait_slots : DEVICE_UI_LIMITS.slot_count};
}

inline void random_hex(char (&output)[DRAFT_ID_LENGTH + 1]) {
  uint8_t bytes[DRAFT_ID_LENGTH / 2];
  esp_fill_random(bytes, sizeof(bytes));
  constexpr char HEX[] = "0123456789abcdef";
  for (size_t i = 0; i < sizeof(bytes); ++i) {
    output[i * 2] = HEX[bytes[i] >> 4];
    output[i * 2 + 1] = HEX[bytes[i] & 15];
  }
  output[DRAFT_ID_LENGTH] = 0;
}

inline bool draft_id_matches(View left, View right) {
  if (left.size() != DRAFT_ID_LENGTH || right.size() != DRAFT_ID_LENGTH) return false;
  unsigned difference = 0;
  for (size_t i = 0; i < DRAFT_ID_LENGTH; ++i) difference |= uint8_t(left[i] ^ right[i]);
  return difference == 0;
}

struct Layout {
  View profile, order;
  struct Card { View value, type; };
  std::array<Card, PANEL_CONFIG_MAX_SLOT_COUNT> cards{};
  uint32_t generation{0};
  bool enabled{false};
  bool v2{false};

  bool load(const uint8_t *data, size_t size, uint16_t version, const PanelConfigHttpContext &context) {
    if (version == PANEL_CONFIG_DOCUMENT_VERSION_2) return load_graph(data, size, context);
    if (version != PANEL_CONFIG_DOCUMENT_VERSION) return false;
    PanelConfigReader reader(data, size);
    if (reader.begin() != PanelConfigStatus::OK) return false;
    PanelConfigRecord record;
    PanelConfigStatus status;
    while ((status = reader.next(&record)) == PanelConfigStatus::OK) {
      const View value(reinterpret_cast<const char *>(record.value), record.value_size);
      if (record.type == PanelConfigRecordType::DEVICE_PROFILE) profile = value;
      if (record.type == PanelConfigRecordType::BUTTON && record.slot && record.slot <= cards.size())
        cards[record.slot - 1].value = value;
      if (record.type != PanelConfigRecordType::SETTING) continue;
      const View key(reinterpret_cast<const char *>(record.key), record.key_size);
      if (key == "button_order") order = value;
      if (key == "ai_layout_access") enabled = value == "1";
    }
    return status == PanelConfigStatus::END;
  }

  bool load_graph(const uint8_t *data, size_t size, const PanelConfigHttpContext &context) {
    using Kind = PanelConfigV2Kind;
    using Field = PanelConfigV2Field;
    PanelConfigV2Reader reader(data, size);
    ConfigurationBuffer workspace(context.allocate, context.release);
    size_t bytes = 0;
    if (reader.workspace_bytes(&bytes) != PanelConfigStatus::OK ||
        reader.validate(workspace.allocate(bytes), bytes) != PanelConfigStatus::OK) return false;
    PanelConfigV2Record row;
    if (!reader.record(Kind::DEVICE_PROFILE, 0, &row)) return false;
    profile = row.text;
    if (!reader.record(Kind::PAGE, 0, &row)) return false;
    order = reader.string(row.third);
    for (size_t i = 0; i < reader.record_count(); ++i) {
      if (!reader.record(i, &row)) return false;
      if (row.kind == Kind::SETTING && reader.string(row.id) == "ai_layout_access")
        enabled = reader.string(row.first) == "1";
      if (row.kind == Kind::CARD && row.first == 0 && row.second && row.second <= cards.size())
        cards[row.second - 1] = {reader.string(row.fields[size_t(Field::LABEL)]),
                                 reader.string(row.fields[size_t(Field::TYPE)])};
    }
    v2 = true;
    return true;
  }

  template<typename Visit> void visit(unsigned cells, Visit visit) const {
    View remaining = order;
    for (unsigned position = 1; position <= cells && !remaining.empty(); ++position) {
      const auto comma = remaining.find(',');
      auto token = remaining.substr(0, comma);
      unsigned slot = 0;
      while (!token.empty() && token.front() >= '0' && token.front() <= '9' && slot <= 32) {
        slot = slot * 10 + unsigned(token.front() - '0');
        token.remove_prefix(1);
      }
      if (slot && slot <= cards.size()) visit(slot, position, token, cards[slot - 1]);
      if (comma == View::npos) break;
      remaining.remove_prefix(comma + 1);
    }
  }
};

struct Change { uint8_t slot, position, size; };
struct Draft {
  char id[DRAFT_ID_LENGTH + 1]{};
  uint32_t generation{0}, epoch{0}, created{0};
  uint16_t rotation{0};
  uint8_t count{0};
  std::array<Change, MAX_CHANGES> changes{};
};

class Handler final : public esphome::web_server_idf::AsyncWebHandler {
  struct Upload final : esphome::web_server_idf::RequestBodyContext {
    explicit Upload(size_t size) : size(size) {}
    std::array<uint8_t, MAX_BODY> bytes{};
    size_t size, received{0};
  };

 public:
  explicit Handler(uint16_t port) : port_(port) {}

  bool canHandle(Request *request) const override {
    char path[Request::URL_BUF_SIZE];
    const auto url = request->url_to(path);
    return url == MCP_PATH.data() || url == DRAFT_PATH.data();
  }
  size_t maximumBodySize() const override { return MAX_BODY; }
  bool canReceiveBody(Request *request) override {
    if (!valid_origin(request)) {
      respond(request, "403 Forbidden");
      return false;
    }
    char path[Request::URL_BUF_SIZE];
    if (request->url_to(path) != MCP_PATH.data()) {
      respond(request, "405 Method Not Allowed");
      return false;
    }
    if (!has_json_media_type(request->get_header("Content-Type").value_or("")) ||
        request->contentLength() == 0 || request->contentLength() > MAX_BODY) {
      respond(request, "400 Bad Request");
      return false;
    }
    std::unique_ptr<Upload> upload(new (std::nothrow) Upload(request->contentLength()));
    if (!upload) { respond(request, "503 Service Unavailable"); return false; }
    request->set_body_context(std::move(upload));
    return true;
  }
  void handleBody(Request *request, uint8_t *data, size_t size, size_t index, size_t total) override {
    auto *body = static_cast<Upload *>(request->body_context());
    if (!body || !data || total != body->size || index != body->received ||
        size > body->size - body->received) return;
    std::memcpy(body->bytes.data() + body->received, data, size);
    body->received += size;
  }
  void handleRequest(Request *request) override {
    char path[Request::URL_BUF_SIZE];
    const auto url = request->url_to(path);
    const bool mcp = url == MCP_PATH.data();
    if (!valid_origin(request)) { respond(request, "403 Forbidden"); return; }
    auto &context = panel_config_http_context();
    if (!panel_config_http_context_ready() || reset::pending()) { respond(request, "503 Service Unavailable"); return; }
#ifdef USE_WEBSERVER_AUTH
    if (context.username && context.username[0] &&
        !request->authenticate(context.username, context.password)) {
      request->requestAuthentication();
      return;
    }
#endif
    ConfigurationBuffer buffer(context.allocate, context.release);
    auto *bytes = buffer.allocate(context.document_capacity);
    if (!bytes) { respond(request, "503 Service Unavailable"); return; }
    const auto loaded = context.transactions->load(bytes, context.document_capacity);
    Layout layout;
    if (loaded.dispatch != ConfigurationDispatchStatus::COMPLETED || !loaded.result.ok() ||
        !layout.load(bytes, loaded.result.document_size, loaded.result.document_version, context)) { respond(request, "503 Service Unavailable"); return; }
    layout.generation = loaded.result.generation;
    if (!layout.enabled) { draft_ = {}; respond(request, "403 Forbidden", "{\"error\":\"AI layout access is off\"}"); return; }
    const auto grid = current_grid();

    if (url == DRAFT_PATH.data() && request->method() == HTTP_GET) {
      const auto id = request->get_header("X-EspControl-Draft");
      if (!id || !draft_.count || !draft_id_matches(*id, draft_.id) || draft_.epoch != reset::epoch() ||
          draft_.generation != layout.generation || draft_.rotation != grid.rotation ||
          uint32_t(esphome::millis() - draft_.created) >= 900000) {
        respond(request, "404 Not Found");
        return;
      }
      respond(request, "200 OK", esphome::json::build_json([&](JsonObject root) {
        root["generation"] = draft_.generation;
        root["rotation"] = draft_.rotation;
        JsonArray rows = root["changes"].to<JsonArray>();
        for (size_t i = 0; i < draft_.count; ++i) {
          const auto &change = draft_.changes[i];
          JsonObject row = rows.add<JsonObject>();
          row["slot"] = change.slot; row["position"] = change.position;
          if (change.size) row["size"] = change.size;
        }
      }));
      return;
    }
    if (!mcp || request->method() != HTTP_POST) { respond(request, "405 Method Not Allowed"); return; }
    const auto version = request->get_header("MCP-Protocol-Version");
    if (version && !supported_version(*version)) { respond(request, "400 Bad Request"); return; }
    const auto *upload = static_cast<Upload *>(request->body_context());
    bool notification = false;
    std::string reply;
    const bool parsed = upload && upload->received == upload->size &&
        esphome::json::parse_json(upload->bytes.data(), upload->size, [&](JsonObject message) {
      const char *method = message["method"];
      const char *protocol = message["jsonrpc"];
      if (!method || !protocol || View(protocol) != "2.0") return false;
      const JsonVariantConst id = message["id"];
      if (id.isUnbound()) {
        notification = View(method).substr(0, 14) == "notifications/";
        return notification;
      }
      if (!id.is<const char *>() && !id.is<int64_t>() && !id.is<uint64_t>()) return false;
      reply = esphome::json::build_json([&](JsonObject root) {
        root["jsonrpc"] = "2.0";
        root["id"].set(id);
        if (!dispatch(root, method, message["params"], layout, grid)) {
          JsonObject error = root["error"].to<JsonObject>();
          error["code"] = -32601;
          error["message"] = "Method not found";
        }
      });
      return true;
    });
    if (!parsed) { respond(request, "400 Bad Request"); return; }
    if (notification) { respond(request, "202 Accepted"); return; }
    if (reply.empty() || reply == "{}") { respond(request, "503 Service Unavailable"); return; }
    respond(request, "200 OK", reply);
  }

 private:
  static bool supported_version(View version) {
    return version == "2025-11-25" || version == "2025-06-18" || version == "2025-03-26";
  }

  static bool valid_origin(Request *request) {
    if (request->get_header("Sec-Fetch-Site").value_or("") == "cross-site") return false;
    const auto origin = request->get_header("Origin");
    if (!origin) return true;
    const auto host = request->get_header("Host");
    return host && !host->empty() && (*origin == "http://" + *host || *origin == "https://" + *host);
  }

  static void respond(Request *request, const char *status, const std::string &body = "") {
    httpd_req_t *raw = *request;
    httpd_resp_set_type(raw, "application/json");
    httpd_resp_set_hdr(raw, "Cache-Control", "no-store");
    httpd_resp_set_status(raw, status);
    if (View(status).substr(0, 3) == "405") httpd_resp_set_hdr(raw, "Allow", "POST");
    httpd_resp_send(raw, body.data(), body.size());
  }

  bool dispatch(JsonObject response, View method, JsonVariantConst params, const Layout &layout, Grid grid) {
    if (method == "initialize") {
      JsonObject result = response["result"].to<JsonObject>();
      const char *version = params["protocolVersion"];
      result["protocolVersion"] = version && supported_version(version) ? version : "2025-11-25";
      JsonObject info = result["serverInfo"].to<JsonObject>();
      info["name"] = "espcontrol"; info["version"] = "0.1.0";
      result["capabilities"].to<JsonObject>()["tools"].to<JsonObject>();
      return true;
    }
    if (method == "ping") { response["result"].to<JsonObject>(); return true; }
    if (method == "tools/list") {
      JsonArray tools = response["result"].to<JsonObject>()["tools"].to<JsonArray>();
      JsonObject read = tools.add<JsonObject>();
      read["name"] = "espcontrol_read_layout";
      read["description"] = "Read named home-screen cards, their saved slots, and one-based cell positions.";
      read["inputSchema"].to<JsonObject>()["type"] = "object";
      read["annotations"].to<JsonObject>()["readOnlyHint"] = true;
      JsonObject draft = tools.add<JsonObject>();
      draft["name"] = "espcontrol_draft_layout";
      draft["description"] = "Propose moves or resizes. Return the review URL to the user to validate and apply in the display editor.";
      JsonObject schema = draft["inputSchema"].to<JsonObject>();
      schema["type"] = "object";
      schema["required"].to<JsonArray>().add("changes");
      JsonObject changes = schema["properties"].to<JsonObject>()["changes"].to<JsonObject>();
      changes["type"] = "array"; changes["minItems"] = 1; changes["maxItems"] = MAX_CHANGES;
      JsonObject item = changes["items"].to<JsonObject>();
      item["type"] = "object";
      JsonArray required = item["required"].to<JsonArray>();
      required.add("slot"); required.add("position");
      JsonObject fields = item["properties"].to<JsonObject>();
      for (const char *field : {"slot", "position", "size"}) {
        JsonObject info = fields[field].to<JsonObject>();
        info["type"] = "integer"; info["minimum"] = 1;
        info["maximum"] = View(field) == "size" ? 7 : 32;
      }
      fields["size"]["description"] = "Optional: 1 single, 2 tall, 3 wide, 4 large, 5 extra tall, 6 extra wide, 7 extra large.";
      return true;
    }
    if (method != "tools/call") return false;
    JsonObject result = response["result"].to<JsonObject>();
    JsonObject content = result["content"].to<JsonArray>().add<JsonObject>();
    content["type"] = "text";
    const char *name = params["name"];
    if (name && View(name) == "espcontrol_read_layout") {
      content["text"] = "See structuredContent for the saved home-screen layout.";
      JsonObject data = result["structuredContent"].to<JsonObject>();
      data["profile"] = std::string(layout.profile);
      data["defaultColumns"] = DEVICE_UI_LIMITS.grid_columns;
      data["configuredSlots"] = DEVICE_UI_LIMITS.slot_count;
      data["rotation"] = grid.rotation;
      data["columns"] = grid.columns;
      data["cells"] = grid.cells;
      JsonArray cards = data["cards"].to<JsonArray>();
      layout.visit(grid.cells, [&](unsigned slot, unsigned position, View size, const Layout::Card &source) {
        // Decode only bounded records and never export entity URLs, options or secrets.
        std::array<char, 256> scratch{};
        View label = source.value, type = source.type;
        if (!layout.v2) {
          panel_config_projection_detail::Fields fields;
          const bool decoded = panel_config_projection_detail::raw_fields(source.value, false, false,
              scratch.data(), scratch.size(), &fields);
          label = decoded ? fields[1] : View{};
          type = decoded ? fields[6] : View{};
        }
        if (type == "wifi_qr" || type == "wifi_qr_card") label = "Wi-Fi Sharing";
        JsonObject card = cards.add<JsonObject>();
        card["slot"] = slot;
        card["position"] = position;
        card["sizeToken"] = std::string(size);
        card["label"] = label.empty() ? "Card " + std::to_string(slot) : std::string(label);
        card["type"] = std::string(type.empty() ? "switch" : type);
      });
    } else if (name && View(name) == "espcontrol_draft_layout" &&
               stage(layout, grid, params["arguments"]["changes"].as<JsonArrayConst>())) {
      char address[esphome::network::IP_ADDRESS_BUFFER_SIZE];
      const auto ip = esphome::network::get_ip_addresses()[0].str_to(address);
      std::string link = std::string("http://") + ip;
      if (port_ != 80) link += ":" + std::to_string(port_);
      link += std::string("/?espcontrol=") + draft_.id;
      result["structuredContent"].to<JsonObject>()["reviewUrl"] = link;
      content["text"] = "Review and apply on the display: " + link;
    } else {
      result["isError"] = true;
      content["text"] = "Unknown tool or invalid changes. Use existing card slots and valid cell positions.";
    }
    return true;
  }

  bool stage(const Layout &layout, Grid grid, JsonArrayConst changes) {
    if (!changes.size() || changes.size() > MAX_CHANGES) return false;
    Draft pending;
    pending.generation = layout.generation;
    pending.epoch = reset::epoch();
    pending.created = esphome::millis();
    pending.rotation = grid.rotation;
    uint32_t slots = 0;
    layout.visit(grid.cells, [&](unsigned slot, unsigned, View, const Layout::Card &) {
      slots |= uint32_t{1} << (slot - 1);
    });
    for (JsonVariantConst row : changes) {
      if (!row["slot"].is<unsigned>() || !row["position"].is<unsigned>() ||
          (!row["size"].isNull() && !row["size"].is<unsigned>())) return false;
      const unsigned slot = row["slot"], position = row["position"], size = row["size"] | 0u;
      if (!slot || slot > 32 || !(slots & (uint32_t{1} << (slot - 1))) ||
          !position || position > grid.cells || size > 7 || (size == 0 && !row["size"].isNull())) return false;
      pending.changes[pending.count++] = {uint8_t(slot), uint8_t(position), uint8_t(size)};
    }
    random_hex(pending.id);
    draft_ = pending;
    return true;
  }

  const uint16_t port_;
  Draft draft_;
};

inline void register_endpoint(esphome::web_server_idf::AsyncWebServer &server) {
  static bool registered = false;
  if (!registered) { server.addHandler(new Handler(server.get_port())); registered = true; }
}
}  // namespace espcontrol::mcp
#endif
