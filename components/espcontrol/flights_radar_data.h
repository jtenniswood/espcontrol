#pragma once

// Pure parsing and motion helpers for the Flights radar view. No LVGL or
// ESPHome dependencies so the host tests can exercise them directly.
//
// The Home Assistant template sensor sends one compact string:
//   id|east_km|north_km|heading_deg|ground_speed_kt|altitude_ft|origin|destination|vertical_fpm|kind;...
// The route (city names or airport codes), vertical speed and kind are optional;
// kind "h" marks a helicopter, anything else is drawn as a plane.
// East/north are offsets from the radar centre (home), nearest flight first.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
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

struct Heading {
  float sine = 0.0f, cosine = 1.0f;
  explicit Heading(float degrees = 0.0f)
      : sine(std::sin(degrees * DEG_TO_RAD)), cosine(std::cos(degrees * DEG_TO_RAD)) {}

  // Clockwise rotation in screen coordinates, where y increases downwards.
  struct Offset { float x, y; };
  Offset rotate(float x, float y) const { return {x * cosine - y * sine, x * sine + y * cosine}; }
};

struct Plane {
  std::string id;
  // Reported positions, oldest first; the last one is the latest report.
  std::array<TrackPoint, MAX_TRACK_POINTS> track;
  uint8_t track_size = 0;
  // Index into PLANE_COLORS; kept while the aircraft stays on the radar.
  uint8_t color = 0;
  float east_km = 0.0f;
  float north_km = 0.0f;
  Heading heading;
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

// The graph owns the input. Never read past a field or pass a non-terminated
// view to strtof, even if the following bytes happen to look like a number.
inline bool parse_float(std::string_view text, float &out) {
  char buffer[48];
  if (text.empty() || text.size() >= sizeof(buffer)) return false;
  std::memcpy(buffer, text.data(), text.size());
  buffer[text.size()] = 0;
  char *end = nullptr;
  const float value = std::strtof(buffer, &end);
  if (end != buffer + text.size() || !std::isfinite(value)) return false;
  out = value;
  return true;
}

inline std::string_view take_field(std::string_view &text, char separator) {
  const auto end = text.find(separator);
  const auto field = text.substr(0, end);
  text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
  return field;
}

// Cuts to at most limit bytes without splitting a UTF-8 character.
inline std::string_view utf8_prefix(std::string_view text, size_t limit) {
  if (text.size() <= limit) return text;
  while (limit && (static_cast<unsigned char>(text[limit]) & 0xC0) == 0x80) --limit;
  return text.substr(0, limit);
}

// A truncated coordinate can still be a valid number. Only keep complete rows.
inline std::string_view complete_rows(std::string_view input) {
  if (input.size() <= MAX_INPUT_LEN) return input;
  const auto end = input.rfind(';', MAX_INPUT_LEN);
  return end == std::string_view::npos ? std::string_view{} : input.substr(0, end);
}

// Read at most ten fields per row and stop as soon as the radar is full.
// Only the labels retained by a valid plane need to own their text.
inline std::vector<Plane> parse(std::string_view input) {
  std::vector<Plane> planes;
  input = complete_rows(input);
  while (!input.empty() && planes.size() < MAX_PLANES) {
    auto row = take_field(input, ';');
    const auto id = take_field(row, '|');
    float east, north;
    if (!parse_float(take_field(row, '|'), east) || !parse_float(take_field(row, '|'), north) ||
        std::fabs(east) > MAX_POSITION_KM || std::fabs(north) > MAX_POSITION_KM) continue;
    if (planes.empty()) {
      const size_t remaining = std::count(input.begin(), input.end(), ';') + !input.empty();
      planes.reserve(std::min(MAX_PLANES, remaining + 1));
    }
    auto &plane = planes.emplace_back();
    plane.id = utf8_prefix(id, MAX_ID_LEN);
    plane.east_km = east;
    plane.north_km = north;
    float degrees = 0.0f;
    if (parse_float(take_field(row, '|'), degrees)) plane.heading = Heading(std::fmod(degrees, 360.0f));
    parse_float(take_field(row, '|'), plane.speed_kt);
    parse_float(take_field(row, '|'), plane.altitude_ft);
    plane.origin = utf8_prefix(take_field(row, '|'), MAX_PLACE_LEN);
    plane.destination = utf8_prefix(take_field(row, '|'), MAX_PLACE_LEN);
    parse_float(take_field(row, '|'), plane.vertical_fpm);
    const auto kind = take_field(row, '|');
    plane.helicopter = kind == "h" || kind == "H";
    if (plane.speed_kt < 0.0f || plane.speed_kt > 5000.0f) plane.speed_kt = 0.0f;
    if (plane.altitude_ft < 0.0f || plane.altitude_ft > 200000.0f) plane.altitude_ft = 0.0f;
    plane.track[plane.track_size++] = {east, north};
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

// Predictions never change the reported coordinates used by the flight list
// and the next track update.
inline TrackPoint predicted_position(const Plane &plane, float seconds) {
  const float km = plane.speed_kt * KNOTS_TO_KM_PER_S * std::clamp(seconds, 0.0f, MAX_PREDICTION_SECONDS);
  return {plane.east_km + km * plane.heading.sine, plane.north_km + km * plane.heading.cosine};
}

struct ScreenPoint {
  float x = 0.0f;
  float y = 0.0f;
  bool visible = false;
};

// Match once per report. The same callsign keeps its colour and its last
// 12 real positions. Anonymous aircraft always start a new track.
inline void carry_tracks(const std::vector<Plane> &previous, std::vector<Plane> &fresh) {
  std::array<uint8_t, PLANE_COLOR_COUNT> uses{};
  constexpr uint8_t unassigned = PLANE_COLOR_COUNT;
  for (auto &plane : fresh) {
    plane.color = unassigned;
    if (plane.id.empty()) continue;
    for (const auto &old : previous) {
      if (old.id != plane.id || !old.track_size) continue;
      plane.color = old.color;
      ++uses[plane.color];
      const auto &last = old.track[old.track_size - 1];
      const bool changed = last.east_km != plane.east_km || last.north_km != plane.north_km;
      const size_t keep = std::min<size_t>(old.track_size, MAX_TRACK_POINTS - changed);
      std::copy_n(old.track.begin() + old.track_size - keep, keep, plane.track.begin());
      plane.track_size = keep;
      if (changed) plane.track[plane.track_size++] = {plane.east_km, plane.north_km};
      break;
    }
  }
  // Allocate the least used colour, using an id-based starting point for ties.
  for (size_t i = 0; i < fresh.size(); ++i) {
    auto &plane = fresh[i];
    if (plane.color != unassigned) continue;
    uint32_t hash = 2166136261u;
    for (const char ch : plane.id) hash = (hash ^ static_cast<uint8_t>(ch)) * 16777619u;
    const size_t start = (plane.id.empty() ? i : hash) % PLANE_COLOR_COUNT;
    size_t pick = start;
    for (size_t step = 1; step < PLANE_COLOR_COUNT && uses[pick]; ++step) {
      const size_t candidate = (start + step) % PLANE_COLOR_COUNT;
      if (uses[candidate] < uses[pick]) pick = candidate;
    }
    plane.color = static_cast<uint8_t>(pick);
    ++uses[pick];
  }
}

struct Report {
  std::vector<Plane> planes;
  uint32_t revision = 0, received_ms = 0;
  float prediction_seconds = 0;
  bool loaded = false, moving = false;

  void update(std::string_view data, uint32_t stamp, uint32_t now) {
    auto fresh = parse(data);
    carry_tracks(planes, fresh);
    planes = std::move(fresh);
    revision = stamp;
    received_ms = now;
    prediction_seconds = 0;
    loaded = true;
    moving = std::any_of(planes.begin(), planes.end(), [](const Plane &p) { return p.speed_kt > 0; });
  }

  // Elapsed wall time also bounds motion after a paused or delayed LVGL tick.
  bool tick(uint32_t now) {
    if (!moving) return false;
    const float age = std::min(MAX_PREDICTION_SECONDS, static_cast<float>(now - received_ms) / 1000.0f);
    if (age == prediction_seconds) return false;
    prediction_seconds = age;
    moving = age < MAX_PREDICTION_SECONDS;
    return true;
  }
};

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
