#include <cassert>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#include "family_calendar_cache.h"
#include "family_calendar_colours.h"
#include "family_calendar_agenda.h"
#include "family_calendar_detail.h"
#include "family_calendar_month.h"
#include "family_calendar_next.h"
#include "family_calendar_pager.h"
#include "family_calendar_profiles.h"
#include "family_calendar_schedule.h"
#include "family_calendar_write.h"

using namespace espcontrol::family_calendar;

static void calendar_source_storage() {
  static_assert(sizeof(CalendarSources) <= 840, "Stay within the previous 32-bit modal source budget");
  CalendarSources sources;
  assert(valid_calendar_entity("calendar.family_events"));
  assert(!valid_calendar_entity("calendar."));
  assert(!valid_calendar_entity("calendar.family'"));
  assert(!valid_calendar_entity("sensor.date"));
  for (size_t length : {96, 97, 127, 128}) {
    const auto id = "calendar." + std::string(length - 9, 'a');
    assert(valid_calendar_entity(id) == (length <= 127));
    assert(sources.load(id) == valid_calendar_entity(id));
    if (length <= 127) {
      assert(sources.size() == 1 && sources[0] == id);
      assert(sources[0].data()[length] == '\0');
    } else assert(sources.size() == 0);
  }

  // The decoded options go out of scope before the modal sends an action.
  const auto primary = "calendar." + std::string(118, 'a');
  std::string extras;
  for (unsigned i = 1; i < MAX_SOURCES; ++i) {
    if (i > 1) extras += '|';
    extras += "calendar." + std::string(87, 'a' + i);
  }
  assert(sources.load(primary, std::string(extras)));
  assert(sources.size() == MAX_SOURCES && sources[0] == primary);
  for (unsigned i = 1; i < MAX_SOURCES; ++i) {
    assert(sources[i] == "calendar." + std::string(87, 'a' + i));
    assert(std::strlen(sources[i].data()) == sources[i].size());
  }
  assert(!sources.load(primary, extras + "|calendar.extra") && sources.size() == 0);
  assert(!sources.load(primary, "calendar." + std::string(88, 'b')));
  assert(!sources.load("calendar.home", "calendar.school|calendar.home") && !sources.size());
  assert(!sources.load("calendar.home|calendar.other"));
  assert(!sources.load("", "calendar.school"));
  assert(sources.load_preview(" calendar.home, calendar.school ") && sources.size() == 2);
  assert(sources[0] == "calendar.home" && sources[1] == "calendar.school");
  assert(sources.load_preview("") && sources.size() == 0);
}

static Event parse(std::string_view start, std::string_view end, uint8_t profiles = 0) {
  Event event;
  assert(parse_event_interval(start, end, event));
  event.profiles = profiles;
  return event;
}

static void civil_dates_and_instants() {
  Date date;
  assert(parse_date("2028-02-29", date));
  assert(!parse_date("2026-02-29", date));
  assert(!parse_date("2026-04-31", date));
  assert(!parse_date("2026-00-01", date));
  assert(!parse_date("0000-01-01", date));
  assert(!parse_date("2026-10-1 ", date));
  assert(civil_fields({date.day + 1}).month == 3);
  assert(move_month(civil_date(2026, 1, 31), 1).day == civil_date(2026, 2, 28).day);
  assert(move_month(civil_date(2026, 1, 31), -1).day == civil_date(2025, 12, 31).day);
  assert(week_start(civil_date(2026, 12, 2), true).day == civil_date(2026, 11, 30).day);
  assert(week_start(civil_date(2026, 12, 2), false).day == civil_date(2026, 11, 29).day);
  for (int year = 1; year <= 9999; ++year) {
    for (int month = 1; month <= 12; ++month) {
      const auto roundtrip = civil_fields(civil_date(year, month, month_days(year, month)));
      assert(roundtrip.year == year && roundtrip.month == month && roundtrip.day == month_days(year, month));
    }
  }

  int64_t first, second;
  assert(parse_instant("2026-12-02T10:00:04.001-05:00", first));
  assert(parse_instant("2026-12-02T15:00:04Z", second) && first == second);
  assert(parse_instant("1969-12-31T23:59:59Z", first) && first == -1);
  for (const char *bad : {"2026-12-02T10:00:04", "2026-12-02T10:00:04.Z",
                          "2026-12-02T10:00:04Zx", "2026-12-02T10:00:04+05:60",
                          "2026-12-02T24:00:00Z", "2026-02-29T10:00:04Z"}) {
    assert(!parse_instant(bad, first));
  }

  Event event;
  assert(!parse_event_interval("2026-12-02", "2026-12-02T15:00:04Z", event));
  assert(!parse_event_interval("2026-12-02", "2026-12-02", event));
}

static void local_days() {
  assert(setenv("TZ", "GMT0BST,M3.5.0/1,M10.5.0", 1) == 0);
  tzset();
  const auto spring = local_day(civil_date(2026, 3, 29));
  const auto autumn = local_day(civil_date(2026, 10, 25));
  assert(spring.instants.end - spring.instants.start == 23 * 3600);
  assert(autumn.instants.end - autumn.instants.start == 25 * 3600);
  assert(parse("2026-03-29", "2026-03-30").occurs_on(spring));
  assert(!parse("2026-03-29", "2026-03-30").occurs_on(local_day({spring.date.day + 1})));
  assert(parse("2026-03-28T23:30:00Z", "2026-03-29T00:01:00Z").occurs_on(spring));
  assert(!parse("2026-03-28T23:30:00Z", "2026-03-29T00:00:00Z").occurs_on(spring));
  assert(!parse("2026-03-29T23:00:00Z", "2026-03-30T00:00:00Z").occurs_on(spring));
  const auto repeated_hour = parse("2026-10-25T01:30:00+01:00", "2026-10-25T01:30:00+00:00");
  assert(repeated_hour.interval.end - repeated_hour.interval.start == 3600);
  assert(repeated_hour.occurs_on(autumn));
  assert(!repeated_hour.active_at(repeated_hour.interval.start - 1, autumn.date));
  assert(repeated_hour.active_at(repeated_hour.interval.start, autumn.date));
  assert(repeated_hour.active_at(repeated_hour.interval.end - 1, autumn.date));
  assert(!repeated_hour.active_at(repeated_hour.interval.end, autumn.date));
  const auto all_day = parse("2026-03-28", "2026-03-30");
  assert(all_day.active_at(spring.instants.start, spring.date));
  assert(!all_day.active_at(spring.instants.end, {spring.date.day + 1}));
}

