#pragma once

#include <array>
#include <charconv>
#include <string_view>

#include "config_field_decode.h"
#include "panel_config_document.h"

namespace espcontrol::firmware {

struct ReleaseVersion {
  std::array<unsigned, 3> version{};
  unsigned beta{0};
  bool prerelease{false};
};

inline bool parse_release_version(std::string_view text, ReleaseVersion &release) {
  if (text.substr(0, 1) != "v") return false;
  text.remove_prefix(1);
  const auto read_number = [&text](unsigned &number) {
    if (text.empty()) return false;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), number);
    if (result.ec != std::errc{}) return false;
    text.remove_prefix(result.ptr - text.data());
    return true;
  };
  for (unsigned i = 0; i < release.version.size(); ++i) {
    if (i != 0) {
      if (text.substr(0, 1) != ".") return false;
      text.remove_prefix(1);
    }
    if (!read_number(release.version[i])) return false;
  }
  if (text.empty()) return true;
  if (text.substr(0, 6) != "-beta.") return false;
  text.remove_prefix(6);
  release.prerelease = true;
  return read_number(release.beta) && text.empty();
}

inline bool is_upgrade(std::string_view current, std::string_view target) {
  ReleaseVersion from;
  ReleaseVersion to;
  if (!parse_release_version(current, from) || !parse_release_version(target, to))
    return false;
  if (from.version != to.version) return to.version > from.version;
  if (from.prerelease != to.prerelease) return from.prerelease;
  return from.prerelease && to.beta > from.beta;
}

inline std::string_view saved_field(std::string_view row, char separator, unsigned index) {
  while (index-- > 0) {
    const auto next = row.find(separator);
    if (next == std::string_view::npos) return {};
    row.remove_prefix(next + 1);
  }
  return row.substr(0, row.find(separator));
}

// The v2.16 Stable baseline reads only the flat, v1 document and predates
// the Flights card. Refuse a switch when either would lose a saved layout.
inline bool stable_layout_supported(const uint8_t *document, size_t size) {
  using namespace configuration;
  PanelConfigReader reader(document, size);
  if (reader.begin() != PanelConfigStatus::OK) return false;
  PanelConfigRecord record;
  PanelConfigStatus result;
  while ((result = reader.next(&record)) == PanelConfigStatus::OK) {
    if (record.type != PanelConfigRecordType::BUTTON &&
        record.type != PanelConfigRecordType::SUBPAGE) continue;
    std::string_view value(reinterpret_cast<const char *>(record.value), record.value_size);
    const bool compact = !value.empty() && value.front() == '~';
    if (record.type == PanelConfigRecordType::BUTTON) {
      const auto type = saved_field(value, compact ? ',' : ';', 6);
      if (type == "flights" ||
          (compact && type.find('%') != type.npos && decode_compact_field(std::string(type)) == "flights"))
        return false;
      continue;
    }
    // The first segment stores slot order; the remaining segments are cards.
    for (auto next = value.find('|'); next != value.npos; next = value.find('|')) {
      value.remove_prefix(next + 1);
      const auto card = value.substr(0, value.find('|'));
      const auto type = saved_field(card, compact ? ',' : ':', compact ? 0 : 6);
      if (type == "flights" || (compact && type == "FL")) return false;
    }
  }
  return result == PanelConfigStatus::END;
}

}  // namespace espcontrol::firmware
