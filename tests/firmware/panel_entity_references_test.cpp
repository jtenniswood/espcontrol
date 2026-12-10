#include <cassert>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "panel_config_representation.h"
#include "panel_entity_references.h"

using namespace espcontrol::configuration;

int main() {
  std::vector<uint8_t> flat(4096);
  PanelConfigWriter writer(flat.data(), flat.size());
  assert(writer.begin() == PanelConfigStatus::OK);
  auto bytes = [](const char *str) { return reinterpret_cast<const uint8_t *>(str); };
  assert(writer.append_device_profile(bytes("test-profile"), 12) == PanelConfigStatus::OK);
  const std::string folder = ";Kitchen;Auto;Auto;binary_sensor.cooking;;subpage;;";
  assert(writer.append_button(1, bytes(folder.c_str()), folder.size()) == PanelConfigStatus::OK);
  const std::string children = "~B,1|S,sensor.oven,Temperature,Auto,Auto,,C,1,";
  assert(writer.append_subpage(1, bytes(children.c_str()), children.size()) == PanelConfigStatus::OK);
  const std::string webhook = "https://lan.invalid/private;Webhook;Auto;Auto;;;webhook;;";
  assert(writer.append_button(2, bytes(webhook.c_str()), webhook.size()) == PanelConfigStatus::OK);
  const std::string action = "scene.dinner;Dinner;Auto;Auto;scene.turn_on;;action;;";
  assert(writer.append_button(3, bytes(action.c_str()), action.size()) == PanelConfigStatus::OK);
  size_t size = 0;
  assert(writer.finish(&size) == PanelConfigStatus::OK);

  const auto allocate = [](size_t n) { return static_cast<uint8_t *>(std::malloc(n)); };
  const auto release = [](uint8_t *p) { std::free(p); };
  PanelConfigRepresentation graph(allocate, release);
  assert(graph.convert(1, 2, flat.data(), size, PANEL_CONFIG_V2_HTTP_MAX_BYTES) ==
      PanelConfigRepresentationStatus::OK);
  PanelConfigV2Reader reader(graph.data(), graph.size());
  size_t workspace = 0;
  assert(reader.workspace_bytes(&workspace) == PanelConfigStatus::OK);
  std::vector<uint64_t> index((workspace + 7) / 8);
  assert(reader.validate(index.data(), index.size() * 8) == PanelConfigStatus::OK);
  std::set<std::string> found;
  assert(visit_panel_entity_references(reader, [&](uint16_t page, uint16_t card, uint16_t slot,
      std::string_view label, std::string_view field, std::string_view entity) {
    assert(card);
    assert((page == 0 && slot == 1 && label == "Kitchen" && field == "sensor") ||
        (page != 0 && slot == 1 && label == "Temperature" && field == "entity") ||
        (page == 0 && slot == 3 && label == "Dinner" && field == "entity"));
    found.emplace(entity);
    return true;
  }));
  assert((found == std::set<std::string>{"binary_sensor.cooking", "scene.dinner", "sensor.oven"}));
  assert(!is_ha_reference("https://lan.invalid/private"));
  assert(!is_ha_reference("..") && !is_ha_reference("sensor."));
}