static void month_tile_summaries() {
  CompactSnapshot events;
  MonthCell cells[MAX_VIEW_DAYS]{};
  MonthMidnights midnights;
  const auto march = view_window(civil_date(2026, 3, 15), CalendarView::MONTH, true);
  auto add = [&](const char *start, const char *end, uint8_t slices) {
    auto event = parse(start, end);
    event.slices = slices;
    assert(events.append(event, "Event") == AppendResult::ADDED);
  };
  add("2026-02-18", "2026-04-02", 0b101001);
  add("2026-03-28T23:00:00Z", "2026-03-29T23:00:00Z", 0x7f);
  add("2026-03-29T23:00:00Z", "2026-03-30T23:00:00Z", 0x7f);
  add("2026-10-24T23:30:00Z", "2026-10-25T01:30:00Z", 0x7f);
  while (events.count() < events.CAPACITY) add("2026-03-29", "2026-03-30", 0x7f);
  events.sort();

  auto compare = [&](Window grid, const Window *published) {
    collect_month_events(cells, midnights, grid.range, events, published);
    for (int i = 0; i < grid.range.days; ++i) {
      const auto day = local_day({grid.range.first.day + i});
      const auto slice = published ? published->slice_for(day.date) : 0;
      size_t shown = 0;
      const auto total = slice == MAX_SLICES ? 0 : events.day_rows(day, {}, 0, 2,
          [&](size_t index, const Event &, const char *) { assert(cells[i].events[shown++] == index); },
          published ? 1u << slice : 0);
      assert(cells[i].total == total);
    }
  };
  compare(march, &march);
  compare(march, nullptr);
  const auto day_window = view_window(civil_date(2026, 3, 29), CalendarView::DAY, false);
  compare(march, &day_window);
  assert(setenv("TZ", "UTC0", 1) == 0);
  tzset();
  compare(march, &march);  // Same first date, different midnight at the DST boundary.
  assert(setenv("TZ", "GMT0BST,M3.5.0/1,M10.5.0", 1) == 0);
  tzset();
  const auto october = view_window(civil_date(2026, 10, 15), CalendarView::MONTH, false);
  compare(october, &october);
  compare(october, &march);
  events.clear();
  compare(october, &october);
}

static void bounded_rows() {
  EventSnapshot<6, 40> snapshot;
  const auto timed = parse("2026-12-02T14:00:00Z", "2026-12-02T15:00:00Z", 3);
  assert(snapshot.append(timed, "Swim") == AppendResult::ADDED);
  assert(snapshot.append(timed, "Swim") == AppendResult::ADDED);
  assert(snapshot.append(parse("2026-12-01", "2026-12-03"), "Trip") == AppendResult::ADDED);
  assert(snapshot.append(parse("2026-12-02", "2026-12-03", 4), "School") == AppendResult::ADDED);
  const auto day = local_day(civil_date(2026, 12, 2));
  snapshot.sort();
  size_t rows = 0;
  assert(snapshot.day_rows(day, {}, 0, 2, [&](size_t, const Event &event, const char *title) {
    assert(event.all_day);
    assert(std::strcmp(title, rows == 0 ? "Trip" : "School") == 0);
    ++rows;
  }) == 4);
  assert(rows == 2);
  assert(snapshot.day_rows(day, {3, false}, 1, 1, [&](size_t, const Event &, const char *title) {
    assert(std::strcmp(title, "Swim") == 0);
    ++rows;
  }) == 1);
  assert(rows == 3);
  assert(snapshot.append(Event{}, "Invalid") == AppendResult::INVALID);
  assert(snapshot.append(timed, "Title that cannot fit into the remaining arena") == AppendResult::NO_SPACE);
  assert(snapshot.count() == 4 && snapshot.text_bytes() == 22);

  EventSnapshot<1, 100> title;
  char utf8[99];
  std::memset(utf8, 'a', 95);
  std::memcpy(utf8 + 95, "\xE2\x82\xAC", 4);
  assert(title.append(timed, utf8) == AppendResult::ADDED);
  assert(std::strlen(title.title(title.event(0))) == 95);
  assert(title.append(timed, "Extra") == AppendResult::NO_SPACE);
  title.clear();
  assert(title.count() == 0 && title.text_bytes() == 0);
  assert(title.append(timed, "\xE1\xB9\xA2" "un") == AppendResult::ADDED);
  assert(std::strcmp(title.title(title.event(0)), "Sun") == 0);
}

static void response_coverage() {
  {
    EventSnapshot<3, 80> profiled;
    assert(decode_response("FC2C\n2026-12-02|2026-12-03|---|Default\n"
                           "2026-12-03|2026-12-04|-00|Unassigned\n"
                           "2026-12-04|2026-12-05|T82|Override\n.", 2, 0x0c, profiled) == Coverage::COMPLETE);
    assert(profiled.count() == 3 && profiled.event(0).profiles == 0x0c && profiled.event(0).source == 2);
    assert(profiled.event(1).profiles == 0 && profiled.event(2).profiles == 0x82 && profiled.event(2).tentative);
    profiled.clear();
    assert(decode_response("FC2C\n2026-12-02|2026-12-03|-z2|Invalid\n.", 0, 0, profiled) == Coverage::MALFORMED);
  }
  EventSnapshot<2, 80> scratch;
  assert(decode_response("FC1C\n.", 0, 0, scratch) == Coverage::COMPLETE);
  assert(scratch.count() == 0);
  constexpr auto response = "FC1C\n"
      "2026-12-02|2026-12-03|-|Visit | lunch\n"
      "2026-12-02T12:00:00Z|2026-12-02T12:15:00Z|T|Lunch\n.";
  assert(decode_response(response, 3, 5, scratch) == Coverage::COMPLETE);
  assert(scratch.count() == 2);
  assert(scratch.event(1).tentative && scratch.event(1).source == 3 && scratch.event(1).profiles == 5);
  assert(std::strcmp(scratch.title(scratch.event(0)), "Visit | lunch") == 0);
  assert(decode_response(response, 0, 0, scratch) == Coverage::PARTIAL);
  scratch.clear();
  assert(decode_response("FC1P\n.", 0, 0, scratch) == Coverage::PARTIAL);
  assert(decode_response("FC1C\n2026-12-02|2026-12-03|-|Missing row end.", 0, 0, scratch) ==
         Coverage::MALFORMED);
  assert(decode_response("FC1C\n2026-12-02|2026-12-03|x|Bad status\n.", 0, 0, scratch) ==
         Coverage::MALFORMED);
  assert(decode_response("FC1C\n2026-12-02|2026-12-02|-|Empty interval\n.", 0, 0, scratch) ==
         Coverage::MALFORMED);
  assert(decode_response("FC1E", 0, 0, scratch) == Coverage::MALFORMED);
}

