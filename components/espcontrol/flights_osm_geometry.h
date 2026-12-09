#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace espcontrol::flights_radar::osm {
constexpr int SIDE = 480;
constexpr int TILE = 256;
constexpr int CACHE_GRID = 4;

struct Center {
  double latitude{}, longitude{};
  bool operator==(const Center& other) const {
    return latitude == other.latitude && longitude == other.longitude;
  }
};

inline bool coordinate(std::string_view value, double limit, double& result) {
  if (value.empty() || value.size() >= 32) return false;
  char buffer[32]{};
  std::memcpy(buffer, value.data(), value.size());
  char* end = nullptr;
  result = std::strtod(buffer, &end);
  return end == buffer + value.size() && std::isfinite(result) && std::abs(result) <= limit;
}

struct Tile {
  int zoom, x, y;
  // A single viewport spans at most four consecutive columns and rows.
  int slot() const { return (y % CACHE_GRID) * CACHE_GRID + x % CACHE_GRID; }
};

struct Viewport {
  int zoom{}, first_x{}, first_y{}, last_x{}, last_y{};
  double left{}, top{}, step{};

  // Use a native raster zoom near the panel resolution, then crop to the
  // exact 50 km footprint. A rounded zoom alone changes the aircraft scale.
  bool init(Center home) {
    constexpr double pi = 3.14159265358979323846;
    if (!(std::abs(home.latitude) <= 85 && std::abs(home.longitude) <= 180)) return false;
    const double phi = home.latitude * pi / 180;
    const double circumference = 40075.016686 * std::cos(phi);
    zoom = static_cast<int>(std::lround(std::log2(SIDE * circumference / (50.0 * TILE))));
    const double world = TILE * (1 << zoom);
    const double span = world * 50.0 / circumference;
    left = world * (home.longitude + 180) / 360 - span / 2;
    top = world * (1 - std::asinh(std::tan(phi)) / pi) / 2 - span / 2;
    if (top < 0 || top + span > world) return false;
    step = span / SIDE;
    first_x = column(0);
    first_y = row(0);
    last_x = column(SIDE - 1);
    last_y = row(SIDE - 1);
    return last_x - first_x < CACHE_GRID && last_y - first_y < CACHE_GRID;
  }
  int column(int x) const { return static_cast<int>(std::floor((left + (x + 0.5) * step) / TILE)); }
  int row(int y) const { return static_cast<int>(std::floor((top + (y + 0.5) * step) / TILE)); }
  Tile tile(int x, int y) const { return {zoom, (x + (1 << zoom)) % (1 << zoom), y}; }
};

// Dark, low-saturation road map. Combine the hue, saturation and brightness
// transforms into a fixed-point matrix for the S3.
inline uint16_t dark_pixel(const uint8_t* rgb) {
  auto ink = [](int c) { return std::clamp(510 - (9 * c + 2) / 5, 0, 255); };
  const int r = ink(rgb[0]), g = ink(rgb[1]), b = ink(rgb[2]);
  const int red = std::max(0, 2 * r + 177 * g - b) >> 8;
  const int green = (46 * r + 111 * g + 22 * b) >> 8;
  const int blue = std::max(0, 63 * r + 151 * g - 35 * b) >> 8;
  return static_cast<uint16_t>(((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3));
}

inline uint16_t blend(uint16_t a, uint16_t b, unsigned weight) {
  const uint32_t first = (a | (uint32_t(a) << 16)) & 0x07e0f81f;
  const uint32_t second = (b | (uint32_t(b) << 16)) & 0x07e0f81f;
  const uint32_t mix = ((first * (32 - weight) + second * weight) >> 5) & 0x07e0f81f;
  return static_cast<uint16_t>(mix | (mix >> 16));
}

// Only retain one decoded tile. Interpolate within its edges, placing all
// samples in the shared map's coordinate system, including across longitude 180.
inline void blit(const Viewport& v, int tx, int ty, const uint16_t* tile, uint16_t* out) {
  auto index = [](double value) { return std::clamp(int((value - 0.5) * 32), 0, (TILE - 1) * 32); };
  int begin = 0, end = SIDE;
  while (begin < end && v.column(begin) < tx) ++begin;
  while (end > begin && v.column(end - 1) > tx) --end;
  uint16_t columns[SIDE];
  for (int x = begin; x < end; ++x) columns[x] = index(v.left + (x + 0.5) * v.step - tx * TILE);
  for (int y = 0; y < SIDE; ++y) {
    if (v.row(y) != ty) continue;
    const int sy = index(v.top + (y + 0.5) * v.step - ty * TILE);
    const auto* a = tile + (sy >> 5) * TILE;
    const auto* b = sy >> 5 == TILE - 1 ? a : a + TILE;
    for (int x = begin; x < end; ++x) {
      const int sx = columns[x], i = sx >> 5, j = std::min(i + 1, TILE - 1);
      out[y * SIDE + x] = blend(blend(a[i], a[j], sx & 31), blend(b[i], b[j], sx & 31), sy & 31);
    }
  }
}
}  // namespace espcontrol::flights_radar::osm
