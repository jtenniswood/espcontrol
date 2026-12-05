#include <cassert>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "panel_config_representation.h"
#include "panel_entity_references.h"

using namespace espcontrol::configuration;

static void check_nested_path() {
  using Kind = PanelConfigV2Kind;
  std::array<uint8_t, 4096> bytes{};
  std::array<uint64_t, 512> workspace{};
  PanelConfigV2Writer writer(bytes.data(), bytes.size());
  assert(writer.begin() == PanelConfigStatus::OK);
  auto append = [&](const PanelConfigV2Record &record) {
    assert(writer.append(record) == PanelConfigStatus::OK);
  };
  PanelConfigV2Record profile;
  profile.text = "test-profile";
  append(profile);
  for (const auto &record : std::array<PanelConfigV2Record, 3>{
      PanelConfigV2Record{Kind::PAGE, 0, PANEL_CONFIG_V2_NO_ID, PANEL_CONFIG_V2_NO_ID},
      PanelConfigV2Record{Kind::PAGE, 12, 0, 81},
      PanelConfigV2Record{Kind::PAGE, 41, 12, 94},
  }) append(record);
  PanelConfigV2Record name{Kind::STRING, 20};
  name.text = "Kitchen";
  append(name);
  PanelConfigV2Record outer{Kind::CARD, 81, 0, 3};
  outer.fields[size_t(PanelConfigV2Field::LABEL)] = 20;
  outer.field_mask = 1 << size_t(PanelConfigV2Field::LABEL);
  append(outer);
  append(PanelConfigV2Record{Kind::CARD, 94, 12, 7});

  size_t size = 0;
  assert(writer.finish(workspace.data(), sizeof(workspace), &size) == PanelConfigStatus::OK);
  PanelConfigV2Reader reader(bytes.data(), size);
  assert(reader.validate(workspace.data(), sizeof(workspace)) == PanelConfigStatus::OK);
  const auto path = panel_entity_reference_path(reader, 41);
  assert(path.folder_count == 2);
  assert(path.folders[0].label.empty() && path.folders[0].slot == 7);
  assert(path.folders[1].label == "Kitchen" && path.folders[1].slot == 3);
}

int main() {
  check_nested_path();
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
  const std::string action = "script.dinner;Dinner;Auto;Auto;script.turn_on;;action;;state_entity=sensor.kitchen";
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
    assert(card && (slot == 1 || slot == 3));
    const auto path = panel_entity_reference_path(reader, page);
    if (label == "Dinner") {
      assert(page == 0 && slot == 3 && path.folder_count == 0);
      assert((field == "entity" && entity == "script.dinner") ||
          (field == "action_state" && entity == "sensor.kitchen"));
    } else if (page == 0) {
      assert(label == "Kitchen" && field == "sensor" && path.folder_count == 0);
    } else {
      assert(label == "Temperature" && field == "entity" && path.folder_count == 1);
      assert(path.folders[0].label == "Kitchen" && path.folders[0].slot == 1);
    }
    found.emplace(entity);
    return true;
  }));
  assert((found == std::set<std::string>{"binary_sensor.cooking", "sensor.oven", "script.dinner", "sensor.kitchen"}));
  assert(!is_ha_reference("https://lan.invalid/private"));
  assert(!is_ha_reference("..") && !is_ha_reference("sensor."));
}