static void view_windows() {
  const Date selected = civil_date(2026, 12, 2);
  const auto day = view_window(selected, CalendarView::DAY, true);
  assert(day.valid() && day.slice_count() == 7 && day.slice_for(selected) == 2);
  assert(day.slice(2).first.day == selected.day && day.slice(2).days == 1);
  assert(day.slice(7).days == 0);
  const auto month = view_window(civil_date(2026, 8, 15), CalendarView::MONTH, true);
  assert(month.valid() && month.range.days == 42 && month.slice_count() == 6);
  assert(month.range.first.day == civil_date(2026, 7, 27).day);
  assert(month.range.end().day == civil_date(2026, 9, 7).day);
  const auto sunday_month = view_window(civil_date(2026, 8, 15), CalendarView::MONTH, false);
  assert(sunday_month.range.first.day == civil_date(2026, 7, 26).day);
  assert(sunday_month.range.end().day == civil_date(2026, 9, 6).day);
  assert(view_window(civil_date(2027, 2, 28), CalendarView::MONTH, true).slice_count() == 4);
  assert(view_window(civil_date(2026, 12, 31), CalendarView::MONTH, true).slice_count() == 5);
  const auto schedule = view_window(selected, CalendarView::SCHEDULE, true, 255);
  assert(schedule.slice_count() == 1 && schedule.range.days == 7 && schedule.range.first.day == selected.day);
  assert(view_window(selected, CalendarView::SCHEDULE, true, 0).range.days == 1);
  assert((!Window{{selected, 42}, 1}.valid()));
  for (const int width : {460, 700, 1004, 1260}) {
    assert(week_column_at(-1, width) == -1 && week_column_at(width, width) == -1);
    for (int column = 0; column < 7; ++column) {
      assert(week_column_at(column * width / 7, width) == column);
      assert(week_column_at((column + 1) * width / 7 - 1, width) == column);
    }
  }
  for (int weeks = 4; weeks <= 6; ++weeks) {
    constexpr int height = 283;
    for (int row = 0; row < weeks; ++row) {
      assert(grid_index_at(row * height / weeks, height, weeks) == row);
      assert(grid_index_at((row + 1) * height / weeks - 1, height, weeks) == row);
    }
    assert(grid_index_at(-1, height, weeks) == -1 && grid_index_at(height, height, weeks) == -1);
  }
}

template<typename Cache>
static size_t visible(const Cache &cache, Date date, ProfileFilter filter = {}) {
  return cache.day_rows(local_day(date), filter, 0, 0, [](size_t, const Event &, const char *) {});
}

template<typename Snapshot>
struct CacheTestStorage {
  using Cache = EventRangeCache<Snapshot>;
  typename Cache::Bank first, second;
  typename Cache::Incoming scratch;
  Cache cache{first};
  CacheTestStorage() { cache.set_working_buffers(&second, &scratch); }
};

static void range_cache_refresh() {
  CacheTestStorage<EventSnapshot<6, 180>> storage;
  auto &cache = storage.cache;
  const auto first_day = civil_date(2026, 11, 30);
  const Date second_day{first_day.day + 1};
  const auto window = view_window(first_day, CalendarView::DAY, true);
  constexpr auto duplicate = "FC1C\n2026-11-30|2026-12-02|-|Family visit\n"
      "2026-11-30|2026-12-02|T|Family visit\n.";
  constexpr auto one = "FC1C\n2026-11-30|2026-12-02|-|Family visit\n.";
  constexpr auto empty = "FC1C\n.";

  assert(cache.accept(window, 0, 0, 1, duplicate, 1) == Coverage::COMPLETE);
  assert(cache.accept(window, 0, 1, 2, one, 2) == Coverage::COMPLETE);
  assert(visible(cache, first_day) == 3 && visible(cache, second_day) == 0);
  assert(visible(cache, first_day, {1, false}) == 2);
  assert(visible(cache, first_day, {2, false}) == 1);

  assert(cache.accept(window, 1, 0, 1, duplicate, 3) == Coverage::COMPLETE);
  assert(cache.snapshot().count() == 3);
  assert(visible(cache, first_day) == 3 && visible(cache, second_day) == 2);
  assert(cache.status(first_day, 0).updated == 1 && cache.status(second_day, 0).updated == 3);

  constexpr auto partial = "FC1P\n2026-11-30|2026-12-02|-|Family visit\n.";
  assert(cache.accept(window, 0, 0, 1, partial, 4) == Coverage::PARTIAL);
  assert(cache.status(first_day, 0).partial && visible(cache, first_day) == 3);
  const auto *last_good = &cache.snapshot();
  assert(cache.accept(window, 0, 0, 1, "FC1C\nbroken\n.", 5) == Coverage::MALFORMED);
  assert(&cache.snapshot() == last_good && cache.status(first_day, 0).failed);
  assert(cache.status(first_day, 0).updated == 4 && visible(cache, first_day) == 3);

  assert(cache.accept(window, 0, 0, 1, empty, 6) == Coverage::COMPLETE);
  assert(!cache.status(first_day, 0).failed && !cache.status(first_day, 0).partial);
  assert(visible(cache, first_day) == 1);
  assert(visible(cache, second_day) == 2);
  assert(cache.accept(window, 1, 0, 1, empty, 7) == Coverage::COMPLETE);
  assert(cache.snapshot().count() == 1 && visible(cache, second_day) == 0);
  assert(cache.status(second_day, 0).seen && !cache.status(second_day, 1).seen);

  const Date later{first_day.day + 7};
  const auto new_window = view_window(later, CalendarView::DAY, true);
  cache.mark_failure(new_window, 0, 0);
  assert(cache.window() == window && visible(cache, first_day) == 1);
  assert(cache.accept(new_window, 0, 0, 1, empty, 8) == Coverage::COMPLETE);
  assert(cache.window() == new_window && visible(cache, first_day) == 0);
  assert(cache.status(later, 0).seen && cache.status(later, 0).updated == 8);
}

