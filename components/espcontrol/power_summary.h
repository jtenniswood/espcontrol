#pragma once

#include "power_flow_model.h"

namespace espcontrol::power {

// The first four indices match Node. These are the only values sent to the UI.
enum Summary : uint8_t { SOLAR, HOME, GRID, BATTERY, COST, SELF, CARBON, WATER, GAS };
inline uint8_t summary_index(std::string_view key) {
  constexpr std::string_view keys[] = {"solar","home","grid","battery","cost","self","carbon","water","gas"};
  for (uint8_t i = 0; i < 9; ++i) if (key == keys[i]) return i;
  return HOME;
}
inline uint32_t accent(uint8_t index, bool dark) {
  constexpr uint32_t night[] = {0xFFB74D,0xB9AAFF,0x72B9FF,0x5FD4BD,0xFF98B9,0x95DA80,0x95DA80,0x55D5EF,0xFF956E};
  constexpr uint32_t day[] = {0xAB5900,0x6647BC,0x226DAE,0x007764,0xAE3563,0x397327,0x397327,0x00758A,0xAE4019};
  return (dark ? night : day)[index < 9 ? index : static_cast<uint8_t>(HOME)];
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
struct EnergyReport {
  // Home, solar, import, export, charge, discharge, self, low carbon, water, gas.
  std::array<Reading,10> today{};
  std::array<Reading,14> week{}; // Home and solar pairs, oldest first.
  std::array<Reading,4> cost{};  // Import, export credit, avoided spend, yesterday net.
  char currency[4]{};
};
inline Reading daily_metric(size_t i, std::string_view field) {
  return i == 6 ? parse_soc(field,"%") : metric(field);
}
inline void decode_report(EnergyReport &report, std::string_view day, std::string_view week, std::string_view cost) {
  const auto d = fields<10>(day);
  const auto w = fields<14>(week);
  const auto c = fields<5>(cost);
  for (size_t i=0; i<d.size(); ++i) report.today[i] = daily_metric(i,d[i]);
  for (size_t i=0; i<w.size(); ++i) report.week[i] = metric(w[i]);
  const bool priced = currency_code(c[0]);
  if (priced) std::memcpy(report.currency,c[0].data(),3);
  else report.currency[0] = 0;
  for (size_t i=0; i<4; ++i) report.cost[i] = priced ? metric(c[i+1],true) : Reading{};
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
