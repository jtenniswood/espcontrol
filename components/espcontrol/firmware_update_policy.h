#pragma once

#include <array>
#include <charconv>
#include <string_view>

#include <cstdint>

namespace espcontrol::firmware {

struct ReleaseVersion {
  std::array<unsigned, 3> version{};
  uint64_t sequence{0};
  bool prerelease{false};
};

inline bool parse_release_version(std::string_view text, ReleaseVersion &release) {
  if (text.substr(0, 1) != "v") return false;
  text.remove_prefix(1);
  const auto read_number = [&text](auto &number) {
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
  constexpr std::string_view beta_prefix = "-beta.";
  constexpr std::string_view nightly_prefix = "-nightly.";
  if (text.substr(0, beta_prefix.size()) == beta_prefix) text.remove_prefix(beta_prefix.size());
  else if (text.substr(0, nightly_prefix.size()) == nightly_prefix) text.remove_prefix(nightly_prefix.size());
  else return false;
  release.prerelease = true;
  return read_number(release.sequence) && text.empty();
}

inline bool is_upgrade(std::string_view current, std::string_view target) {
  ReleaseVersion from;
  ReleaseVersion to;
  if (!parse_release_version(current, from) || !parse_release_version(target, to))
    return false;
  if (from.version != to.version) return to.version > from.version;
  if (from.prerelease != to.prerelease) return from.prerelease;
  return from.prerelease && to.sequence > from.sequence;
}

inline bool can_install_release(std::string_view current, std::string_view target, bool manual) {
  if (manual && (current == "dev" || current.substr(0, 4) == "dev-")) {
    ReleaseVersion release;
    return parse_release_version(target, release);
  }
  return is_upgrade(current, target);
}

}  // namespace espcontrol::firmware