static void empty_dates_without_working_buffers() {
  using Cache = EventRangeCache<EventSnapshot<4, 120>>;
  Cache::Bank published, spare;
  Cache::Incoming incoming;
  Cache cache(published);
  const auto monday = civil_date(2026, 11, 30);
  const auto week = view_window(monday, CalendarView::DAY, true);
  const Date tuesday{monday.day + 1};
  uint8_t changed;

  assert(cache.accept(week, 0, 0, 0, "FC1C\n.", 1, &changed) == Coverage::COMPLETE && changed == UINT8_MAX);
  assert(cache.accept(week, 1, 0, 0, "FC2C\n.", 2, &changed) == Coverage::COMPLETE && changed == 2);
  assert(cache.accept(week, 1, 0, 0, "FC1C\n.", 3, &changed) == Coverage::COMPLETE && changed == 0);
  assert(cache.status(tuesday, 0).updated == 3);
  cache.mark_failure(week, 1, 0);
  assert(cache.accept(week, 1, 0, 0, "FC2C\n.", 4, &changed) == Coverage::COMPLETE && changed == 2);
  assert(!cache.status(tuesday, 0).failed && cache.storage().published == &published);

  cache.set_working_buffers(&spare, &incoming);
  const auto trip = "FC1C\n2026-11-30|2026-12-02|-|Trip\n.";
  for (uint8_t slice : {0, 1}) assert(cache.accept(week, slice, 0, 0, trip, 5) == Coverage::COMPLETE);
  assert(cache.accept(week, 0, 1, 0, trip, 5) == Coverage::COMPLETE);
  cache.set_working_buffers(cache.storage().spare, nullptr);
  assert(cache.accept(week, 0, 0, 0, "FC2C\n.", 6, &changed) == Coverage::COMPLETE && changed == 1);
  assert(visible(cache, monday) == 1 && visible(cache, tuesday) == 1);
  assert(cache.status(monday, 1).updated == 5 && cache.status(tuesday, 0).updated == 5);

  cache.set_working_buffers(nullptr, nullptr);
  const auto next = view_window({monday.day + 7}, CalendarView::DAY, true);
  for (const char *payload : {"FC1P\n.", "FC2E\n.", "FC2C\n.!"}) {
    assert(cache.accept(next, 0, 0, 0, payload, 7) == Coverage::MALFORMED);
    assert(cache.window() == week && visible(cache, monday) == 1);
  }
  assert(cache.accept(next, 0, 0, 0, "FC2C\n.", 8, &changed) == Coverage::COMPLETE && changed == UINT8_MAX);
  assert(cache.snapshot().count() == 0 && !cache.status(monday, 1).seen);
  assert(cache.status(next.range.first, 0).seen && !cache.status(next.range.first, 1).seen);
}

static void capacity_reports_partial() {
  CacheTestStorage<EventSnapshot<2, 25>> storage;
  auto &cache = storage.cache;
  const Date date = civil_date(2026, 11, 30);
  const auto window = view_window(date, CalendarView::DAY, true);
  constexpr auto events = "FC1C\n2026-11-30|2026-12-01|-|Exercise\n"
      "2026-11-30|2026-12-01|-|Lunch\n.";
  assert(cache.accept(window, 0, 0, 1, events, 1) == Coverage::COMPLETE);
  assert(cache.accept(window, 0, 1, 2, events, 2) == Coverage::PARTIAL);
  assert(cache.status(date, 1).partial && !cache.status(date, 0).partial);
  assert(visible(cache, date, {1, false}) == 2 && visible(cache, date, {2, false}) == 0);
}

static void busy_day_navigation() {
  CacheTestStorage<EventSnapshot<3, 180>> storage;
  auto &cache = storage.cache;
  const auto monday = civil_date(2026, 11, 30);
  const Date tuesday{monday.day + 1};
  const auto week = view_window(monday, CalendarView::DAY, true);
  constexpr auto old = "FC1C\n2026-11-30|2026-12-01|-|First\n2026-11-30|2026-12-01|-|Second\n.";
  constexpr auto guest = "FC1C\n2026-12-01|2026-12-02|-|Guest\n.";
  constexpr auto current = "FC1C\n2026-12-01|2026-12-02|-|Lunch\n2026-12-01|2026-12-02|-|School\n.";
  assert(cache.accept(week, 0, 0, 0, old, 1) == Coverage::COMPLETE);
  assert(cache.accept(week, 1, 1, 0, guest, 2) == Coverage::COMPLETE);
  assert(cache.accept(week, 1, 0, 0, current, 3) == Coverage::COMPLETE);
  assert(visible(cache, tuesday) == 3 && cache.status(tuesday, 1).seen);
  assert(visible(cache, monday) == 0 && !cache.status(monday, 0).seen);
  assert(cache.accept(week, 0, 0, 0, old, 4) == Coverage::COMPLETE && visible(cache, monday) == 2);
}

