#pragma once

// Pure parsing and motion helpers for the Flights radar view. No LVGL or
// ESPHome dependencies so the host tests can exercise them directly.
//
// The Home Assistant template sensor sends one compact string:
//   id|east_km|north_km|heading_deg|ground_speed_kt|altitude_ft|origin|destination|vertical_fpm|kind;...
// The route (city names or airport codes), vertical speed and kind are optional;
// kind "h" marks a helicopter, anything else is drawn as a plane.
// East/north are offsets from the radar centre (home), nearest flight first.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace espcontrol::flights_radar {

constexpr size_t MAX_PLANES = 15;
constexpr size_t MAX_ID_LEN = 12;
constexpr size_t MAX_PLACE_LEN = 32;  // bytes; city names, cut on a whole UTF-8 character
constexpr size_t MAX_INPUT_LEN = 3072;
constexpr size_t MAX_TRACK_POINTS = 12;
constexpr float MAX_POSITION_KM = 40000.0f;
constexpr float MAX_PREDICTION_SECONDS = 60.0f;
// Plane colours (RGB) shared by the radar and the flight list.
constexpr uint32_t PLANE_COLORS[] = {0xFF9F43, 0x2ED8C3, 0xFF6B9D, 0xFECA57,
                                     0x54A0FF, 0x9BE564, 0xB388FF, 0xFF6B6B};
constexpr size_t PLANE_COLOR_COUNT = sizeof(PLANE_COLORS) / sizeof(PLANE_COLORS[0]);
constexpr float KNOTS_TO_KM_PER_S = 1.852f / 3600.0f;
constexpr float DEG_TO_RAD = 3.14159265358979f / 180.0f;

struct TrackPoint {
  float east_km = 0.0f;
  float north_km = 0.0f;
};

struct Plane {
  std::string id;
  // Reported positions, oldest first; the last one is the latest report.
  std::vector<TrackPoint> track;
  // Index into PLANE_COLORS; kept while the aircraft stays on the radar.
  uint8_t color = 0;
  float east_km = 0.0f;
  float north_km = 0.0f;
  float heading_deg = 0.0f;
  float speed_kt = 0.0f;
  float altitude_ft = 0.0f;
  float vertical_fpm = 0.0f;         // feet per minute, positive when climbing
  bool helicopter = false;
  std::string origin, destination;  // city names or airport codes, may be empty
};

// Slower than this counts as level flight (ignores small bumps).
constexpr float LEVEL_FPM = 250.0f;
// 1 climbing, -1 descending, 0 level.
inline int climb_direction(const Plane &plane) {
  if (plane.vertical_fpm >= LEVEL_FPM) return 1;
  if (plane.vertical_fpm <= -LEVEL_FPM) return -1;
  return 0;
}

inline bool parse_float(const std::string &text, float &out) {
  if (text.empty()) return false;
  char *end = nullptr;
  const float value = std::strtof(text.c_str(), &end);
  if (end != text.c_str() + text.size() || !std::isfinite(value)) return false;
  out = value;
  return true;
}

inline std::vector<std::string> split(const std::string &text, char separator) {
  std::vector<std::string> parts;
  size_t start = 0;
  while (start <= text.size()) {
    const size_t end = text.find(separator, start);
    if (end == std::string::npos) {
      parts.push_back(text.substr(start));
      break;
    }
    parts.push_back(text.substr(start, end - start));
    start = end + 1;
  }
  return parts;
}

// Cuts to at most `limit` bytes without splitting a UTF-8 character.
inline std::string utf8_prefix(const std::string &text, size_t limit) {
  if (text.size() <= limit) return text;
  size_t end = limit;
  while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;
  return text.substr(0, end);
}

