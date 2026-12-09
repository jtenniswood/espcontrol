#include <cassert>
#include <cmath>
#include <string>

#include "flights_radar_data.h"
#include "flights_radar_map.h"
#include "flights_osm_geometry.h"

using namespace espcontrol::flights_radar;

static bool near(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

static void parses_template_output() {
  const auto planes = parse("BAW123|3.5|-4.25|270|450|35000;N123AB|-1|2|0|90|1500");
  assert(planes.size() == 2);
  assert(planes[0].id == "BAW123");
  assert(near(planes[0].east_km, 3.5f));
  assert(near(planes[0].north_km, -4.25f));
  assert(near(planes[0].heading.sine, -1.0f));
  assert(near(planes[0].speed_kt, 450.0f));
  assert(near(planes[0].altitude_ft, 35000.0f));
  assert(planes[1].id == "N123AB");
  assert(planes[0].origin.empty() && planes[0].destination.empty());
  const auto routed = parse("BAW123|1|2|90|400|30000|London|M\xC3\xA1laga;X|1|1|0|0|0||JFK;"
                            "Y|1|1|0|0|0|ABCDEFGHIJKLMNOPQRSTUVWXYZ01234\xC3\xA9xyz");
  assert(routed[0].origin == "London" && routed[0].destination == "M\xC3\xA1laga");
  assert(routed[1].origin.empty() && routed[1].destination == "JFK");
  const auto climbing = parse("A|1|1|0|0|0|||1200;B|1|1|0|0|0|||-900;C|1|1|0|0|0|||100;D|1|1|0|0|0");
  assert(climb_direction(climbing[0]) == 1 && climb_direction(climbing[1]) == -1);
  assert(climb_direction(climbing[2]) == 0 && climb_direction(climbing[3]) == 0);
  const auto kinds = parse("A|1|1|0|0|0||||h;B|1|1|0|0|0||||;C|1|1|0|0|0");
  assert(kinds[0].helicopter && !kinds[1].helicopter && !kinds[2].helicopter);
  // 31 ASCII bytes + "é" would split at 32, so the cut lands before the "é".
  assert(routed[2].origin == "ABCDEFGHIJKLMNOPQRSTUVWXYZ01234" && routed[2].destination.empty());
}

static void skips_rows_without_position() {
  assert(parse("").empty());
  assert(parse(";;").empty());
  assert(parse("X|None|2|0|0|0").empty());
  assert(parse("X|1").empty());
  assert(parse("X|1junk|2").empty());
  assert(parse("X|1e30|2").empty());
  const auto outliers = parse("X|1|2|450|1e30|1e30");
  assert(near(outliers[0].heading.sine, 1.0f));
  assert(outliers[0].speed_kt == 0.0f && outliers[0].altitude_ft == 0.0f);
  const auto planes = parse("X|1|2;Y|bad|2;Z|0|0|None|-5|abc");
  assert(planes.size() == 2);
  assert(planes[0].speed_kt == 0.0f);
  assert(planes[1].id == "Z");
  assert(planes[1].speed_kt == 0.0f);
  assert(planes[1].heading.cosine == 1.0f);
}

static void caps_planes_and_ids() {
  std::string text;
  for (int i = 0; i < 30; ++i) text += "P" + std::to_string(i) + "|1|1|0|0|0;";
  assert(parse(text).size() == MAX_PLANES);
  assert(parse("ABCDEFGHIJKLMNOPQRSTUVWXYZ|1|1")[0].id.size() == MAX_ID_LEN);
}

static void picks_ranges() {
  assert(auto_range_km({}) == 5.0f);
  assert(auto_range_km(parse("A|3|4")) == 10.0f);  // 5 km away needs a little margin
  assert(auto_range_km(parse("A|0|20;B|0|-9")) == 25.0f);
  assert(auto_range_km(parse("A|0|1000")) == 400.0f);
}

static void predicts_only_from_reported_positions() {
  Report report;
  report.update("FR1;A|0|0|90|360|0;B|0|0|0|0|0", 1, UINT32_MAX - 999);
  assert(report.moving && report.tick(9000));  // 10 seconds across clock rollover
  const auto east = predicted_position(report.planes[0], report.prediction_seconds);
  assert(near(east.east_km, 1.852f) && near(east.north_km, 0));
  assert(report.planes[0].east_km == 0 && !report.tick(9000));
  assert(report.tick(90000) && report.prediction_seconds == MAX_PREDICTION_SECONDS);
  assert(!report.moving && !report.tick(100000));
  report.update("A|2|0|90|0", 2, 100000);
  assert(!report.moving && !report.tick(101000));
  assert(report.planes[0].track_size == 2 && report.planes[0].track[0].east_km == 0);
  report.update("FR1", 3, 102000);
  assert(report.planes.empty() && !report.tick(103000));
}

static void handles_bounded_and_malformed_input() {
  const std::string backing = "A|1|234";
  assert(parse(std::string_view(backing.data(), 5))[0].north_km == 2);
  assert(parse(std::string(MAX_INPUT_LEN, ';')).empty());
  assert(parse(std::string(MAX_INPUT_LEN, '|')).empty());
  assert(parse("A|1|" + std::string(100, '2')).empty());
  assert(parse("A|1|nan;B|inf|2").empty());
  const auto partial = std::string("A|1|2;") + std::string(MAX_INPUT_LEN - 13, 'x') + ";B|1|23456";
  assert(parse(partial).size() == 1);
  assert(parse(std::string(MAX_INPUT_LEN, 'a') + "|1|2").empty());
}

static void projects_north_up() {
  const auto centre = project(0, 0, 10, 100);
  assert(centre.visible && near(centre.x, 50) && near(centre.y, 50));
  const auto north_east = project(5, 5, 10, 100);
  assert(north_east.visible && near(north_east.x, 75) && near(north_east.y, 25));
  assert(!project(10, 10, 10, 100).visible);  // outside the outer ring
  assert(!project(0, 0, 0, 100).visible);
}

static void keeps_tracks_by_id() {
  auto first = parse("A|0|0|90|0|0;B|5|5|0|0|0");
  assert(first[0].track_size == 1);
  auto second = parse("B|5|6|0|0|0;A|1|0|90|0|0;C|2|2|0|0|0");
  carry_tracks(first, second);
  assert(second[0].track_size == 2 && near(second[0].track[0].north_km, 5) && near(second[0].track[1].north_km, 6));
  assert(second[1].track_size == 2 && near(second[1].track[1].east_km, 1));
  assert(second[2].track_size == 1);  // new aircraft starts a fresh track
  auto repeat = parse("A|1|0|90|0|0");
  carry_tracks(second, repeat);
  assert(repeat[0].track_size == 2);  // an unchanged report adds no point
  std::vector<Plane> previous = repeat;
  for (int i = 0; i < 30; ++i) {
    auto next = parse("A|" + std::to_string(i + 2) + "|0|90|0|0");
    carry_tracks(previous, next);
    previous = next;
  }
  assert(previous[0].track_size == MAX_TRACK_POINTS);
  assert(near(previous[0].track[MAX_TRACK_POINTS - 1].east_km, 31));
  auto unnamed = parse("|1|1;|2|2");
  auto unnamed_next = parse("|1|2;|2|3");
  carry_tracks(unnamed, unnamed_next);
  assert(unnamed_next[0].track_size == 1);
}

static void rotates_plane_shape() {
  const auto east = Heading(90).rotate(0, -10);  // nose of a plane flying east
  assert(near(east.x, 10) && near(east.y, 0));
  const auto south = Heading(180).rotate(0, -10);
  assert(near(south.x, 0) && near(south.y, 10));
}

static void assigns_stable_distinct_colors() {
  std::vector<Plane> none;
  auto first = parse("A|0|0;B|1|1;C|2|2;D|3|3");
  carry_tracks(none, first);
  for (size_t i = 0; i < first.size(); ++i)
    for (size_t j = i + 1; j < first.size(); ++j) assert(first[i].color != first[j].color);
  auto second = parse("C|2|3;E|4|4;A|0|1");
  carry_tracks(first, second);
  assert(second[0].color == first[2].color);
  assert(second[2].color == first[0].color);
  assert(second[1].color != second[0].color && second[1].color != second[2].color);
  std::string many;
  for (int i = 0; i < 15; ++i) many += "P" + std::to_string(i) + "|1|1;";
  auto crowded = parse(many);
  carry_tracks(none, crowded);
  for (const auto &plane : crowded) assert(plane.color < PLANE_COLOR_COUNT);
  for (size_t i = 0; i < PLANE_COLOR_COUNT; ++i)
    for (size_t j = i + 1; j < PLANE_COLOR_COUNT; ++j) assert(crowded[i].color != crowded[j].color);
}

static void keeps_colours_when_a_crowded_radar_reorders() {
  std::string input;
  for (size_t i = 0; i < MAX_PLANES; ++i) input += "F" + std::to_string(i) + "|1|2;";
  auto original = parse(input);
  carry_tracks({}, original);
  auto reversed = parse(input);
  std::reverse(reversed.begin(), reversed.end());
  carry_tracks(original, reversed);
  std::array<unsigned, PLANE_COLOR_COUNT> uses{};
  for (size_t i = 0; i < reversed.size(); ++i) {
    assert(reversed[i].color == original[original.size() - 1 - i].color);
    ++uses[reversed[i].color];
  }
  for (auto count : uses) assert(count == 1 || count == 2);
}

static void decodes_the_four_map_opacity_levels() {
  std::string encoded(MAP_OPTION_SIZE, 'A');
  encoded.replace(0, 4, "Gxsb");  // three bytes of 00011011
  std::array<uint8_t, MAP_PIXELS> mask{};
  const std::array<uint8_t, 4> palette{0, 85, 170, 255};
  assert(decode_map(encoded, mask, palette));
  for (size_t index = 0; index < 12; ++index)
    assert(mask[index] == (index % 4) * 85);
  assert(mask[12] == 0 && mask.back() == 0);
  assert(!decode_map(encoded.substr(1), mask, palette));
  encoded[0] = ';';
  assert(!decode_map(encoded, mask, palette));
}

static void keeps_covered_maps_centred_at_the_radar_scale() {
  const auto centre = project_in_card(0, 0, 25, 400, 250, 400);
  const auto east = project_in_card(12.5f, 0, 25, 400, 250, 400);
  const auto north = project_in_card(0, 12.5f, 25, 400, 250, 400);
  assert(centre.visible && near(centre.x, 200) && near(centre.y, 125));
  assert(east.visible && near(east.x, 300));
  assert(north.visible && near(north.y, 25));
  assert(!project_in_card(0, 20, 25, 400, 250, 400).visible);
  assert(!project_in_card(-20, 0, 25, 250, 400, 400).visible);
}

static void tiles_cover_the_exact_home_extent() {
  using namespace osm;
  double value;
  assert(coordinate("0", 85, value) && value == 0);
  for (auto bad : {"", "unknown", "nan", "inf", "54x", "88"}) assert(!coordinate(bad, 85, value));
  Viewport view;
  assert(!view.init({86, 0}) && !view.init({0, -181}));
  std::vector<uint16_t> image(SIDE * SIDE), pixels(TILE * TILE);
  for (Center home : {Center{51.5, -0.12}, Center{-33.87, 151.21}, Center{0, 0}, Center{60, -179.999},
                      Center{70, 179.999}}) {
    assert(view.init(home));
    const int world = TILE << view.zoom;
    const auto radians = home.latitude * 3.141592653589793 / 180;
    const auto ground_km = view.step * SIDE * 40075.016686 * std::cos(radians) / world;
    assert(std::abs(ground_km - 50.0) < 1e-6);
    assert(std::abs(view.left + SIDE * view.step / 2 - world * (home.longitude + 180) / 360) < 1e-6);
    const double mercator = std::log(std::tan(3.141592653589793 / 4 + radians / 2));
    assert(std::abs(view.top + SIDE * view.step / 2 - world * (1 - mercator / 3.141592653589793) / 2) < 1e-6);
    std::fill(image.begin(), image.end(), 0);
    bool used[16]{};
    for (int y = view.first_y; y <= view.last_y; ++y) {
      for (int x = view.first_x; x <= view.last_x; ++x) {
        const auto t = view.tile(x, y);
        assert(t.x >= 0 && t.x < (1 << t.zoom) && t.y >= 0 && t.y < (1 << t.zoom));
        assert(!used[t.slot()]);
        used[t.slot()] = true;
        std::fill(pixels.begin(), pixels.end(), t.slot() + 1);
        blit(view, x, y, pixels.data(), image.data());
      }
    }
    for (int y = 0; y < SIDE; ++y)
      for (int x = 0; x < SIDE; ++x)
        assert(image[y * SIDE + x] == view.tile(view.column(x), view.row(y)).slot() + 1);
  }
}

int main() {
  tiles_cover_the_exact_home_extent();
  keeps_covered_maps_centred_at_the_radar_scale();
  decodes_the_four_map_opacity_levels();
  keeps_colours_when_a_crowded_radar_reorders();
  assigns_stable_distinct_colors();
  keeps_tracks_by_id();
  rotates_plane_shape();
  parses_template_output();
  skips_rows_without_position();
  caps_planes_and_ids();
  picks_ranges();
  predicts_only_from_reported_positions();
  handles_bounded_and_malformed_input();
  projects_north_up();
  return 0;
}
