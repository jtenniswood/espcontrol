#include "light_ui_state_inbox.h"

#include <cassert>
#include <memory>

using espcontrol::LightUiPower;
using espcontrol::LightUiState;
using espcontrol::LightUiStateInbox;

int main() {
  auto card = std::make_shared<LightUiStateInbox>();
  std::weak_ptr<LightUiStateInbox> producer = card;
  card->publish(&LightUiState::brightness, 90);
  card->publish(&LightUiState::kelvin, 3500);
  card->publish(&LightUiState::brightness, 0);
  card->publish(&LightUiState::power, LightUiPower{false, false});
  card->publish(&LightUiState::rgb_palette, false);
  card->publish(&LightUiState::friendly_name, std::string("A light"));
  const auto changed = card->take();
  assert(changed.brightness == 0 && changed.kelvin == 3500);
  assert(changed.power && !changed.power->available && !changed.power->on);
  assert(changed.rgb_palette == false && changed.friendly_name == "A light");
  const auto drained = card->take();
  assert(!drained.brightness && !drained.kelvin && !drained.power && !drained.rgb_palette);

  // A late update from the old subscription cannot reach the replacement.
  card.reset();
  auto replacement = std::make_unique<LightUiStateInbox>();
  assert(producer.expired());
  assert(!replacement->take().brightness);
}