// Rows without a usable position are skipped; other missing numbers become 0.
inline std::vector<Plane> parse(const std::string &input) {
  std::vector<Plane> planes;
  const std::string text = input.size() > MAX_INPUT_LEN ? input.substr(0, MAX_INPUT_LEN) : input;
  for (const auto &row : split(text, ';')) {
    if (planes.size() >= MAX_PLANES) break;
    const auto fields = split(row, '|');
    if (fields.size() < 3) continue;
    Plane plane;
    if (!parse_float(fields[1], plane.east_km) || !parse_float(fields[2], plane.north_km)) continue;
    if (std::fabs(plane.east_km) > MAX_POSITION_KM || std::fabs(plane.north_km) > MAX_POSITION_KM) continue;
    plane.id = utf8_prefix(fields[0], MAX_ID_LEN);
    if (fields.size() > 3) parse_float(fields[3], plane.heading_deg);
    if (fields.size() > 4) parse_float(fields[4], plane.speed_kt);
    if (fields.size() > 5) parse_float(fields[5], plane.altitude_ft);
    if (fields.size() > 6) plane.origin = utf8_prefix(fields[6], MAX_PLACE_LEN);
    if (fields.size() > 7) plane.destination = utf8_prefix(fields[7], MAX_PLACE_LEN);
    if (fields.size() > 8) parse_float(fields[8], plane.vertical_fpm);
    if (fields.size() > 9) plane.helicopter = fields[9] == "h" || fields[9] == "H";
    if (plane.speed_kt < 0.0f || plane.speed_kt > 5000.0f) plane.speed_kt = 0.0f;
    if (plane.altitude_ft < 0.0f || plane.altitude_ft > 200000.0f) plane.altitude_ft = 0.0f;
    plane.heading_deg = std::fmod(plane.heading_deg, 360.0f);
    plane.track.push_back({plane.east_km, plane.north_km});
    planes.push_back(plane);
  }
  return planes;
}

inline float distance_km(const Plane &plane) {
  return std::sqrt(plane.east_km * plane.east_km + plane.north_km * plane.north_km);
}

// Picks a round radar range that keeps every reported flight inside the outer ring.
inline float auto_range_km(const std::vector<Plane> &planes) {
  static const float STEPS[] = {5.0f, 10.0f, 25.0f, 50.0f, 100.0f, 200.0f, 400.0f};
  float farthest = 0.0f;
  for (const auto &plane : planes) farthest = std::fmax(farthest, distance_km(plane));
  for (float step : STEPS) {
    if (farthest * 1.05f <= step) return step;
  }
  return STEPS[sizeof(STEPS) / sizeof(STEPS[0]) - 1];
}

// "auto" or empty uses the flights' spread; otherwise a positive number of km.
inline float configured_range_km(const std::string &option) {
  float value = 0.0f;
  if (option.empty() || option == "auto" || !parse_float(option, value) || value <= 0.0f) return 0.0f;
  return value;
}

// Moves a plane along its heading so the radar keeps moving between updates.
inline void advance(Plane &plane, float seconds) {
  if (plane.speed_kt <= 0.0f || seconds <= 0.0f) return;
  const float km = plane.speed_kt * KNOTS_TO_KM_PER_S * seconds;
  const float radians = plane.heading_deg * DEG_TO_RAD;
  plane.east_km += km * std::sin(radians);
  plane.north_km += km * std::cos(radians);
}

struct ScreenPoint {
  float x = 0.0f;
  float y = 0.0f;
  bool visible = false;
};

// Keeps the reported path of aircraft that were already on the radar, matched
// by id, so the radar can draw where each one has really been.
inline void carry_tracks(const std::vector<Plane> &previous, std::vector<Plane> &fresh) {
  for (auto &plane : fresh) {
    if (plane.id.empty()) continue;
    for (const auto &old : previous) {
      if (old.id != plane.id || old.track.empty()) continue;
      plane.color = old.color;
      const TrackPoint latest = plane.track.back();
      const TrackPoint &last = old.track.back();
      plane.track = old.track;
      if (last.east_km != latest.east_km || last.north_km != latest.north_km) plane.track.push_back(latest);
      if (plane.track.size() > MAX_TRACK_POINTS)
        plane.track.erase(plane.track.begin(), plane.track.end() - MAX_TRACK_POINTS);
      break;
    }
  }
}