static void month_range_cache() {
  CacheTestStorage<EventSnapshot<8, 250>> storage;
  auto &cache = storage.cache;
  const auto month = view_window(civil_date(2026, 12, 31), CalendarView::MONTH, true);
  const auto sunday = civil_date(2026, 12, 27);
  const auto monday = civil_date(2026, 12, 28);
  constexpr auto trip = "FC1C\n2026-12-27|2026-12-30|-|Family trip\n.";
  uint8_t changed;
  assert(cache.accept(month, 4, 0, 1, trip, 1, &changed) == Coverage::COMPLETE && changed == UINT8_MAX);
  assert(visible(cache, sunday) == 0 && visible(cache, monday) == 1);
  assert(cache.accept(month, 3, 0, 1, trip, 2, &changed) == Coverage::COMPLETE && changed == (1 << 3));
  assert(cache.snapshot().count() == 1);
  assert(visible(cache, sunday) == 1 && visible(cache, monday) == 1);
  assert(visible(cache, civil_date(2026, 12, 30)) == 0);
  assert(!cache.status(civil_date(2026, 12, 2), 0).seen);
  const auto buffers = cache.storage();
  cache.set_working_buffers(nullptr, buffers.incoming);
  assert(cache.accept(month, 4, 0, 1, trip, 3, &changed) == Coverage::COMPLETE && changed == 0);
  assert(cache.storage().published == buffers.published && !cache.storage().spare && cache.status(monday, 0).updated == 3);
  assert(cache.accept(month, 4, 0, 2, trip, 4, &changed) == Coverage::MALFORMED);
  assert(cache.storage().published == buffers.published && changed == UINT8_MAX);
  cache.set_working_buffers(buffers.spare, buffers.incoming);
  assert(cache.accept(month, 4, 0, 2, trip, 4, &changed) == Coverage::COMPLETE);
  assert(changed == ((1 << 3) | (1 << 4)) && visible(cache, sunday, {2, false}) == 1);
  cache.mark_failure(month, 3, 0);
  assert(cache.status(sunday, 0).failed && !cache.status(monday, 0).failed);
  assert(visible(cache, sunday) == 1 && visible(cache, monday) == 1);
}

static void schedule_timeline() {
  assert(schedule_columns(480, 460, 74) == 1);
  assert(schedule_columns(1024, 1004, 104) == 5);
  assert(schedule_columns(1280, 1260, 74) == 7);
  assert(schedule_day_count(1280, 1260, 74, 0) == 5);
  assert(schedule_day_count(1280, 1260, 74, 7) == 7);
  assert(schedule_day_count(480, 460, 74, 5) == 1);
  const auto day = local_day(civil_date(2026, 12, 2));
  ScheduleBlock block;
  const auto overnight = parse("2026-12-01T23:30:00Z", "2026-12-03T00:30:00Z");
  assert(schedule_block(day, overnight, block));
  assert(block.start == 0 && block.end == MINUTES_PER_DAY && block.continues_before && block.continues_after);
  assert(schedule_block(local_day({day.date.day + 1}), overnight, block));
  assert(block.start == 0 && block.end == 30 && block.continues_before && !block.continues_after);
  assert(schedule_block(local_day(civil_date(2026, 3, 29)),
      parse("2026-03-29T00:30:00Z", "2026-03-29T01:15:00Z"), block));
  assert(block.start == 30 && block.end == 135);
  assert(schedule_block(local_day(civil_date(2026, 10, 25)),
      parse("2026-10-25T01:45:00+01:00", "2026-10-25T01:15:00+00:00"), block));
  assert(block.start == 105 && block.end == 135);

  ScheduleDay timeline;
  const auto crowded = parse("2026-12-02T08:30:00Z", "2026-12-02T09:00:00Z");
  for (int index = 0; index < 4; ++index) timeline.add(day, index, crowded);
  timeline.add(day, 4, parse("2026-12-02T09:00:00Z", "2026-12-02T10:00:00Z"));
  timeline.add(day, 5, parse("2026-12-02", "2026-12-03"));
  timeline.assign_lanes();
  assert(timeline.count == 5 && timeline.hidden == 1);
  assert(timeline.all_day == 1);
  for (int lane = 0; lane < 3; ++lane) {
    assert(timeline.blocks[lane].lane == lane && timeline.blocks[lane].lanes == 3);
  }
  assert(timeline.blocks[3].lane == SCHEDULE_LANES);
  assert(timeline.blocks[4].lane == 0 && timeline.blocks[4].lanes == 1);

  ScheduleAllDayBand band;
  band.place(5, 0b001110, 2);
  band.place(6, 0b010010, 2);
  band.place(7, 0b000010, 2);
  assert(band.at(1, 0)->event == 5 && band.at(3, 0)->event == 5);
  assert(band.at(1, 0)->first == 1 && band.at(1, 0)->end == 4);
  assert(band.at(1, 1)->event == 6 && band.visible(1) == 2);
  assert(band.at(4, 0)->event == 6 && band.visible(4) == 1);
  assert(band.visible(0) == 0);
  band.clear();
  band.place(8, 0b000110, 1);
  band.place(9, 0b000010, 1);
  assert(band.visible(1) == 1 && band.at(1, 0)->event == 8 && !band.at(1, 1));
}

static void profile_assignments() {
  CalendarProfiles profiles;
  assert(profiles.load("438BE0:Élodie%7CAlex|B76ED6:Sam", "010300ff"));
  assert(profiles.count == 2 && profiles.mask() == 3);
  assert(std::strcmp(profiles.entries[0].name, "Élodie|Alex") == 0 && profiles.entries[0].colour == 0x438BE0);
  assert(profiles.sources[0] == 1 && profiles.sources[1] == 3 && profiles.sources[2] == 0 && profiles.sources[3] == 3);
  assert(profiles.first(2) == &profiles.entries[1]);

  CacheTestStorage<EventSnapshot<8, 200>> storage;
  auto &cache = storage.cache;
  const auto date = civil_date(2026, 12, 2);
  const auto window = view_window(date, CalendarView::DAY, true);
  const auto slice = window.slice_for(date);
  for (size_t source = 0; source < 3; ++source) {
    assert(cache.accept(window, slice, source, profiles.sources[source],
        "FC1C\n2026-12-02|2026-12-03|-|Family event\n.", 1) == Coverage::COMPLETE);
  }
  assert(visible(cache, date, {1, false}) == 2);
  assert(visible(cache, date, {2, false}) == 1);
  assert(visible(cache, date, {3, false}) == 2);
  assert(visible(cache, date, {0, true}) == 1);
  assert(visible(cache, date, {0, false}) == 0);
  assert(visible(cache, date) == 3);

  assert(!profiles.load("438BE0:Valid|bogus:Wrong", "0201"));
  assert(profiles.mask() == 0 && profiles.sources[0] == 0);
  assert(!profiles.load("438BE0:Broken%0Aname", "01"));
  assert(profiles.load("438BE0:Alex", "0Z"));
  assert(profiles.sources[0] == 0);
}

