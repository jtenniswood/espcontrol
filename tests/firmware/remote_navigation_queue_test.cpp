#include "remote_navigation_queue.h"
#include "light_ui_action_queue.h"

#include <cassert>
#include <vector>

int main() {
  espcontrol::RemoteNavigationQueue queue;
  std::vector<int> events;
  assert(!queue.take().apply);

  for (std::size_t i = 0; i < queue.CAPACITY; ++i) {
    assert(queue.post({
        [&, i] { events.push_back(static_cast<int>(i)); return i != 1; },
        [&, i] { events.push_back(10 + static_cast<int>(i)); },
    }));
  }
  assert(!queue.post({[] { return true; }, {}}));
  assert(events.empty());

  // Make one slot available and wrap the next command to the head.
  assert(queue.take().apply());
  assert(queue.post({[&] { events.push_back(8); return true; }, {}}));
  for (auto command = queue.take(); command.apply; command = queue.take()) {
    if (command.apply() && command.on_success) command.on_success();
  }
  assert((events == std::vector<int>{0, 1, 2, 12, 3, 13, 4, 14, 5, 15, 6, 16, 7, 17, 8}));

  assert(queue.post({[] { assert(false); return false; }, {}}));
  queue.close();
  assert(!queue.take().apply);
  assert(!queue.post({[] { return true; }, {}}));

  using espcontrol::LightUiActionKind;
  espcontrol::LightUiActionQueue light_actions;
  std::string entity_id = "light.living_room";
  assert(light_actions.post({LightUiActionKind::BRIGHTNESS, entity_id, 0}));
  assert(light_actions.post({LightUiActionKind::TEMPERATURE, entity_id, 55, 2700, 6500}));
  assert(light_actions.post({LightUiActionKind::POWER, entity_id, 1}));
  entity_id.clear();
  const auto brightness = light_actions.take();
  assert(brightness.kind == LightUiActionKind::BRIGHTNESS && brightness.value == 0);
  assert(brightness.entity_id == "light.living_room");
  const auto temperature = light_actions.take();
  assert(temperature.kind == LightUiActionKind::TEMPERATURE && temperature.value == 55);
  assert(temperature.min_kelvin == 2700 && temperature.max_kelvin == 6500);
  const auto power = light_actions.take();
  assert(power.kind == LightUiActionKind::POWER && power.value == 1);
  assert(light_actions.take().entity_id.empty());
}
