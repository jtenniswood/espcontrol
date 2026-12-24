#pragma once

#include "page_entity_state_runtime.h"
#include "power_summary.h"

namespace espcontrol::pages {
// A view into the prepared page arena or the open modal's owned configuration.
inline std::string_view energy_frame(PageEntityStateRuntime &graph, ConfigurationHandle handle,
                                     std::string_view entity, const char *key) {
  const auto frame = graph.read_attribute(handle, entity, key);
  return frame.status == PageEntityStatus::AVAILABLE ? frame.value : std::string_view{};
}

struct PowerSources {
  std::array<std::string_view, 4> meters; // Solar, Home, Grid, Battery
  power::Polarity polarity;
  uint8_t installed;
};

inline power::Reading read_power_measurement(PageEntityStateRuntime &graph, ConfigurationHandle handle,
                                              std::string_view entity, power::Node node, bool soc = false) {
  if (entity.empty()) return {};
  const auto state = graph.read_attribute(handle, entity, "");
  const auto unit = graph.read_attribute(handle, entity, "unit_of_measurement");
  if (state.status != PageEntityStatus::AVAILABLE || unit.status != PageEntityStatus::AVAILABLE)
    return {0, power::ReadingValidity::UNAVAILABLE};
  return soc ? power::parse_soc(state.value, unit.value) : power::parse_power(state.value, unit.value, node);
}

inline power::Calculation read_power_flow(PageEntityStateRuntime &graph, ConfigurationHandle handle,
                                           const PowerSources &sources) {
  std::array<power::Reading, 4> readings{};
  uint8_t configured = 0;
  for (size_t i = 0; i < readings.size(); ++i) {
    if (!(sources.installed & (1u << i)) || sources.meters[i].empty()) continue;
    configured |= 1u << i;
    readings[i] = read_power_measurement(graph, handle, sources.meters[i], static_cast<power::Node>(i));
  }
  return power::calculate(readings, sources.polarity, {sources.installed, configured});
}
}  // namespace espcontrol::pages
