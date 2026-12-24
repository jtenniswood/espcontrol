#pragma once

#include "power_flow_model.h"

namespace espcontrol::power {
// Test fixture for replaying separate state and unit events.
struct Model {
  std::array<Reading, 4> readings{};
  Reading battery_soc{};
  Polarity polarity{};
  Capabilities capabilities{};
  Calculation calculation{};

  void set_power(Node node, std::string_view state, std::string_view unit) {
    readings[static_cast<size_t>(node)] = parse_power(state, unit, node);
    calculation = calculate(readings, polarity, capabilities);
  }
  void set_soc(std::string_view state, std::string_view unit) {
    battery_soc = parse_soc(state, unit);
  }
  void set_polarity(Polarity value) {
    polarity = value;
    calculation = calculate(readings, polarity, capabilities);
  }
  void set_capabilities(Capabilities value) {
    value.installed = (value.installed & ALL_COMPONENTS) | component_bit(Node::HOME);
    value.configured &= value.installed;
    const uint8_t changed = (capabilities.installed ^ value.installed) |
                            (capabilities.configured ^ value.configured);
    for (size_t i = 0; i < readings.size(); ++i) if (changed & (1u << i)) readings[i] = {};
    if (changed & component_bit(Node::BATTERY)) battery_soc = {};
    capabilities = value;
    calculation = calculate(readings, polarity, capabilities);
  }
  // The card owner clears retained readings on disconnect before replay/rebind.
  void invalidate() {
    readings = {};
    battery_soc = {};
    calculation = calculate(readings, polarity, capabilities);
  }
};

// One simulated snapshot. Separate state/unit arrivals never assume watts or
// turn missing data into zero. Retained HA subscriptions supply both channels.
struct CardData {
  Model model;
  std::array<std::string, 5> states{};
  std::array<std::string, 5> units{};
  void apply(size_t index) {
    if (index < 4) model.set_power(static_cast<Node>(index), states[index], units[index]);
    else model.set_soc(states[index], units[index]);
  }
  void state(size_t index, std::string_view value) {
    if (index >= states.size()) return;
    states[index] = value.size() <= 64 ? std::string(value) : "invalid";
    apply(index);
  }
  void unit(size_t index, std::string_view value) {
    if (index >= units.size()) return;
    units[index] = value.size() <= 8 ? std::string(value) : "invalid";
    apply(index);
  }
  void disconnect() {
    states = {};
    units = {};
    model.invalidate();
  }
};
} // namespace espcontrol::power
