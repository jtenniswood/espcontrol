#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <utility>
using gpio_num_t = int;
constexpr int GPIO_MODE_INPUT = 0, GPIO_MODE_OUTPUT = 1;
constexpr int GPIO_PULLUP_ONLY = 1, GPIO_PULLDOWN_ONLY = 2;
inline std::array<int, 32> pulls{};
inline std::array<int, 32> levels{}, directions{};
inline std::vector<std::pair<char, int>> gpio_calls;
inline bool gpio_failure = false;
inline int gpio_set_level(int pin, int level) { gpio_calls.push_back({'L', pin}); if (gpio_failure) return 1; levels[pin] = level; return 0; }
inline int gpio_set_direction(int pin, int direction) { gpio_calls.push_back({'D', pin}); if (gpio_failure) return 1; directions[pin] = direction; return 0; }
inline int gpio_set_pull_mode(int pin, int pull) { pulls[pin] = pull; return 0; }
constexpr int GPIO_PULLUP_ENABLE = 1, GPIO_PULLDOWN_ENABLE = 1;
constexpr int GPIO_PULLUP_DISABLE = 0, GPIO_PULLDOWN_DISABLE = 0;
struct gpio_config_t {
  uint64_t pin_bit_mask;
  int mode, pull_up_en, pull_down_en;
};
inline int gpio_config(const gpio_config_t *config) {
  for (std::size_t pin = 0; pin < directions.size(); ++pin) {
    if (config->pin_bit_mask != (uint64_t{1} << pin)) continue;
    pulls[pin] = config->pull_up_en ? GPIO_PULLUP_ONLY : GPIO_PULLDOWN_ONLY;
    gpio_calls.push_back({'C', static_cast<int>(pin)});
    if (gpio_failure) return 1;
    directions[pin] = config->mode;
    return 0;
  }
  return 1;
}
