#include <cassert>
#include "clock_bar_layout.h"
using namespace espcontrol::clockbar;
int main() {
  const std::vector<MeasuredItem> input{{0, "left", 100}, {1, "middle", 60}, {2, "right", 40}};
  auto full = place(input, 400, 8);
  assert(full.items.size() == 3);
  assert(full.items[1].x == 170);
  auto asymmetric = place(input, 240, 8);
  assert(asymmetric.items.size() == 2 && asymmetric.items[1].index == 2);
  auto crowded = place(input, 150, 8);
  assert(crowded.items.size() == 2);
  assert(crowded.items[0].index == 0 && crowded.items[1].index == 2);
  auto title = place(input, 120, 8, 110);
  assert(title.items.size() == 1 && title.items[0].index == 2);
  assert(title.title_width == 72);
  std::vector<MeasuredItem> many;
  for (size_t i = 0; i < 12; i++) many.push_back({i, i % 3 == 0 ? "left" : i % 3 == 1 ? "middle" : "right", 24 + static_cast<int>(i) * 9});
  for (int width : {0, 20, 80, 240, 468, 788, 1012, 1188}) {
    for (int title_width : {0, 40, 300, 1500}) {
      auto layout = place(many, width, 6, title_width);
      std::sort(layout.items.begin(), layout.items.end(), [](const Placement &a, const Placement &b) { return a.x < b.x; });
      int end = layout.title_width;
      for (const auto &item : layout.items) {
        assert(item.x >= end && item.x + item.width <= width);
        end = item.x + item.width;
      }
    }
  }
  assert(sensor_type("temperature") && sensor_type("humidity") && sensor_type("co2"));
  assert(!sensor_type("network") && !valid_type("arbitrary"));
  assert(valid_type("date") && !sensor_type("date"));
  assert(format_date({18, 12, 2026}, DEFAULT_DATE_PARTS) == "18 Dec");
  assert(format_date({1, 1, 2027}, DEFAULT_DATE_PARTS) == "1 Jan");
  assert(format_date({30, 9, 2026}, DEFAULT_DATE_PARTS) == "30 Sep");
  assert(format_date({18, 12, 2026}, {DatePart::Month, DatePart::Day, DatePart::Year}) == "Dec 18 2026");
  assert(format_date({1, 1, 2027}, {DatePart::Year, DatePart::Day}) == "2027 1");
  assert(format_date({18, 12, 2026}, {DatePart::Month}) == "Dec");
  for (const char *code : {"cs", "da", "de", "fi", "hu", "nb", "sk", "sl"}) {
    set_espcontrol_language(code);
    assert(format_date({1, 1, 2027}, {DatePart::Day}) == "1.");
  }
  set_espcontrol_language("de");
  assert(format_date({1, 1, 2027}, DEFAULT_DATE_PARTS) == "1. Jan");
  assert(format_date({4, 5, 2027, 3}, {DatePart::Weekday, DatePart::Day, DatePart::Month}) == "Di 4. Mai");
  assert(format_date({31, 10, 2027}, DEFAULT_DATE_PARTS) == "31. Okt");
  assert(format_date({18, 12, 2026}, {DatePart::Month, DatePart::Year}) == "Dez 2026");
  set_espcontrol_language("en");
  assert(format_date({}, DEFAULT_DATE_PARTS) == "--");
  assert(format_date({1, 1, 2027, 6}, {DatePart::Weekday}) == "Fri");
  assert(format_date({1, 1, 2027, 6}, {DatePart::Weekday, DatePart::Day, DatePart::Month, DatePart::Year}) == "Fri 1 Jan 2027");
  assert(format_date({2, 1, 2027, 7}, {DatePart::Day, DatePart::Weekday}) == "2 Sat");
  assert(format_date({3, 1, 2027, 1}, {DatePart::Weekday}) == "Sun");
  assert(format_date({1, 1, 2027}, {DatePart::Weekday}) == "--");
  assert(date_part_from_name("weekday") == DatePart::Weekday);
  assert(date_part_from_name("day") == DatePart::Day && date_part_from_name("month") == DatePart::Month);
  assert(date_part_from_name("year") == DatePart::Year && date_part_from_name("other") == DatePart::None);
}