// Gives aircraft that are new on the radar a colour no other aircraft is
// using, starting from one picked by their id. Call after carry_tracks().
inline void assign_colors(const std::vector<Plane> &previous, std::vector<Plane> &fresh) {
  bool used[PLANE_COLOR_COUNT] = {};
  std::vector<bool> kept(fresh.size(), false);
  for (size_t i = 0; i < fresh.size(); ++i) {
    if (fresh[i].id.empty()) continue;
    for (const auto &old : previous) {
      if (old.id == fresh[i].id && !used[fresh[i].color % PLANE_COLOR_COUNT]) {
        used[fresh[i].color % PLANE_COLOR_COUNT] = true;
        kept[i] = true;
        break;
      }
    }
  }
  for (size_t i = 0; i < fresh.size(); ++i) {
    if (kept[i]) continue;
    uint32_t hash = 2166136261u;
    for (const char ch : fresh[i].id) hash = (hash ^ static_cast<uint8_t>(ch)) * 16777619u;
    const size_t start = fresh[i].id.empty() ? i : hash;
    size_t pick = start % PLANE_COLOR_COUNT;
    for (size_t step = 0; step < PLANE_COLOR_COUNT; ++step) {
      const size_t candidate = (start + step) % PLANE_COLOR_COUNT;
      if (!used[candidate]) {
        pick = candidate;
        break;
      }
    }
    fresh[i].color = static_cast<uint8_t>(pick);
    used[pick] = true;
  }
}

// The colours the radar gave each aircraft, so the flight list can match them.
struct ColorBook {
  struct Entry {
    std::string entity, id;
    uint8_t color;
  };
  std::vector<Entry> entries;
  uint32_t revision = 0;
  void publish(std::string_view entity, const std::vector<Plane> &planes) {
    std::vector<Entry> next;
    for (const auto &entry : entries)
      if (entry.entity != entity) next.push_back(entry);
    for (const auto &plane : planes)
      if (!plane.id.empty()) next.push_back({std::string(entity), plane.id, plane.color});
    bool same = next.size() == entries.size();
    for (size_t i = 0; same && i < next.size(); ++i)
      same = next[i].entity == entries[i].entity && next[i].id == entries[i].id && next[i].color == entries[i].color;
    entries = std::move(next);
    if (!same) ++revision;
  }
  // Falls back to the colour an aircraft without a known id gets on the radar.
  size_t color(std::string_view entity, const std::string &id, size_t index) const {
    if (!id.empty())
      for (const auto &entry : entries)
        if (entry.entity == entity && entry.id == id) return entry.color % PLANE_COLOR_COUNT;
    return index % PLANE_COLOR_COUNT;
  }
};
inline ColorBook &shared_colors() {
  static ColorBook book;
  return book;
}

// Turns an offset drawn for a plane pointing north (x right, y down) to the
// plane's heading, clockwise from north, in screen coordinates.
inline ScreenPoint rotate_to_heading(float x, float y, float heading_deg) {
  const float radians = heading_deg * DEG_TO_RAD;
  const float c = std::cos(radians), s = std::sin(radians);
  ScreenPoint point;
  point.x = x * c - y * s;
  point.y = x * s + y * c;
  point.visible = true;
  return point;
}

// Maps a position to pixels inside a square radar of `side` pixels, north up.
inline ScreenPoint project(float east_km, float north_km, float range_km, float side) {
  ScreenPoint point;
  if (range_km <= 0.0f || side <= 0.0f) return point;
  const float radius = side / 2.0f;
  point.x = radius + east_km / range_km * radius;
  point.y = radius - north_km / range_km * radius;
  const float dx = point.x - radius;
  const float dy = point.y - radius;
  point.visible = dx * dx + dy * dy <= radius * radius;
  return point;
}

// The map covers the card with a centred square. Crop screen coordinates
// without changing the scale used to draw the image and project the tracks.
inline ScreenPoint project_in_card(float east_km, float north_km, float range_km,
                                   float width, float height, float side) {
  auto point = project(east_km, north_km, range_km, side);
  point.x += (width - side) / 2.0f;
  point.y += (height - side) / 2.0f;
  point.visible = point.visible && point.x >= 0 && point.x < width &&
                  point.y >= 0 && point.y < height;
  return point;
}

}  // namespace espcontrol::flights_radar