static void retained_calendar_bank() {
  using Cache = EventRangeCache<EventSnapshot<6, 180>>;
  Cache::Bank cached;
  const auto date = civil_date(2026, 12, 2);
  const auto window = view_window(date, CalendarView::DAY, true);
  const auto slice = window.slice_for(date);
  {
    Cache::Incoming scratch;
    Cache open(cached);
    open.set_working_buffers(nullptr, &scratch);
    assert(open.accept(window, slice, 0, 1, "FC1C\n2026-12-02|2026-12-03|-|Family event\n.", 42) == Coverage::COMPLETE);
    assert(open.storage().published == &cached);
  }
  Cache::Incoming scratch;
  Cache reopened(cached);
  assert(visible(reopened, date, {1, false}) == 1);
  const Date following{date.day + 1};
  assert(reopened.last_update({date, 1}) == 42 && reopened.last_update({following, 1}) == 0);
  assert(reopened.accept(window, slice, 0, 1, "FC1C\ntruncated", 43) == Coverage::MALFORMED);
  assert(reopened.status(date, 0).failed && visible(reopened, date, {1, false}) == 1);
  reopened.set_working_buffers(nullptr, &scratch);
  assert(reopened.accept(window, slice, 0, 1, "FC1C\nmalformed\n.", 44) == Coverage::MALFORMED);
  assert(reopened.storage().published == &cached && reopened.last_update({date, 1}) == 42);
  assert(reopened.accept(window, slice, 0, 1, "FC1C\n.", 45) == Coverage::COMPLETE);
  assert(reopened.storage().published == &cached && reopened.last_update({date, 1}) == 45);
  assert(!reopened.storage().spare && !reopened.status(date, 0).failed);
  reopened.set_working_buffers(nullptr, nullptr);
  assert(visible(reopened, date) == 0);
}

static void refresh_without_spare_bank() {
  CompactEventCache::Bank bank;
  CompactEventCache::Incoming scratch;
  CompactEventCache cache(bank);
  cache.set_working_buffers(nullptr, &scratch);
  const auto date = civil_date(2026, 12, 7);
  const auto window = view_window(date, CalendarView::SCHEDULE, true, 5);
  constexpr auto empty = "FC1C\n.";
  constexpr auto original = "FC1C\n2026-12-07|2026-12-08|-|First\n.";
  constexpr auto updated = "FC1C\n2026-12-07T10:00:00Z|2026-12-07T11:00:00Z|-|Meeting\n"
                           "2026-12-07|2026-12-08|T|Trip\n.";
  uint8_t changed;
  assert(cache.accept(window, 0, 0, 0, original, 1) == Coverage::COMPLETE);
  assert(cache.accept(window, 0, 1, 0, empty, 2) == Coverage::COMPLETE);
  assert(cache.accept(window, 0, 0, 0, updated, 3, &changed) == Coverage::COMPLETE && changed == 1);
  assert(cache.snapshot().count() == 2 && cache.snapshot().event(0).all_day);
  assert(cache.status(date, 1).seen && cache.status(date, 1).updated == 2);
  assert(cache.accept(window, 0, 1, 0, original, 4, &changed) == Coverage::COMPLETE && changed == 1);
  assert(visible(cache, date) == 3);
  cache.mark_failure(window, 0, 0);
  assert(cache.accept(window, 0, 0, 0, updated, 5, &changed) == Coverage::COMPLETE && changed == 1);
  assert(!cache.status(date, 0).failed && cache.status(date, 1).updated == 4);
  // Recovery must not move a same-time event behind a different calendar's row.
  assert(cache.snapshot().event(0).source == 0 && cache.snapshot().event(1).source == 1);
  assert(std::strcmp(cache.snapshot().title(cache.snapshot().event(0)), "Trip") == 0);
  assert(cache.accept(window, 0, 0, 0, updated, 6, &changed) == Coverage::COMPLETE && changed == 0);
  // Deleting one source still needs a transaction when other rows must survive.
  assert(cache.accept(window, 0, 1, 0, empty, 7) == Coverage::MALFORMED);
  assert(visible(cache, date) == 3 && cache.storage().published == &bank);
}

static void first_reads_without_spare_bank() {
  CompactEventCache::Bank published;
  CompactEventCache::Incoming scratch;
  CompactEventCache cache(published);
  cache.set_working_buffers(nullptr, &scratch);
  const auto date = civil_date(2026, 12, 7);
  const auto window = view_window(date, CalendarView::DAY, true);
  constexpr auto mixed = "FC1C\n2026-12-07T09:00:00Z|2026-12-07T10:00:00Z|-|Class\n"
                         "2026-12-07|2026-12-09|-|Trip\n2026-12-07|2026-12-09|-|Trip\n.";
  constexpr auto trip = "FC1C\n2026-12-07|2026-12-09|-|Trip\n2026-12-07|2026-12-09|-|Trip\n.";
  uint8_t changed;
  assert(cache.accept(window, 0, 0, 0, mixed, 1, &changed) == Coverage::COMPLETE && changed == UINT8_MAX);
  assert(cache.accept(window, 0, 1, 0, mixed, 2, &changed) == Coverage::COMPLETE && changed == 1);
  assert(cache.accept(window, 1, 0, 0, trip, 3, &changed) == Coverage::COMPLETE && changed == 2);
  assert(cache.snapshot().count() == 6 && visible(cache, date) == 6 && visible(cache, {date.day + 1}) == 2);
  assert(cache.accept(window, 0, 0, 0, mixed, 4, &changed) == Coverage::COMPLETE && changed == 0);
  assert(cache.status(date, 0).updated == 4 && !cache.storage().spare);
  // Replacing an existing source needs a transactional copy. An allocation
  // failure or a malformed new window must leave the last good data intact.
  assert(cache.accept(window, 0, 1, 0, trip, 5) == Coverage::MALFORMED);
  const auto next = view_window({date.day + 7}, CalendarView::DAY, true);
  assert(cache.accept(next, 0, 0, 0, "FC1C\n2026-12-14|2026-12-15|-|OK\nbad\n.", 6) == Coverage::MALFORMED);
  assert(cache.window() == window && visible(cache, date) == 6);
  assert(cache.accept(next, 0, 0, 0, "FC1C\n2026-12-14|2026-12-15|-|OK\n.", 7) == Coverage::COMPLETE);
  assert(cache.snapshot().count() == 1 && visible(cache, next.range.first) == 1 && !cache.status(date, 0).seen);
}

