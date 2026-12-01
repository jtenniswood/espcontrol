#pragma once

#include <string>

// Small and Medium default to 60% and 80% of the base radius.
// Presets can override the panel defaults. Round smaller presets to the
// same whole pixels in firmware and the setup preview.
inline int card_curve_radius(int base_radius, const std::string &preset,
                             int small_radius = -1, int medium_radius = -1, int large_radius = -1) {
  if (preset == "Small") return small_radius >= 0 ? small_radius : (base_radius * 3 + 2) / 5;
  if (preset == "Large") return large_radius >= 0 ? large_radius : base_radius;
  return medium_radius >= 0 ? medium_radius : (base_radius * 4 + 2) / 5;
}
