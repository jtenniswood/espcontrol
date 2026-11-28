#pragma once

#include <cstdint>
#include <string>

#include "display_command_queue.h"

namespace espcontrol {

enum class LightUiActionKind : uint8_t {
  POWER,
  BRIGHTNESS,
  TEMPERATURE,
  RGB,
};

struct LightUiAction {
  LightUiActionKind kind{};
  std::string entity_id;
  int value{0};
  int min_kelvin{0};
  int max_kelvin{0};
};

using LightUiActionQueue = DisplayCommandQueue<LightUiAction, 8>;

#ifdef USE_ESPCONTROL_LIGHT_UI_ACTIONS
inline LightUiActionQueue &light_ui_actions() {
  static LightUiActionQueue queue;
  return queue;
}
#endif

}  // namespace espcontrol