static void event_details_after_refresh() {
  CacheTestStorage<EventSnapshot<4, 200>> storage;
  auto &cache = storage.cache;
  const auto date = civil_date(2026, 12, 2);
  const auto window = view_window(date, CalendarView::DAY, true);
  const auto slice = window.slice_for(date);
  assert(cache.accept(window, slice, 0, 3, "FC1C\n2026-12-02|2026-12-05|T|Family visit\n.", 1) == Coverage::COMPLETE);
  EventSelection selected;
  assert(selected.select(cache.snapshot(), 0));
  assert(cache.accept(window, slice, 0, 3, "FC1C\ntruncated", 2) == Coverage::MALFORMED);
  assert(cache.accept(window, slice, 0, 3, "FC1C\n.", 3) == Coverage::COMPLETE);
  assert(cache.accept(window, slice, 0, 3, "FC1C\n2026-12-02|2026-12-03|-|School play\n.", 4) == Coverage::COMPLETE);
  assert(std::strcmp(selected.title, "Family visit") == 0 && selected.event.tentative && selected.event.profiles == 3);
  const auto all_day = event_dates(selected.event, date);
  assert(all_day.first.day == date.day && all_day.last.day == civil_date(2026, 12, 4).day);
  const auto timed_event = parse("2026-06-04T22:45:00Z", "2026-06-04T23:15:00Z");
  const auto timed = event_dates(timed_event, date);
  assert(timed.first.day == civil_date(2026, 6, 4).day && timed.last.day == civil_date(2026, 6, 5).day);
  assert(event_preview_template(selected.event).rfind("{% set all_day=true %}{% set first='2026-12-02' %}{% set last='2026-12-05' %}", 0) == 0);
  assert(event_preview_template(timed_event).rfind("{% set all_day=false %}{% set first=", 0) == 0);
}

static void bounded_event_preview() {
  EventPreview preview;
  assert(decode_event_preview("FCD1\nOther event\nElsewhere\nNote\nFamily visit\nCafé\nBring cake 🍰\n.", "Family visit", preview));
  assert(std::strcmp(preview.location, "Café") == 0 && std::strcmp(preview.notes, "Bring cake 🍰") == 0);
  assert(!decode_event_preview("FCD1\nFamily visit\nCafé\nOne\nFamily visit\nHall\nTwo\n.", "Family visit", preview));
  assert(preview.location[0] == '\0' && preview.notes[0] == '\0');
  assert(decode_event_preview("FCD1\nFamily visit\n\n\n.", "Family visit", preview));
  assert(!decode_event_preview("FCD0", "Family visit", preview));
  assert(!decode_event_preview("FCD1\nFamily visit\nCafé\nMissing a separator.", "Family visit", preview));
}

static void source_colours() {
  SourceColours colours;
  assert(colours.get(0) == NO_SOURCE_COLOUR);
  assert(colours.load("1E66C0|-|000000"));
  assert(colours.get(0) == 0x1E66C0);
  assert(colours.get(1) == NO_SOURCE_COLOUR);
  assert(colours.get(2) == 0);
  assert(colours.get(8) == NO_SOURCE_COLOUR);
  assert(!colours.load("FF0000|bad"));
  assert(colours.get(0) == NO_SOURCE_COLOUR);
  assert(!colours.load("-|-|-|-|-|-|-|-|FF0000"));
  assert(colours.load(""));
}

static void agenda_layout() {
  DayAgenda agenda;
  assert(agenda.rows() == 0 && agenda.clamp_scroll(73, 120, 46, 6) == 0);
  agenda.append(6);
  agenda.append(7);
  agenda.append(8);
  assert(agenda.rows() == 3);
  assert(agenda.hit(0, 46, 6) == 6);
  assert(agenda.hit(49, 46, 6) == -1);
  assert(agenda.hit(61, 46, 6) == 7);
  assert(agenda.hit(149, 46, 6) == 8);
  assert(agenda.hit(156, 46, 6) == -1);
  assert(agenda.clamp_scroll(999, 120, 46, 6) == 30);
  agenda.clear();
  assert(agenda.rows() == 0 && agenda.event_index(0) == -1);
}

static void multi_day_spanning_events() {
  ScheduleAllDayBand band;
  band.place(0, 0b0001110, 2);
  band.place(1, 0b0011000, 2);  // Overlap uses the second lane.
  band.place(2, 0b1100000, 2);
  band.place(3, 0b0010001, 2);  // Non-adjacent dates need separate tap targets.
  assert(band.end() - band.begin() == 5);
  assert(band.at(3, 0) && band.at(4, 1) && band.at(0, 0) && band.at(4, 0));
  assert(band.at(1, 0) == band.at(3, 0) && band.at(3, 0)->event == 0);
  assert(band.at(3, 1) == band.at(4, 1) && band.at(4, 1)->event == 1);
  assert(band.at(6, 0) && band.at(6, 0)->event == 2);
  assert(band.at(0, 0)->event == 3 && band.at(4, 0)->event == 3 && band.at(0, 0) != band.at(4, 0));
  band.clear();
  assert(band.begin() == band.end() && !band.at(1, 0) && !band.visible(3));
}

