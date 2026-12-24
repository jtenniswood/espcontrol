#pragma once

#include "power_flow_model.h"
#include "power_colors.h"
#include "display_color.h"

namespace espcontrol::power {

// The first four indices match Node. These are the only values sent to the UI.
enum Summary : uint8_t { SOLAR, HOME, GRID, BATTERY, COST, SELF, CARBON, WATER, GAS };
inline uint8_t summary_index(std::string_view key) {
  constexpr std::string_view keys[] = {"solar","home","grid","battery","cost","self","carbon","water","gas"};
  for (uint8_t i = 0; i < 9; ++i) if (key == keys[i]) return i;
  return HOME;
}
// Keep the chosen hue when a theme change puts it too close to the surface.
// This runs on initial paint and theme changes, never on animation frames.
inline uint32_t accent(uint32_t chosen, uint32_t surface, uint32_t neutral) {
  if (chosen == NEUTRAL) return neutral;
  const auto bg = display_relative_luminance(surface);
  const auto target = bg < 179000 ? 255u : 0u;
  for (unsigned amount = 0; amount < 10; ++amount) {
    const auto blend = [&](unsigned channel) {
      return ((channel & 255) * (10-amount) + target * amount + 5) / 10;
    };
    const uint32_t color = (blend(chosen >> 16) << 16) | (blend(chosen >> 8) << 8) | blend(chosen);
    const auto fg = display_relative_luminance(color);
    if ((std::max(bg,fg) + 50000) * 2 >= (std::min(bg,fg) + 50000) * 9) return color;
  }
  return target ? 0xFFFFFF : 0;
}

inline const char *format_watts(Reading r, char *text, size_t size) {
  if (!r.valid()) { std::snprintf(text, size, "--"); return ""; }
  const double watts = std::abs(r.value);
  if (watts < 1000) {
    std::snprintf(text, size, "%ld", std::lround(watts));
    return "W";
  }
  std::snprintf(text, size, "%.2f", watts / 1000);
  size_t n = std::strlen(text);
  while (n && text[n-1] == '0') text[--n] = 0;
  if (n && text[n-1] == '.') text[n-1] = 0;
  return "kW";
}

// Version 1 uses positional decimal fields. Missing measurements are empty,
// never inferred as zero. A partial or newer frame cannot shift the channels.
template<size_t N>
inline std::array<std::string_view,N> fields(std::string_view frame) {
  std::array<std::string_view,N> result{};
  if (frame.substr(0,2) != "1,") return {};
  frame.remove_prefix(2);
  for (size_t i = 0; i < N; ++i) {
    auto end = frame.find(',');
    if ((end == frame.npos) != (i == N-1)) return {};
    result[i] = frame.substr(0,end);
    if (end != frame.npos) frame.remove_prefix(end+1);
  }
  return result;
}
inline Reading metric(std::string_view field, bool signed_value = false) {
  auto r = parse_number(field);
  return r.valid() && (signed_value || r.value >= 0) && std::abs(r.value) < 1e8 ? r : Reading{};
}
inline bool currency_code(std::string_view code) {
  return code.size() == 3 && std::all_of(code.begin(),code.end(),[](char c){return c >= 'A' && c <= 'Z';});
}
// Keep the dashboard tile and Today view on the same pricing rules.
inline Reading net_cost(const std::array<std::string_view,5> &cost) {
  const auto buy = metric(cost[1], true), sell = metric(cost[2], true);
  if (!currency_code(cost[0]) || !buy.valid() || !sell.valid()) return {};
  return {buy.value - sell.value, ReadingValidity::VALID};
}
struct EnergyReport {
  struct Item {
    const char *name;
    Summary summary;
    double value;
  };
  std::array<Item,4> items{};
  size_t count = 0;
  char currency[4]{};
};
inline Reading daily_metric(size_t i, std::string_view field) {
  return i == 6 ? parse_soc(field,"%") : metric(field);
}
inline void decode_report(EnergyReport &report, std::string_view day, std::string_view cost) {
  const auto d = fields<10>(day);
  const auto c = fields<5>(cost);
  report.count = 0;
  const auto add = [&](const char *name, Summary summary, Reading value) {
    if (value.valid() && report.count < report.items.size())
      report.items[report.count++] = {name, summary, value.value};
  };
  add("Home", HOME, daily_metric(0,d[0]));
  add("Solar", SOLAR, daily_metric(1,d[1]));
  add("Self-supply", SELF, daily_metric(6,d[6]));
  const auto net = net_cost(c);
  if (net.valid()) {
    std::memcpy(report.currency,c[0].data(),3);
    add("Net cost", COST, net);
  }
  // Fill gaps only with measured totals. Never turn missing data into zero.
  if (report.count == report.items.size()) return;
  add("Imported", GRID, daily_metric(2,d[2]));
  add("Exported", GRID, daily_metric(3,d[3]));
  add("Charged", BATTERY, daily_metric(4,d[4]));
  add("Discharged", BATTERY, daily_metric(5,d[5]));
  add("Low-carbon", CARBON, daily_metric(7,d[7]));
  add("Water", WATER, daily_metric(8,d[8]));
  add("Gas", GAS, daily_metric(9,d[9]));
}
inline Calculation decode_live(std::string_view frame, Reading &soc) {
  const auto f = fields<6>(frame);
  const auto mask = parse_number(f[5]);
  soc = {};
  if (!mask.valid() || mask.value < 2 || mask.value > 15 || mask.value != std::floor(mask.value)) return {};
  const auto installed = static_cast<uint8_t>(mask.value);
  if (installed & component_bit(Node::BATTERY)) soc = parse_soc(f[4],"%");
  std::array<Reading,4> nodes{};
  for (size_t i=0; i<4; ++i) nodes[i] = parse_power(f[i],"W",static_cast<Node>(i));
  return calculate(nodes,{}, {installed,installed});
}
}  // namespace espcontrol::power