static void launcher_next_event() {
  const auto today = local_day(civil_date(2026, 12, 2));
  const auto tomorrow = local_day({today.date.day + 1});
  const auto window = next_window(today.date, today.instants.start + 12 * 3600);
  assert(window.tomorrow.instants.start == tomorrow.instants.start && window.tomorrow.instants.end == tomorrow.instants.end);
  const auto event = [](std::string_view start, std::string_view end) { return parse(start, end); };
  assert(next_time(event("2026-12-02T11:00:00Z", "2026-12-02T13:00:00Z"), window) == NO_NEXT_TIME);
  assert(next_time(event("2026-12-02T12:00:00Z", "2026-12-02T13:00:00Z"), window) == window.now);
  assert(next_time(event("2026-12-04T00:00:00Z", "2026-12-04T01:00:00Z"), window) == NO_NEXT_TIME);
  assert(next_time(event("2026-12-01", "2026-12-04"), window) == today.instants.start);
  assert(next_time(event("2026-12-03", "2026-12-04"), window) == tomorrow.instants.start);

  NextEvent next;
  assert(!next_result("FCN0", window, next));
  assert(!next_result("FCN1\nbroken\n.", window, next));
  assert(next_result("FCN1\n2026-12-02T12:00:00Z|2026-12-02T13:00:00Z|Lunch | family\n.", window, next));
  assert(next.found && std::strcmp(next.title, "Lunch | family") == 0);
  assert(!next.expired(window.now) && next.expired(window.now + 1));
  assert(next_result("FCN1\n2026-12-02|2026-12-03|Trip\n.", window, next));
  assert(next.found && !next.expired(window.now));
  assert(next_result("FCN1\n.", window, next) && !next.found);

  using Snapshot = EventSnapshot<8, 200>;
  CacheTestStorage<Snapshot> storage;
  auto &cache = storage.cache;
  const auto range = view_window(today.date, CalendarView::DAY, true);
  constexpr auto empty = "FC1C\n.";
  const auto first = range.slice_for(today.date);
  const auto last = range.slice_for(tomorrow.date);
  int64_t oldest = 0;
  const auto preview = [&] {
    return next_from_cache<Snapshot>(*cache.storage().published, window, 2, window.now - 120, next, oldest);
  };
  assert(cache.accept(range, first, 0, 0, empty, window.now - 18) == Coverage::COMPLETE);
  assert(cache.accept(range, last, 0, 0, "FC1C\n2026-12-03|2026-12-04|-|Holiday\n.", window.now - 10) == Coverage::COMPLETE);
  assert(cache.accept(range, first, 1, 0, "FC1C\n2026-12-02T13:00:00Z|2026-12-02T14:00:00Z|-|Lunch\n.", window.now - 5) == Coverage::COMPLETE);
  assert(!preview());
  assert(cache.accept(range, last, 1, 0, empty, window.now - 130) == Coverage::COMPLETE);
  assert(!preview());
  assert(cache.accept(range, last, 1, 0, empty, window.now) == Coverage::COMPLETE);
  assert(preview() && next.found && std::strcmp(next.title, "Lunch") == 0 && oldest == window.now - 18);
  assert(cache.accept(range, last, 1, 0, "FC1P\n.", window.now) == Coverage::PARTIAL);
  assert(!preview());
}

static void write_times() {
  EventDraftTimes draft;
  char first[24], last[24];
  assert(load_draft_times(parse("2026-12-02", "2026-12-04"), draft));
  assert(draft.all_day && std::strcmp(draft.last_date, "2026-12-03") == 0);
  assert(draft_wire_range(draft, first, last));
  assert(std::strcmp(first, "2026-12-02") == 0 && std::strcmp(last, "2026-12-04") == 0);
  std::strcpy(draft.last_date, "2026-12-02");
  assert(draft_wire_range(draft, first, last) && std::strcmp(last, "2026-12-03") == 0);

  int64_t instant = 0;
  assert(!edit_local_instant(civil_date(2026, 3, 29), "01:30", INT64_MIN, instant));
  assert(!edit_local_instant(civil_date(2026, 10, 25), "01:30", INT64_MIN, instant));
  assert(!edit_local_instant(civil_date(2026, 10, 25), "99:00", INT64_MIN, instant));
  const auto event = parse("2026-10-25T01:30:17Z", "2026-10-25T02:15:02Z");
  assert(load_draft_times(event, draft));
  assert(!draft.all_day && std::strcmp(draft.first_time, "01:30") == 0);
  assert(draft_wire_range(draft, first, last));
  assert(std::strcmp(first, "2026-10-25T01:30:17Z") == 0 && std::strcmp(last, "2026-10-25T02:15:02Z") == 0);
  std::strcpy(draft.last_time, "00:05");
  assert(!draft_wire_range(draft, first, last));
}

static void dense_day_pages() {
  AgendaPager pager;
  CompactEventCache::Incoming scratch;
  pager.source_mask = 4;
  pager.restart(2);
  constexpr auto first = "FCP1 1a2b3c4d5e6f7890\nFC1P\n2026-12-02|2026-12-03|-|First\n"
      "2026-12-02T10:00:00Z|2026-12-02T11:00:00Z|T|Second\n.";
  constexpr auto last = "FCP1 1a2b3c4d5e6f7890\nFC1C\n2026-12-02|2026-12-03|-|Last\n.";
  constexpr auto changed = "FCP1 1a2b3c4d5e6f7891\nFC1C\n.";
  assert(pager.active() && pager.offset() == 0 && !pager.can_advance());
  pager.state = pager.accept(first, 1, scratch);
  assert(pager.state == AgendaPageState::READY && pager.can_advance() && scratch.count() == 2);
  assert(scratch.event(1).source == 2 && scratch.event(1).profiles == 1 && scratch.event(1).tentative);
  ++pager.index;
  assert(pager.offset() == 2);
  assert(pager.accept(changed, 1, scratch) == AgendaPageState::CHANGED);
  assert(pager.accept("FCP1 invalid\n.", 1, scratch) == AgendaPageState::UNAVAILABLE);
  pager.state = pager.accept(last, 1, scratch);
  assert(pager.state == AgendaPageState::READY && !pager.can_advance() && scratch.count() == 1);
  assert(std::strcmp(scratch.title(scratch.event(0)), "Last") == 0);
  --pager.index;
  assert(pager.offset() == 0);
  pager.index = MAX_DAY_PAGES - 1;
  pager.state = pager.accept(first, 1, scratch);
  assert(pager.at_limit());
  pager.restart(4);
  assert(pager.source == 4 && pager.offset() == 0 && pager.accept(changed, 1, scratch) == AgendaPageState::READY);
}

int main() {
  calendar_source_storage();
  civil_dates_and_instants();
  local_days();
  month_tile_summaries();
  bounded_rows();
  response_coverage();
  view_windows();
  range_cache_refresh();
  empty_dates_without_working_buffers();
  capacity_reports_partial();
  busy_day_navigation();
  month_range_cache();
  schedule_timeline();
  profile_assignments();
  retained_calendar_bank();
  refresh_without_spare_bank();
  first_reads_without_spare_bank();
  event_details_after_refresh();
  bounded_event_preview();
  source_colours();
  agenda_layout();
  multi_day_spanning_events();
  launcher_next_event();
  write_times();
  dense_day_pages();
}
