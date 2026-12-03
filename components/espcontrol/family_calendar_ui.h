#pragma once

// Native calendar surface, also used by the optional hardware preview.
#include <new>
#include <optional>
#include <utility>

#include "button_grid_style.h"
#include "button_grid_card_sublabel.h"
#include "family_calendar_agenda.h"
#include "family_calendar_bench.h"
#include "family_calendar_cache.h"
#include "family_calendar_colours.h"
#include "family_calendar_detail.h"
#include "family_calendar_month.h"
#include "family_calendar_nav_icons.h"
#include "family_calendar_pager.h"
#include "family_calendar_profiles.h"
#include "family_calendar_schedule.h"
#include "modal_page_cover.h"

namespace espcontrol::family_calendar::ui {

enum class Action : uint8_t { BACK, PREVIOUS, TODAY, NEXT, LATER, NEXT_VIEW, ADD, EDIT, DELETE, REFRESH };
enum class ReadState { READY, LOADING, PARTIAL, STALE, UNAVAILABLE };
enum class PreviewState : uint8_t { NONE, PENDING, IN_FLIGHT, READY, UNAVAILABLE };
enum class ReadKind : uint8_t { RANGE, PREVIEW, PAGE };
constexpr int DEFAULT_PANE_TOP = 100, ROW_GAP = 6;
constexpr int AGENDA_PAD_X = 18, AGENDA_PAD_Y = 10;
constexpr int MINUTES_PER_HOUR = 60;
constexpr int EVENT_PAD_X = 12, EVENT_PAD_Y = 8, TIMED_INSET = 4;
constexpr int BAND_EDGE = 8, BAND_ROW_GAP = 6;

enum class GridGesture : uint8_t { IDLE, TAP, HORIZONTAL, VERTICAL };
constexpr int GRID_DRAG_SLOP = 7, GRID_SWIPE_DISTANCE = 40;

struct VerticalDrag {
  int last_y{0};
  bool tracking{false}, moved{false};

  int distance(int y) {
    const int delta = last_y - y;
    if (!tracking || (!moved && std::abs(delta) < GRID_DRAG_SLOP)) return 0;
    moved = true;
    return delta;
  }
};

struct Editor;

struct View {
  CompactSnapshot *fixture{nullptr};
  std::optional<CompactEventCache> cache;
  Date today, date, return_date;
  int64_t event_now{std::time(nullptr)}, next_event_change{INT64_MAX};
  uint32_t on_color{current_button_primary_color()};
  std::optional<uint32_t> custom_off_color;

  std::optional<uint32_t> event_fill(bool active) const {
    return active ? std::optional<uint32_t>{on_color} : custom_off_color;
  }

  Window window;
  CalendarView mode{CalendarView::DAY};
  CalendarView return_view{CalendarView::DAY};
  const lv_font_t *font{nullptr}, *secondary_font{nullptr};
  std::array<std::string_view, MAX_SOURCES> sources;
  char source_names[MAX_SOURCES][97]{};
  CalendarProfiles profiles;
  SourceColours source_colours;
  void *owner{nullptr};
  bool (*input_allowed)(void *){nullptr};
  void (*request_close)(void *){nullptr};
  lv_obj_t *overlay{nullptr}, *panel{nullptr}, *heading{nullptr}, *detail{nullptr};
  lv_obj_t *later{nullptr}, *read_status{nullptr};
  lv_obj_t *later_label{nullptr}, *source_button{nullptr};
  int icon_size{0}, panel_padding{0}, clock_height{0};
  lv_obj_t *date_grid{nullptr};
  lv_obj_t *detail_panel{nullptr}, *event_title{nullptr}, *event_date{nullptr}, *event_text{nullptr};
  std::array<lv_obj_t *, 4> toolbar{};
  std::array<lv_obj_t *, 3> write_actions{};
  Editor *editor{nullptr};
  uint32_t write_connection{0};
  uint8_t write_sources{0}, write_checked{0}, create_sources{0}, edit_sources{0}, delete_sources{0};
  uint8_t profile_sources{0};
  bool profile_refresh_pending{false};
  uint8_t write_probe{MAX_SOURCES};
  lv_timer_t *timeout{nullptr};
  uint32_t request{0}, last_read{0}, read_connection{0};
  uint8_t source_count{0}, source_index{0}, slice{0}, slices_remaining{0};
  uint8_t read_timeouts{0};
  bool background_refresh{false};
  int agenda_scroll{0};
  Interval agenda_day{};
  EventSelection selection;
  EventPreview preview;
  AgendaPager pager;
  PreviewState preview_state{PreviewState::NONE};
  int pane_top{DEFAULT_PANE_TOP}, pane_bottom{0}, row_height{0}, footer_height{0};
  int heading_width{0}, heading_action_width{0};
  int schedule_top{480}, schedule_scale{60}, schedule_now{-1};
  uint8_t multi_days{1}, schedule_limit{0}, schedule_band_rows{1};
  VerticalDrag drag;
  lv_display_t *scroll_display{nullptr};
  int scroll_from{-1};
  int drag_origin_y{0}, drag_origin_minute{0}, drag_velocity{0};
  uint32_t drag_sample_at{0};
  lv_point_t grid_press{};
  GridGesture grid_gesture{GridGesture::IDLE};
  bool use_12h{false}, roomy_grid{false}, wide_toolbar{false}, automatic_view{false}, diagnostics{false};
#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
  lv_display_t *bench_display{nullptr};
  uint32_t bench_started{0};
  bool bench_loaded{false}, bench_drawn{false}, bench_reported{false};
#endif
  bool time_valid{true}, monday{true}, wide_detail{false};
  char heading_text[96]{}, read_status_text[192]{};
  char detail_text[MAX_TITLE_BYTES + MAX_LOCATION_BYTES + MAX_NOTES_BYTES + 330 + MAX_PROFILES * (MAX_PROFILE_NAME_BYTES + 2)]{};
  DayAgenda agenda;
  MonthCell month[MAX_VIEW_DAYS];
  MonthMidnights month_midnights;
  ScheduleDay schedule[MAX_SLICE_DAYS];
  ScheduleAllDayBand schedule_band;
  std::array<int, SCHEDULE_ALL_DAY_ROWS> band_heights{};
  int band_viewport{0}, band_scroll{0}, band_scroll_max{0};
  bool dragging_band{false};
};

inline void destroy_editor(View &);
inline void open_editor(View &, Action);
inline void update_editor(View &);
inline bool paint_write_controls(View &);

inline View *&active() {
  static View *view = nullptr;
  return view;
}

inline bool accepts_input(const View *view) {
  return view && (!view->input_allowed || view->input_allowed(view->owner));
}

inline int timeline_days(const View &view) {
  return view.mode == CalendarView::SCHEDULE ? view.multi_days : 1;
}

inline bool shows_timeline(const View &view) {
  return view.mode == CalendarView::SCHEDULE;
}

constexpr CalendarView next_view(CalendarView mode) {
  switch (mode) {
    case CalendarView::DAY: return CalendarView::SCHEDULE;
    case CalendarView::SCHEDULE: return CalendarView::MONTH;
    case CalendarView::MONTH: return CalendarView::DAY;
  }
  return CalendarView::DAY;
}

inline const Profile *display_profile(const View &view, const Event &event) {
  return view.profiles.first(event.profiles);
}

inline const char *profile_caption(const View &view, const Event &event, const char *title,
                                   char (&buffer)[MAX_TITLE_BYTES + 33]) {
  const auto *profile = display_profile(view, event);
  const char *tentative = event.tentative ? "? " : "";
  if (!profile) {
    if (!event.tentative) return title;
    std::snprintf(buffer, sizeof(buffer), "%s%s", tentative, title);
    return buffer;
  }
  const auto first = static_cast<unsigned char>(profile->name[0]);
  const int bytes = first < 0x80 ? 1 : first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
  std::snprintf(buffer, sizeof(buffer), "[%.*s] %s%s", bytes, profile->name, tentative, title);
  return buffer;
}

template<typename T> T *allocate() {
  void *storage = heap_caps_malloc(sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return storage ? new (storage) T : nullptr;
}

template<typename T> void release(T *object) {
  if (!object) return;
  object->~T();
  heap_caps_free(object);
}

inline void release_working_buffers(CompactEventCache &cache) {
  const auto buffers = cache.storage();
  cache.set_working_buffers(nullptr, nullptr);
  release(buffers.incoming);
  release(buffers.spare);
}

inline uint32_t clear_request(View &view) {
  const uint32_t call = view.request;
  view.request = 0;
  view.write_probe = MAX_SOURCES;
  if (view.timeout) {
    lv_timer_del(view.timeout);
    view.timeout = nullptr;
  }
  return call;
}

inline void cancel_request(View &view) {
  const auto call = clear_request(view);
  if (call) ha_cancel_action_response_callback(call, "calendar preview retired");
}

inline void log_memory(const char *stage) {
  constexpr uint32_t internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  constexpr uint32_t external = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
  ESP_LOGI("family_calendar", "%s: heap free=%u min=%u largest=%u, PSRAM free=%u min=%u largest=%u",
           stage, static_cast<unsigned>(heap_caps_get_free_size(internal)),
           static_cast<unsigned>(heap_caps_get_minimum_free_size(internal)),
           static_cast<unsigned>(heap_caps_get_largest_free_block(internal)),
           static_cast<unsigned>(heap_caps_get_free_size(external)),
           static_cast<unsigned>(heap_caps_get_minimum_free_size(external)),
           static_cast<unsigned>(heap_caps_get_largest_free_block(external)));
}

#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
inline void bench_refresh_complete(lv_event_t *event) {
  auto *view = static_cast<View *>(lv_event_get_user_data(event));
  if (view != active() || !view->bench_drawn) return;
  view->bench_drawn = false;
  bench::record(bench::Drawing::REFRESH_COMPLETE);
  if (!view->bench_loaded || view->bench_reported) return;
  view->bench_reported = true;
  ESP_LOGI("family_calendar", "Data refresh completed after %u ms, rows=%u",
           static_cast<unsigned>(lv_tick_elaps(view->bench_started)),
           static_cast<unsigned>(view->cache->snapshot().count()));
  log_memory("first data refresh");
}
#endif

inline void animate_scroll(void *, int32_t);
inline void refresh_scroll(lv_event_t *);

inline void retire(View &view) {
  lv_anim_delete(&view, animate_scroll);
  if (active() == &view) active() = nullptr;
  cancel_request(view);
  if (view.overlay) lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.overlay, true);
}

inline CompactEventCache::Bank *destroy(View *view, bool retain_cache = false) {
  CompactEventCache::Bank *saved = nullptr;
  if (view->scroll_display)
    lv_display_remove_event_cb_with_user_data(view->scroll_display, refresh_scroll, view);
#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
  if (view->bench_display)
    lv_display_remove_event_cb_with_user_data(view->bench_display, bench_refresh_complete, view);
  bench::record(bench::Calendar::CLOSED);
#endif
  destroy_editor(*view);
  if (view->overlay) lv_obj_del(view->overlay);
  if (view->cache) {
    release_working_buffers(*view->cache);
    auto *published = view->cache->storage().published;
    if (retain_cache && published->window.valid()) saved = published;
    else release(published);
  }
  release(view->fixture);
  const bool diagnostics = view->diagnostics;
  release(view);
  if (diagnostics) log_memory("closed");
  return saved;
}

inline void close() {
  auto *view = active();
  if (!view || !view->diagnostics) return;
  retire(*view);
  control_modal_clear_active(ControlModalKind::FAMILY_CALENDAR);
  destroy(view);
}

inline void format_time(char *out, size_t size, int64_t seconds, bool use_12h) {
  const auto instant = static_cast<time_t>(seconds);
  std::tm local{};
  if (seconds != instant || !localtime_r(&instant, &local)) {
    std::snprintf(out, size, "--:--");
    return;
  }
  format_clock_time_without_suffix(out, size, local.tm_hour, local.tm_min, use_12h);
  if (use_12h) {
    const auto used = std::strlen(out);
    std::snprintf(out + used, size - used, " %s", local.tm_hour < 12 ? "AM" : "PM");
  }
}

inline void populate_fixture(View &view) {
  view.profiles.load("438BE0:Family|B76ED6:School", "");
  Event event;
  event.interval = {view.today.day, view.today.day + 2};
  event.all_day = true;
  event.profiles = 3;
  view.fixture->append(event, "Family visit");
  event.all_day = false;
  constexpr const char *titles[] = {"Swim practice", "School pickup", "Food shop"};
  for (int day = -1; day <= 1; ++day) {
    const auto range = local_day({view.today.day + day}).instants;
    for (int index = 0; index < (day == 0 ? 24 : 3); ++index) {
      const auto start = range.start + 8 * 3600 + index * 1800;
      event.interval = {start, start + (index % 2 == 0 ? 1800 : 3600)};
      event.profiles = index % 3;
      view.fixture->append(event, titles[index % 3]);
    }
  }
  view.fixture->sort();
}

inline ReadState coverage(const View &view, DateRange range, uint8_t step) {
  if (!view.cache) return ReadState::READY;
  size_t expected = 0, loaded = 0, complete = 0, failed = 0;
  for (int day = range.first.day; day < range.end().day; day += step) {
    expected += view.source_count;
    for (uint8_t source = 0; source < view.source_count; ++source) {
      const auto status = view.cache->status({day}, source);
      if (!status.seen) continue;
      ++loaded;
      failed += status.failed;
      complete += !status.failed && !status.partial;
    }
  }
  if (!(view.cache->window() == view.window)) {
    if (view.slices_remaining) return ReadState::LOADING;
    return loaded ? ReadState::STALE : ReadState::UNAVAILABLE;
  }
  if (loaded && !ha_api_state_connected()) return ReadState::STALE;
  if (complete == expected) return ReadState::READY;
  if (view.slices_remaining) return ReadState::LOADING;
  if (!loaded) return ReadState::UNAVAILABLE;
  return failed == loaded ? ReadState::STALE : ReadState::PARTIAL;
}

inline DateRange visible_range(const View &view) {
  return view.mode == CalendarView::DAY ? DateRange{view.date, 1} : view.window.range;
}

inline ReadState coverage(const View &view) {
  const auto step = view.cache && view.cache->window() == view.window ? view.window.days_per_slice : 1;
  return coverage(view, visible_range(view), step);
}

inline uint8_t incomplete_day_sources(const View &view) {
  if (!view.cache || view.mode != CalendarView::DAY || view.slices_remaining) return 0;
  uint8_t sources = 0;
  for (uint8_t source = 0; source < view.source_count; ++source) {
    const auto status = view.cache->status(view.date, source);
    if (status.partial && !status.failed) sources |= 1u << source;
  }
  return sources;
}

template<typename Visit>
size_t day_rows(const View &view, LocalDay day, size_t offset, size_t limit, Visit visit) {
  if (view.pager.active()) return view.pager.state == AgendaPageState::READY ?
      view.cache->storage().incoming->day_rows(day, {}, offset, limit, visit) : 0;
  return view.cache ? view.cache->day_rows(day, {}, offset, limit, visit) :
      view.fixture ? view.fixture->day_rows(day, {}, offset, limit, visit) : 0;
}

template<typename Visit>
size_t day_rows(const View &view, Date date, size_t offset, size_t limit, Visit visit) {
  return day_rows(view, local_day(date), offset, limit, visit);
}

inline int agenda_row_height(const View &view) {
  const int line = lv_font_get_line_height(view.secondary_font);
  return std::max(view.row_height, 2 * (line + AGENDA_PAD_Y));
}

inline void prepare_agenda(View &view) {
  view.agenda.clear();
  const auto day = local_day(view.date);
  view.agenda_day = day.instants;
  day_rows(view, day, 0, CompactSnapshot::CAPACITY,
           [&](size_t index, const Event &, const char *) { view.agenda.append(index); });
}

inline int month_header(const View &view);

inline void prepare_month(View &view, uint8_t changed_slices) {
  const bool whole_weeks = !view.cache || view.cache->window() == view.window;
  bool complete = false;
  const auto range = view.window.range;
  if (view.cache) {
    const auto published = view.cache->window();
    collect_month_events(view.month, view.month_midnights, range, view.cache->snapshot(), &published);
  } else {
    collect_month_events(view.month, view.month_midnights, range, *view.fixture, nullptr);
  }
  for (int index = 0; index < range.days; ++index) {
    const Date date{range.first.day + index};
    if (!whole_weeks || index % 7 == 0) complete = coverage(view, {date, 1}, 1) == ReadState::READY;
    view.month[index].complete = complete;
  }
  if (changed_slices == UINT8_MAX) {
    lv_obj_invalidate(view.date_grid);
    return;
  }
  lv_area_t area;
  lv_obj_get_coords(view.date_grid, &area);
  const int first = area.y1 + month_header(view);
  const int height = area.y2 + 1 - first;
  const int weeks = view.window.slice_count();
  for (int week = 0; week < weeks; ++week) {
    if (!(changed_slices & (1u << week))) continue;
    const lv_area_t row{area.x1, first + week * height / weeks, area.x2, first + (week + 1) * height / weeks - 1};
    lv_obj_invalidate_area(view.date_grid, &row);
  }
}

inline void measure_schedule_cards(View &view);

inline void prepare_schedule(View &view) {
  std::array<uint8_t, CompactSnapshot::CAPACITY> all_day_membership{};
  view.schedule_band.clear();
  for (int index = 0; index < timeline_days(view); ++index) {
    auto &timeline = view.schedule[index];
    timeline.count = timeline.all_day = timeline.hidden = 0;
    const auto day = local_day({view.date.day + index});
    timeline.complete = coverage(view, {day.date, 1}, 1) == ReadState::READY;
    day_rows(view, day, 0, all_day_membership.size(), [&](size_t event, const Event &entry, const char *) {
      if (entry.all_day) all_day_membership[event] |= 1u << index;
      timeline.add(day, event, entry);
    });
    timeline.assign_lanes();
  }
  // Reserve room for visible spans before placing one-day events.
  for (const bool spans : {true, false})
    for (size_t event = 0; event < all_day_membership.size(); ++event) {
      const auto days = all_day_membership[event];
      if (days && static_cast<bool>(days & (days - 1)) == spans)
        view.schedule_band.place(static_cast<uint8_t>(event), days, view.schedule_band_rows);
    }
}

inline Window selected_window(const View &view) {
  return view_window(view.date, view.mode, view.monday, timeline_days(view));
}

inline int schedule_header(const View &view) { return view.row_height + view.band_viewport; }

inline void invalidate_schedule_scroll(const View &view, int previous);

inline void refresh_scroll(lv_event_t *event) {
  auto &view = *static_cast<View *>(lv_event_get_user_data(event));
  const int previous = std::exchange(view.scroll_from, -1);
  if (previous >= 0 && previous != view.schedule_top && active() == &view && shows_timeline(view) &&
      lv_obj_is_visible(view.date_grid)) invalidate_schedule_scroll(view, previous);
}

inline int schedule_scroll_limit(const View &view) {
  const int viewport = view.pane_bottom - view.pane_top - schedule_header(view);
  return std::max(0, MINUTES_PER_DAY - viewport * view.schedule_scale / view.row_height);
}

inline void scroll_schedule(View &view, int minute) {
  const int top = std::clamp(minute, 0, schedule_scroll_limit(view));
  if (top == view.schedule_top) return;
  const int previous = view.schedule_top;
  view.schedule_top = top;
  if (!view.scroll_display) return invalidate_schedule_scroll(view, previous);
  // Several pointer samples can arrive before the glass updates. Damage only
  // the move from the last painted offset to the latest one, once per refresh.
  if (view.scroll_from < 0) {
    view.scroll_from = previous;
    lv_display_send_event(view.scroll_display, LV_EVENT_REFR_REQUEST, nullptr);
  }
}

inline void animate_scroll(void *owner, int32_t minute) {
  auto &view = *static_cast<View *>(owner);
  if (active() == &view && accepts_input(&view) && shows_timeline(view) &&
      !view.editor && !view.selection.open) scroll_schedule(view, minute);
}

inline void center_schedule(View &view) {
  lv_anim_delete(&view, animate_scroll);
  const bool today = view.date.day <= view.today.day && view.today.day < view.date.day + timeline_days(view);
  const int now = today ? local_minute(std::time(nullptr)) : -1;
  view.schedule_now = now;
  scroll_schedule(view, now < 0 ? 8 * 60 : now - 90);
}

inline const char *weekday_caption(Date date) {
  constexpr const char *days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  return espcontrol_i18n(days[weekday(date)]);
}

inline void format_event_date(char *text, size_t size, Date date) {
  const auto fields = civil_fields(date);
  std::snprintf(text, size, "%d %s %d", fields.day, calendar_month_name(fields.month), fields.year);
}

inline void render_event_text(View &view) {
  lv_label_set_text_static(view.event_title, view.selection.title);
  const auto &event = view.selection.event;
  const auto dates = event_dates(event, view.date);
  char first[64], last[64];
  format_event_date(first, sizeof(first), dates.first);
  const bool spans = dates.first.day != dates.last.day;
  if (spans) format_event_date(last, sizeof(last), dates.last);
  if (spans) lv_label_set_text_fmt(view.event_date, "%s – %s", first, last);
  else lv_label_set_text(view.event_date, first);
  if (event.all_day) {
    std::snprintf(view.detail_text, sizeof(view.detail_text), "%s", espcontrol_i18n("All day"));
  } else {
    char start[16], end[16];
    format_time(start, sizeof(start), event.interval.start, view.use_12h);
    format_time(end, sizeof(end), event.interval.end, view.use_12h);
    std::snprintf(view.detail_text, sizeof(view.detail_text), "%s – %s", start, end);
  }
  const auto append_line = [&](const char *text) {
    const auto used = std::strlen(view.detail_text);
    if (used + 1 < sizeof(view.detail_text))
      std::snprintf(view.detail_text + used, sizeof(view.detail_text) - used, "\n%s", text);
  };
  if (event.tentative) append_line(espcontrol_i18n("Tentative"));
  for (uint8_t index = 0; index < view.profiles.count; ++index)
    if (event.profiles & (1u << index)) append_line(view.profiles.entries[index].name);
  if (event.source < view.source_count) {
    append_line(view.source_names[event.source]);
    if (!ha_api_state_connected() || !((view.edit_sources | view.delete_sources) & (1u << event.source)))
      append_line(espcontrol_i18n("Read-only"));
  }
  switch (view.preview_state) {
    case PreviewState::NONE: break;
    case PreviewState::PENDING:
    case PreviewState::IN_FLIGHT: append_line(espcontrol_i18n("Loading")); break;
    case PreviewState::UNAVAILABLE: append_line(espcontrol_i18n("Location and notes unavailable")); break;
    case PreviewState::READY:
      if (view.preview.location[0]) {
        append_line("");
        append_line(espcontrol_i18n("Location"));
        append_line(view.preview.location);
      }
      if (view.preview.notes[0]) {
        append_line("");
        append_line(espcontrol_i18n("Notes"));
        append_line(view.preview.notes);
      }
      break;
  }
  lv_label_set_text_static(view.event_text, view.detail_text);
}

inline void layout_footer(View &view, const char *status, bool action, bool loading = false) {
  constexpr int inset = 6;
  const int bottom = lv_obj_get_style_height(view.panel, LV_PART_MAIN) - 2 * view.panel_padding;
  lv_point_t text_size{};
  if (*status) {
    lv_text_get_size(&text_size, status, view.secondary_font,
                     lv_obj_get_style_text_letter_space(view.read_status, LV_PART_MAIN),
                     lv_obj_get_style_text_line_space(view.read_status, LV_PART_MAIN),
                     lv_obj_get_style_width(view.read_status, LV_PART_MAIN), LV_TEXT_FLAG_NONE);
  }
  const int button = action ? lv_obj_get_style_height(view.later, LV_PART_MAIN) : 0;
  const int height = std::max<int>(text_size.y, button);
  // Keep the last settled grid height while a silent refresh is in flight.
  if (!loading || height) view.footer_height = height ? height + inset : 0;
  view.pane_bottom = bottom - view.footer_height;
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.later, !action);
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.read_status, !*status);
  lv_label_set_text_static(view.read_status, status);
  if (action) lv_obj_set_y(view.later, bottom - (height + button) / 2);
  if (*status) lv_obj_set_y(view.read_status, bottom - (height + text_size.y) / 2);
  lv_obj_set_height(view.date_grid, view.pane_bottom - view.pane_top);
  lv_obj_set_height(view.detail_panel, view.pane_bottom - lv_obj_get_style_y(view.detail_panel, LV_PART_MAIN));
}

// Recompute only after a snapshot/view change or a timed event boundary.
inline void schedule_event_change(View &view) {
  view.next_event_change = INT64_MAX;
  auto scan = [&](const auto &events) {
    for (size_t i = 0; i < events.count(); ++i) {
      const auto &event = events.event(i);
      if (event.all_day || event.interval.end <= view.event_now) continue;
      const auto change = event.interval.start > view.event_now ? event.interval.start : event.interval.end;
      view.next_event_change = std::min(view.next_event_change, change);
    }
  };
  if (view.pager.active()) {
    if (view.pager.state == AgendaPageState::READY && view.cache && view.cache->storage().incoming)
      scan(*view.cache->storage().incoming);
  } else if (view.cache) scan(view.cache->snapshot());
  else if (view.fixture) scan(*view.fixture);
}

inline void update_event_clock(View &view, int64_t now) {
  const bool crossed = now < view.event_now || now >= view.next_event_change;
  view.event_now = now;
  if (crossed) {
    schedule_event_change(view);
    lv_obj_invalidate(view.date_grid);
  }
}

inline void render(View &view, uint8_t changed_slices = UINT8_MAX) {
  view.background_refresh = false;
  schedule_event_change(view);
  const auto date = civil_fields(view.date);
  const bool month = view.mode == CalendarView::MONTH;
  const bool schedule = shows_timeline(view);
  const bool agenda = view.mode == CalendarView::DAY;
  if (month) std::snprintf(view.heading_text, sizeof(view.heading_text), "%s %d", calendar_month_name(date.month), date.year);
  else if (agenda) std::snprintf(view.heading_text, sizeof(view.heading_text), "%s %d %s", weekday_caption(view.date),
                                 date.day, calendar_month_name(date.month));
  else view.heading_text[0] = '\0';
  const bool detail_open = view.selection.open;
  const bool calendar_ready = view.time_valid && (view.cache || view.fixture);
  const bool paging = view.pager.active();
  const bool connected = ha_api_state_connected();
  const bool add_event = paint_write_controls(view);
  const char *heading = detail_open ? espcontrol_i18n("Event details") : paging ? view.source_names[view.pager.source] :
      view.time_valid ? view.heading_text : espcontrol_i18n("Calendar");
  lv_obj_set_width(view.heading, view.heading_width -
      (add_event && !view.wide_toolbar ? view.heading_action_width : 0));
  lv_obj_set_style_text_font(view.heading, view.time_valid && !detail_open && !paging &&
      (month || agenda) ? view.font : view.secondary_font, LV_PART_MAIN);
  lv_label_set_text_static(view.heading, heading);
  lv_obj_set_state(view.toolbar[1], LV_STATE_DISABLED, !view.time_valid);
  lv_obj_invalidate(view.toolbar[3]);
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.detail_panel, !detail_open);
  for (auto *button : view.toolbar) lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(button, detail_open);
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.source_button, detail_open || !paging || !connected ||
      (view.pager.source_mask & (view.pager.source_mask - 1)) == 0);
  if (paging && !detail_open) {
    lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.toolbar[0], !connected || view.pager.index == 0 ||
        view.pager.state == AgendaPageState::LOADING);
    lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.toolbar[1], true);
    lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.toolbar[2], !connected || !view.pager.can_advance());
    lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.toolbar[3], true);
  }
  if (!calendar_ready) {
    lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.date_grid, true);
    layout_footer(view, "", false);
    lv_label_set_text_static(view.detail, espcontrol_i18n(view.time_valid ? "Choose a Home Assistant calendar" :
                                                         "Waiting for time"));
    return;
  }
  const auto state = paging ? (view.pager.state == AgendaPageState::READY ? ReadState::READY : ReadState::LOADING) :
      view.slices_remaining ? ReadState::LOADING : coverage(view);
  const bool hide_calendar = detail_open && !view.wide_detail;
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.date_grid, hide_calendar);
  if (!hide_calendar && changed_slices) {
    if (schedule) prepare_schedule(view);
    else if (month) prepare_month(view, changed_slices);
    if (agenda) prepare_agenda(view);
    if (!month) lv_obj_invalidate(view.date_grid);
  }
  const bool can_retry = paging && connected && (view.pager.state == AgendaPageState::UNAVAILABLE ||
      view.pager.state == AgendaPageState::CHANGED);
  const bool more = !paging && connected && incomplete_day_sources(view);
  lv_label_set_text_static(view.later_label, espcontrol_i18n(can_retry ? "Retry" : "More"));
  const char *status = "";
  switch (state) {
    case ReadState::READY:
    case ReadState::LOADING: break;
    case ReadState::PARTIAL: status = espcontrol_i18n("Partial calendar data"); break;
    case ReadState::STALE: {
      status = espcontrol_i18n(ha_api_state_connected() ? "Calendar may be out of date" : "Offline");
      const auto updated = view.cache->last_update(visible_range(view));
      if (updated) {
        char time[16];
        format_time(time, sizeof(time), updated, view.use_12h);
        const auto timestamp = static_cast<time_t>(updated);
        std::tm local{};
        if (localtime_r(&timestamp, &local)) {
          const auto today = civil_fields(view.today);
          if (today.year == local.tm_year + 1900 && today.month == local.tm_mon + 1 && today.day == local.tm_mday)
            std::snprintf(view.read_status_text, sizeof(view.read_status_text), "%s\n%s %s", status, espcontrol_i18n("Last refresh"), time);
          else
            std::snprintf(view.read_status_text, sizeof(view.read_status_text), "%s\n%s %d %s %s", status, espcontrol_i18n("Last refresh"),
                          local.tm_mday, calendar_month_name(local.tm_mon + 1), time);
          status = view.read_status_text;
        }
      }
      break;
    }
    case ReadState::UNAVAILABLE: status = espcontrol_i18n(ha_api_state_connected() ? "Calendar unavailable" : "Offline · date not loaded"); break;
  }
  if (!detail_open && state == ReadState::READY) {
    const bool grid_empty = month ?
        std::none_of(view.month, view.month + view.window.range.days, [](const MonthCell &cell) { return cell.total; }) :
        schedule && std::none_of(view.schedule, view.schedule + timeline_days(view),
            [](const ScheduleDay &day) { return day.count || day.all_day; });
    if (grid_empty) status = espcontrol_i18n("No events");
  }
  if (view.read_timeouts && ha_api_state_connected() &&
      view.read_connection == ha_read_coordinator().connection_generation())
    status = espcontrol_i18n("Calendar timed out\nCheck action permissions");
  if (paging) {
    switch (view.pager.state) {
      case AgendaPageState::LOADING: status = ""; break;
      case AgendaPageState::UNAVAILABLE: status = espcontrol_i18n(ha_api_state_connected() ? "Calendar unavailable" : "Offline"); break;
      case AgendaPageState::CHANGED: status = espcontrol_i18n("Calendar changed"); break;
      case AgendaPageState::READY:
        if (!connected) status = espcontrol_i18n("Offline");
        else if (view.pager.at_limit()) status = espcontrol_i18n("Calendar limit reached");
        else {
          std::snprintf(view.read_status_text, sizeof(view.read_status_text), "%s %u", espcontrol_i18n("Page"),
                        static_cast<unsigned>(view.pager.index + 1));
          status = view.read_status_text;
        }
        break;
    }
  }
  const bool loading = paging ? view.pager.state == AgendaPageState::LOADING : state == ReadState::LOADING;
  const int previous_bottom = view.pane_bottom;
  layout_footer(view, status, !detail_open && (more || can_retry), loading);
  if (!hide_calendar && schedule && (changed_slices || view.pane_bottom != previous_bottom)) {
    measure_schedule_cards(view);
    scroll_schedule(view, view.schedule_top);
  }
  if (!hide_calendar && agenda)
    view.agenda_scroll = view.agenda.clamp_scroll(view.agenda_scroll, view.pane_bottom - view.pane_top,
                                                  agenda_row_height(view), ROW_GAP);
  const bool empty = agenda && !view.agenda.rows();
  lv_label_set_text_static(view.detail, !hide_calendar && state == ReadState::READY && empty ?
      espcontrol_i18n("No events") : "");
}

inline bool format_utc(int64_t seconds, char (&text)[24]) {
  const auto timestamp = static_cast<time_t>(seconds);
  std::tm utc{};
  return seconds == timestamp && gmtime_r(&timestamp, &utc) &&
      std::strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &utc);
}

inline void read_next(View &view, bool navigating = false);

inline void advance_read(View &view) {
  if (++view.source_index == view.source_count && --view.slices_remaining) {
    view.slice = (view.slice + 1) % view.window.slice_count();
    view.source_index = 0;
  }
}

inline void settle_range(View &view) {
  if (view.slices_remaining) return;
  view.last_read = lv_tick_get();
  if (view.cache && !view.pager.active()) release_working_buffers(*view.cache);
}

inline void queue_reads(View &view) {
  if (!view.slices_remaining && view.preview_state != PreviewState::PENDING) return;
  // Leave the native API callback before registering another response.
  view.timeout = lv_timer_create([](lv_timer_t *) {
    if (auto *current = active()) {
      clear_request(*current);
      read_next(*current);
    }
  }, 1, nullptr);
  if (view.timeout) return;
  const bool failed_range = view.slices_remaining != 0;
  while (view.slices_remaining) {
    view.cache->mark_failure(view.window, view.slice, view.source_index);
    advance_read(view);
  }
  if (failed_range) settle_range(view);
  if (view.preview_state == PreviewState::PENDING) {
    view.preview_state = PreviewState::UNAVAILABLE;
    render_event_text(view);
  }
}

inline void finish_read(View &view, bool succeeded, uint8_t changed_slices = UINT8_MAX) {
  if (!succeeded) view.cache->mark_failure(view.window, view.slice, view.source_index);
  advance_read(view);
  settle_range(view);
  const bool pending_slices = view.slices_remaining != 0;
  queue_reads(view);
  // A failed timer can change coverage for every remaining week.
  if (pending_slices && !view.slices_remaining) changed_slices = UINT8_MAX;
  if (view.background_refresh && !changed_slices) {
    view.background_refresh = view.slices_remaining != 0;
    return;
  }
  render(view, changed_slices);
}

inline void finish_preview(View &view, bool succeeded) {
  view.preview_state = succeeded ? PreviewState::READY : PreviewState::UNAVAILABLE;
  if (view.selection.open) render_event_text(view);
  queue_reads(view);
}

inline void accept(uint32_t call, uint32_t connection, ReadKind kind, bool profiled,
                   const esphome::api::ActionResponse &response) {
  auto *view = active();
  if (!view || view->request != call) return;
#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
  bench::record(bench::Calendar::REPLY);
#endif
  clear_request(*view);
  bool succeeded = false;
  auto page_state = AgendaPageState::UNAVAILABLE;
  uint8_t changed_slices = UINT8_MAX;
  if (response.is_success() && ha_api_state_connected() &&
      connection == ha_read_coordinator().connection_generation()) {
    const auto json = response.get_json();
    const auto *payload = profiled ? json["response"]["events"].as<const char *>() : json["response"].as<const char *>();
    const auto limit = kind == ReadKind::PREVIEW ? MAX_DETAIL_RESPONSE_BYTES :
        kind == ReadKind::PAGE ? MAX_PAGE_RESPONSE_BYTES : MAX_RESPONSE_BYTES;
    const auto size = payload ? strnlen(payload, limit + 1) : 0;
    if (size && size <= limit) {
      if (kind == ReadKind::PAGE) {
        if (view->pager.active()) {
          if (auto *incoming = view->cache->prepare_incoming(allocate<CompactEventCache::Incoming>))
            page_state = view->pager.accept({payload, size}, view->profiles.sources[view->pager.source], *incoming);
        }
      } else if (kind == ReadKind::PREVIEW) succeeded = decode_event_preview({payload, size}, view->selection.title, view->preview);
      else {
        succeeded = view->cache->accept(view->window, view->slice, view->source_index,
                                       view->profiles.sources[view->source_index], {payload, size},
                                       std::time(nullptr), &changed_slices, allocate<CompactEventCache::Bank>,
                                       allocate<CompactEventCache::Incoming>) != Coverage::MALFORMED;
      }
    }
  }
#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
  if (kind == ReadKind::RANGE && succeeded) {
    view->bench_loaded = true;
    bench::record(bench::Calendar::DECODED);
  }
#endif
  if (kind == ReadKind::PAGE) {
    view->pager.state = page_state;
    render(*view);
  } else if (kind == ReadKind::PREVIEW) finish_preview(*view, succeeded);
  else finish_read(*view, succeeded, changed_slices);
#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
  if (kind == ReadKind::RANGE && succeeded) bench::record(bench::Calendar::UPDATED);
#endif
  if (view->diagnostics) log_memory("action settled");
}

inline bool add_profile_names(esphome::api::HomeassistantActionRequest &request, const CalendarProfiles &profiles,
                              std::string &wire) {
  JsonDocument json;
  auto names = json.to<JsonArray>();
  for (uint8_t index = 0; index < profiles.count; ++index)
    names.add(static_cast<const char *>(profiles.entries[index].name));
  if (json.overflowed() || !serializeJson(json, wire)) return false;
  ha_action_add_data(request, "profile_names", wire.c_str());
  return true;
}

inline bool send_calendar_read(View &view, std::string_view entity, Interval interval, const char *projection,
                               ReadKind kind, bool profiled = false) {
  if (!ha_api_state_connected() || !ha_internal_heap_available("calendar read")) return false;
  char start[24], end[24];
  if (!interval.valid() || !format_utc(interval.start, start) || !format_utc(interval.end, end)) return false;
  // The other dashboard actions use low call-id ranges.
  static uint32_t sequence = 0;
  const uint32_t call = 0x43000000u | (++sequence & 0x00ffffffu);
  esphome::api::HomeassistantActionRequest request;
  std::string names;
  char offset[6];
  const bool page = kind == ReadKind::PAGE;
  if (!ha_action_begin(request, profiled ? "espcontrol_calendar.panel" : "calendar.get_events", false,
                       profiled ? 5 + page : 3, call)) return false;
  request.wants_response = true;
  if (profiled) {
    ha_action_add_data(request, "command", "events");
    if (!add_profile_names(request, view.profiles, names)) return false;
    if (page) {
      std::snprintf(offset, sizeof(offset), "%u", static_cast<unsigned>(view.pager.offset()));
      ha_action_add_data(request, "offset", offset);
    }
  } else {
    ha_set_action_string(request.response_template, projection);
  }
  auto &target = request.data.emplace_back();
  ha_set_action_string(target.key, "entity_id");
  target.value = decltype(target.value)(entity.data(), entity.size());
  ha_action_add_data(request, profiled ? "start" : "start_date_time", start);
  ha_action_add_data(request, profiled ? "end" : "end_date_time", end);
  const auto connection = ha_read_coordinator().connection_generation();
  view.timeout = lv_timer_create([](lv_timer_t *timer) {
    auto *current = active();
    if (!current) return;
    const auto read_kind = static_cast<ReadKind>(reinterpret_cast<uintptr_t>(lv_timer_get_user_data(timer)));
    cancel_request(*current);
    if (read_kind == ReadKind::PAGE) {
      current->pager.state = AgendaPageState::UNAVAILABLE;
      return render(*current);
    }
    if (read_kind == ReadKind::PREVIEW) return finish_preview(*current, false);
    if (ha_api_state_connected() && current->read_connection == ha_read_coordinator().connection_generation())
      current->read_timeouts |= 1u << current->source_index;
    finish_read(*current, false);
  }, 12000, reinterpret_cast<void *>(static_cast<uintptr_t>(kind)));
  if (!view.timeout) return false;
  view.request = call;
  if (!ha_register_action_response_callback(call, [call, connection, kind, profiled](const esphome::api::ActionResponse &response) {
        accept(call, connection, kind, profiled, response);
      }) || !ha_action_send(request)) {
    cancel_request(view);
    return false;
  }
#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
  bench::record(bench::Calendar::REQUEST);
#endif
  return true;
}

inline bool send_read(View &view) {
  const auto range = view.window.slice(view.slice);
  return send_calendar_read(view, view.sources[view.source_index], {local_midnight(range.first), local_midnight(range.end())},
                            RESPONSE_TEMPLATE, ReadKind::RANGE, view.profile_sources & (1u << view.source_index));
}

inline bool send_preview(View &view) {
  if (!ha_api_state_connected() || !ha_internal_heap_available("calendar event details")) return false;
  const auto &event = view.selection.event;
  const auto day = local_day(event_dates(event, view.date).first);
  const auto projection = event_preview_template(event);
  return send_calendar_read(view, view.sources[event.source], day.instants, projection.c_str(), ReadKind::PREVIEW);
}

inline void show_agenda_page(View &view) {
  cancel_request(view);
  view.agenda_scroll = 0;
  view.pager.state = AgendaPageState::LOADING;
  const bool profiled = view.profile_sources & (1u << view.pager.source);
  const auto projection = profiled ? std::string{} : agenda_page_template(view.pager.offset());
  if (!send_calendar_read(view, view.sources[view.pager.source], local_day(view.date).instants,
                          projection.c_str(), ReadKind::PAGE, profiled)) view.pager.state = AgendaPageState::UNAVAILABLE;
  render(view);
}

inline void read_next(View &view, bool navigating) {
  if (view.selection.open && view.preview_state == PreviewState::PENDING) {
    view.preview_state = PreviewState::IN_FLIGHT;
    if (send_preview(view)) {
      if (navigating) render(view);
      return;
    }
    view.preview_state = PreviewState::UNAVAILABLE;
    render_event_text(view);
  }
  bool failed = false;
  while (view.slices_remaining) {
    if (!(view.read_timeouts & (1u << view.source_index)) && send_read(view)) break;
    failed = true;
    view.cache->mark_failure(view.window, view.slice, view.source_index);
    advance_read(view);
  }
  settle_range(view);
  if (navigating || failed) render(view);
}

inline void show_range(View &view, bool background = false) {
  if (view.editor) return;
  if (view.pager.active()) {
    view.pager.restart(view.pager.source);
    return show_agenda_page(view);
  }
  const auto window = selected_window(view);
  view.background_refresh = background && view.window == window && !view.selection.open &&
      !view.read_timeouts && coverage(view) == ReadState::READY;
  if (!(view.window == window)) view.band_scroll = 0;
  view.window = window;
  if (view.cache && view.time_valid) {
    if (view.preview_state == PreviewState::IN_FLIGHT) view.preview_state = PreviewState::PENDING;
    cancel_request(view);
    view.read_timeouts = 0;
    view.read_connection = ha_read_coordinator().connection_generation();
    view.last_read = lv_tick_get();
    view.slice = view.window.slice_for(view.date);
    view.source_index = 0;
    view.slices_remaining = view.mode == CalendarView::MONTH ? view.window.slice_count() : 1;
    return read_next(view, !view.background_refresh);
  }
  render(view);
}

inline void pager_action(View &view, Action action) {
  auto &pager = view.pager;
  if (action == Action::BACK) {
    cancel_request(view);
    view.agenda_scroll = pager.previous_scroll;
    pager = {};
    release_working_buffers(*view.cache);
    return show_range(view);
  }
  if (!ha_api_state_connected()) return;
  if (action == Action::TODAY) {
    uint8_t source = pager.source;
    do { source = (source + 1) % view.source_count; } while (!(pager.source_mask & (1u << source)));
    pager.restart(source);
  } else if (action == Action::LATER && pager.state != AgendaPageState::LOADING) {
    if (pager.state == AgendaPageState::CHANGED) pager.restart(pager.source);
  } else if (action == Action::NEXT && pager.can_advance()) {
    ++pager.index;
  } else if (action == Action::PREVIOUS && pager.index && pager.state != AgendaPageState::LOADING) {
    --pager.index;
  } else return;
  show_agenda_page(view);
}

inline void perform_action(Action action) {
  auto *view = active();
  if (!accepts_input(view) || view->editor) return;
  lv_anim_delete(view, animate_scroll);
  if (!view->time_valid && action != Action::BACK) return;
  if (action == Action::ADD || action == Action::EDIT || action == Action::DELETE)
    return open_editor(*view, action);
  if (view->selection.open) {
    if (action != Action::BACK) return;
    const bool preview_pending = view->preview_state == PreviewState::IN_FLIGHT;
    view->selection.open = false;
    view->preview_state = PreviewState::NONE;
    if (preview_pending) {
      cancel_request(*view);
      return read_next(*view, true);
    }
    return render(*view);
  }
  if (view->pager.active()) return pager_action(*view, action);
  if (action == Action::LATER && view->mode == CalendarView::DAY) {
    if (!ha_api_state_connected()) return;
    const auto sources = incomplete_day_sources(*view);
    if (!sources) return;
    view->pager.source_mask = sources;
    view->pager.previous_scroll = view->agenda_scroll;
    uint8_t source = 0;
    while (!(sources & (1u << source))) ++source;
    view->pager.restart(source);
    return show_agenda_page(*view);
  }
  if (action == Action::BACK) {
    if (view->return_view == CalendarView::DAY) {
      if (view->request_close) return view->request_close(view->owner);
      return close();
    }
    view->mode = view->return_view;
    view->return_view = CalendarView::DAY;
    view->date = view->return_date;
    view->agenda_scroll = 0;
    if (view->window == selected_window(*view)) return render(*view);
    return show_range(*view);
  }
  const bool schedule = shows_timeline(*view);
  const int step = timeline_days(*view);
  switch (action) {
    case Action::BACK: break;
    case Action::ADD: case Action::EDIT: case Action::DELETE: break;
    case Action::NEXT_VIEW:
      if (!view->cache && !view->fixture) return;
      view->mode = next_view(view->mode);
      view->return_view = CalendarView::DAY;
      view->agenda_scroll = 0;
      if (shows_timeline(*view)) center_schedule(*view);
      break;
    case Action::REFRESH:
      if (!view->cache || view->slices_remaining) return;
      break;
    case Action::PREVIOUS:
      view->date = view->mode == CalendarView::MONTH ? move_month(view->date, -1) : Date{view->date.day - step};
      view->agenda_scroll = 0;
      break;
    case Action::TODAY:
      view->date = view->today;
      view->agenda_scroll = 0;
      if (schedule) center_schedule(*view);
      break;
    case Action::NEXT:
      view->date = view->mode == CalendarView::MONTH ? move_month(view->date, 1) : Date{view->date.day + step};
      view->agenda_scroll = 0;
      break;
    case Action::LATER: return;
  }
  show_range(*view);
}

inline void on_action(lv_event_t *event) {
  perform_action(static_cast<Action>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event))));
}

inline void open_event(View &view, size_t index) {
  const bool selected = view.pager.active() ? view.selection.select(*view.cache->storage().incoming, index) :
      view.selection.select(view.cache ? view.cache->snapshot() : *view.fixture, index);
  if (!selected) return;
  view.preview = {};
  view.preview_state = view.cache && view.selection.event.source < view.source_count ? PreviewState::PENDING : PreviewState::NONE;
  render_event_text(view);
  render(view);
  lv_obj_scroll_to_y(view.detail_panel, 0, LV_ANIM_OFF);
  if (view.preview_state == PreviewState::PENDING && !view.request && !view.timeout) read_next(view);
}

inline void draw_text(lv_layer_t *layer, const lv_font_t *font, const char *text,
                      lv_area_t area, lv_color_t color, lv_text_align_t alignment,
                      lv_opa_t opacity = LV_OPA_COVER) {
  const auto original = layer->_clip_area;
  const lv_area_t clip{std::max(original.x1, area.x1), std::max(original.y1, area.y1),
                       std::min(original.x2, area.x2), std::min(original.y2, area.y2)};
  if (clip.x1 > clip.x2 || clip.y1 > clip.y2) return;
  lv_draw_label_dsc_t label;
  lv_draw_label_dsc_init(&label);
  label.font = font;
  label.text = text;
  label.text_local = 1;
  label.color = color;
  label.opa = opacity;
  label.align = alignment;
  layer->_clip_area = clip;
  lv_draw_label(layer, &label, &area);
  layer->_clip_area = original;
}

inline bool intersects_clip(const lv_layer_t *layer, const lv_area_t &area) {
  const auto &clip = layer->_clip_area;
  return area.x1 <= clip.x2 && area.x2 >= clip.x1 && area.y1 <= clip.y2 && area.y2 >= clip.y1;
}

inline void draw_fill(lv_layer_t *layer, const lv_area_t &area, lv_color_t color, int radius = 0) {
  if (!intersects_clip(layer, area)) return;
  lv_draw_rect_dsc_t rect;
  lv_draw_rect_dsc_init(&rect);
  rect.bg_opa = LV_OPA_COVER;
  rect.bg_color = color;
  const auto &clip = layer->_clip_area;
  const bool flat = (clip.x1 >= area.x1 + radius && clip.x2 <= area.x2 - radius) ||
                    (clip.y1 >= area.y1 + radius && clip.y2 <= area.y2 - radius);
  rect.radius = flat ? 0 : radius;
  lv_draw_rect(layer, &rect, &area);
}

inline uint32_t calendar_tint(uint32_t background, uint32_t colour, unsigned weight) {
  const auto channel = [&](unsigned shift) {
    return ((((background >> shift) & 255u) * (100 - weight) + ((colour >> shift) & 255u) * weight) / 100) << shift;
  };
  return channel(16) | channel(8) | channel(0);
}

inline void draw_source_accent(lv_layer_t *layer, const lv_area_t &card, uint32_t colour) {
  if (lv_area_get_height(&card) < 12 || lv_area_get_width(&card) < 20) return;
  draw_fill(layer, {card.x1 + 2, card.y1 + 4, card.x1 + 5, card.y2 - 4}, lv_color_hex(colour), 2);
}

template<typename Snapshot>
void draw_agenda_rows(const View &view, lv_layer_t *layer, const lv_area_t &area, const Snapshot &events) {
  const auto &theme = current_theme();
  const auto foreground = lv_color_hex(theme.text_primary);
  const auto secondary = lv_color_hex(theme.text_muted);
  const int height = agenda_row_height(view);
  const int step = height + ROW_GAP;
  const int line = lv_font_get_line_height(view.secondary_font);
  const auto &clip = layer->_clip_area;
  const int first_y = std::max(area.y1, clip.y1);
  const int last_y = std::min(area.y2, clip.y2);
  if (first_y > last_y) return;
  for (int index = (first_y - area.y1 + view.agenda_scroll) / step; index < view.agenda.rows(); ++index) {
    const int y = area.y1 + index * step - view.agenda_scroll;
    if (y > last_y) break;
    if (y + height <= first_y) continue;
    const auto &event = events.event(view.agenda.event_index(index));
    const bool active = view.date.day == view.today.day && event.active_at(view.event_now, view.today);
    const auto source_colour = view.source_colours.get(event.source);
    const bool has_source_colour = source_colour != NO_SOURCE_COLOUR;
    auto fill = view.event_fill(active);
    if (!fill && has_source_colour) fill = calendar_tint(theme.surface_primary, source_colour, 34);
    const auto title_color = fill ? lv_color_hex(display_text_color_for_bg(*fill)) : foreground;
    const lv_area_t card{area.x1 + 1, y, area.x2 - 1, y + height - 1};
    draw_fill(layer, card, lv_color_hex(fill.value_or(theme.surface_primary)), 8);
    const auto *profile = display_profile(view, event);
    if (has_source_colour) draw_source_accent(layer, card, source_colour);
    else if (profile) draw_fill(layer, {card.x1, card.y1, card.x1 + 3, card.y2}, lv_color_hex(profile->colour), 2);

    const int text_y = y + (height - 2 * line) / 2;
    const lv_area_t title_area{card.x1 + AGENDA_PAD_X, text_y, card.x2 - AGENDA_PAD_X, text_y + line - 1};
    if (intersects_clip(layer, title_area)) {
      char caption[MAX_TITLE_BYTES + 33];
      draw_text(layer, view.secondary_font, profile_caption(view, event, events.title(event), caption),
                title_area, title_color, LV_TEXT_ALIGN_LEFT);
    }
    const lv_area_t time_area{title_area.x1, text_y + line, title_area.x2, text_y + 2 * line - 1};
    if (!intersects_clip(layer, time_area)) continue;
    char when[48];
    const char *time_label = espcontrol_i18n("All day");
    if (!event.all_day) {
      char start[16], end[16];
      format_time(start, sizeof(start), event.interval.start, view.use_12h);
      format_time(end, sizeof(end), event.interval.end, view.use_12h);
      std::snprintf(when, sizeof(when), "%s%s – %s%s", event.interval.start < view.agenda_day.start ? "‹ " : "",
                    start, end, event.interval.end > view.agenda_day.end ? " ›" : "");
      time_label = when;
    }
    draw_text(layer, view.secondary_font, time_label, time_area, fill ? title_color : secondary, LV_TEXT_ALIGN_LEFT);
  }
}

inline int month_header(const View &view) {
  return lv_font_get_line_height(view.secondary_font) + (view.roomy_grid ? 14 : 8);
}

inline void draw_agenda(const View &view, lv_layer_t *layer, const lv_area_t &area) {
  if (view.pager.active()) {
    if (view.pager.state == AgendaPageState::READY)
      draw_agenda_rows(view, layer, area, *view.cache->storage().incoming);
    return;
  }
  draw_agenda_rows(view, layer, area, view.cache ? view.cache->snapshot() : *view.fixture);
}

// Card fills become text accents in Month. Keep them legible on the date tile.
inline uint32_t month_text_accent(uint32_t accent, uint32_t background) {
  const auto bg = display_relative_luminance(background) + 50000u;
  const auto readable = [bg](uint32_t rgb) {
    const auto fg = display_relative_luminance(rgb) + 50000u;
    return 2 * std::max(fg, bg) >= 9 * std::min(fg, bg);
  };
  if (readable(accent)) return accent;
  const uint32_t ink = bg > 229000u ? 0x000000 : 0xFFFFFF;
  const auto adjusted = calendar_tint(accent, ink, 65);
  return readable(adjusted) ? adjusted : ink;
}

inline lv_color_t calendar_grid_line(uint32_t surface) {
  return lv_color_hex(calendar_tint(surface, current_theme().text_muted, 28));
}

inline void draw_month(const View &view, lv_layer_t *layer, const lv_area_t &area) {
  const int weeks = view.window.range.days / 7;
  const int width = lv_area_get_width(&area);
  const int line = lv_font_get_line_height(view.font);
  const int event_line = lv_font_get_line_height(view.secondary_font);
  const int first_y = area.y1 + month_header(view);
  const int height = area.y2 + 1 - first_y;
  const auto &theme = current_theme();
  const auto primary = lv_color_hex(theme.text_primary);
  const auto secondary = lv_color_hex(theme.text_muted);
  const auto &events = view.cache ? view.cache->snapshot() : *view.fixture;
  const auto month = civil_fields(view.date).month;
  const int inset = view.roomy_grid ? 4 : 2;
  const int pad = view.roomy_grid ? 8 : 3;
  const int row_gap = view.roomy_grid ? 5 : 2;
  const auto day_bg = calendar_tint(theme.surface_secondary, theme.surface_primary, 55);
  for (int column = 0; column < 7; ++column) {
    const int left = area.x1 + column * width / 7;
    const int right = area.x1 + (column + 1) * width / 7 - 1;
    draw_text(layer, view.secondary_font, weekday_caption({view.window.range.first.day + column}),
              {left + inset + pad, area.y1 + 3, right - inset - pad, first_y - 1}, secondary,
              view.roomy_grid ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER);
    for (int week = 0; week < weeks; ++week) {
      const int top = first_y + week * height / weeks;
      const int bottom = first_y + (week + 1) * height / weeks - 1;
      const lv_area_t tile{left + inset, top + inset, right - inset, bottom - inset};
      if (!intersects_clip(layer, tile)) continue;
      const int index = week * 7 + column;
      const Date date{view.window.range.first.day + index};
      const auto civil = civil_fields(date);
      const auto &cell = view.month[index];
      const bool today = date.day == view.today.day;
      const bool in_month = civil.month == month;
      const auto background = today ? view.on_color : in_month ? day_bg : theme.surface_secondary;
      if (in_month || today) draw_fill(layer, tile, lv_color_hex(background), view.roomy_grid ? 9 : 6);

      char text[12];
      std::snprintf(text, sizeof(text), "%d", civil.day);
      const auto color = today ? lv_color_hex(month_text_accent(theme.text_primary, background)) : in_month ? primary : secondary;
      const auto muted = today ? color : secondary;
      const int y = tile.y1 + std::min(pad, std::max(0, (static_cast<int>(lv_area_get_height(&tile)) - line) / 2));
      const lv_area_t date_box{tile.x1 + pad, y, tile.x2 - pad, std::min<int>(tile.y2, y + line - 1)};
      draw_text(layer, view.font, text, date_box, color, view.roomy_grid ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER);
      if (!cell.total) continue;

      const int events_y = y + line + row_gap;
      const int available = tile.y2 - pad + 1 - events_y;
      const int lines = (available + row_gap) / (event_line + row_gap);
      if (!view.roomy_grid || lines < 1) {
        const int center = (left + right) / 2;
        if (lines >= 1 && cell.complete) {
          std::snprintf(text, sizeof(text), "%u", static_cast<unsigned>(cell.total));
          draw_text(layer, view.secondary_font, text, {tile.x1, events_y, tile.x2, events_y + event_line - 1},
                    muted, LV_TEXT_ALIGN_CENTER);
        } else {
          // Keep the marker alongside the date on very short rows.
          const bool beside = tile.y2 - date_box.y2 < 6;
          const int x = beside ? tile.x2 - 5 : center;
          const int mid = beside ? (date_box.y1 + date_box.y2) / 2 : tile.y2 - 4;
          draw_fill(layer, {x - 2, mid - 2, x + 2, mid + 2}, muted, 2);
        }
        continue;
      }
      const int titles = std::min<int>(cell.total, std::min<int>(std::size(cell.events), lines));
      for (int row = 0; row < titles; ++row) {
        const int row_y = events_y + row * (event_line + row_gap);
        const auto &event = events.event(cell.events[row]);
        const bool active = today && event.active_at(view.event_now, view.today);
        const auto source_colour = view.source_colours.get(event.source);
        auto accent = view.event_fill(active);
        if (!active && source_colour != NO_SOURCE_COLOUR) accent = source_colour;
        const auto ink = accent ? lv_color_hex(month_text_accent(*accent, background)) : color;
        char caption[MAX_TITLE_BYTES + 33];
        draw_text(layer, view.secondary_font, profile_caption(view, event, events.title(event), caption),
                  {tile.x1 + pad, row_y, tile.x2 - pad, row_y + event_line - 1}, ink, LV_TEXT_ALIGN_LEFT,
                  CARD_SUBLABEL_OPACITY);
      }
      if (!cell.complete)
        draw_text(layer, view.secondary_font, "…", {tile.x1 + pad, y, tile.x2 - pad, date_box.y2}, muted, LV_TEXT_ALIGN_RIGHT);
    }
  }
}

inline int schedule_gutter(const View &view) { return view.use_12h ? 104 : 74; }

inline int hour_at_or_after(int minute) {
  return (minute + MINUTES_PER_HOUR - 1) / MINUTES_PER_HOUR * MINUTES_PER_HOUR;
}

inline int minute_y_at(const View &view, int minute, const lv_area_t &area, int first_minute) {
  return area.y1 + schedule_header(view) + (minute - first_minute) * view.row_height / view.schedule_scale;
}

inline int minute_y(const View &view, int minute, const lv_area_t &area) {
  return minute_y_at(view, minute, area, view.schedule_top);
}

inline lv_area_t schedule_column(const View &view, const lv_area_t &area, int index) {
  const int start = area.x1 + schedule_gutter(view);
  const int width = area.x2 + 1 - start;
  return {start + index * width / timeline_days(view), area.y1,
          start + (index + 1) * width / timeline_days(view) - 1, area.y2};
}

inline lv_area_t schedule_lane_box(lv_area_t column, const ScheduleBlock &block) {
  if (block.lane == SCHEDULE_LANES)
    return {column.x2 - 8, column.y1, column.x2 - 1, column.y2};
  // On dense clusters leave the overflow strip available for its own tap target.
  const int width = lv_area_get_width(&column) - (block.lanes == SCHEDULE_LANES ? 6 : 0);
  return {column.x1 + block.lane * width / block.lanes + TIMED_INSET, column.y1,
          column.x1 + (block.lane + 1) * width / block.lanes - 1 - TIMED_INSET, column.y2};
}

inline bool schedule_box_at(const View &view, const lv_area_t &column, const ScheduleBlock &block,
                            int offset, lv_area_t &box) {
  const int top = column.y1 + schedule_header(view);
  const int start = minute_y_at(view, block.start, column, offset);
  const int end = std::max(start, minute_y_at(view, block.end, column, offset) - 1);
  const int visible_start = std::max(start, top);
  if (end < visible_start || visible_start > column.y2) return false;
  // Leave room around the hour rules while preserving very short events.
  const int inset = std::min(TIMED_INSET, (end - visible_start) / 3);
  if (visible_start + inset > column.y2) return false;
  box = schedule_lane_box(column, block);
  box.y1 = visible_start + inset;
  box.y2 = std::min<int32_t>(end - inset, column.y2);
  return true;
}

inline bool schedule_box(const View &view, const lv_area_t &column, const ScheduleBlock &block, lv_area_t &box) {
  return schedule_box_at(view, column, block, view.schedule_top, box);
}

// The timetable is opaque. Between two offsets, only the ruler, horizontal lines,
// timed cards and current-time marker change. Bound the damage without a pixel cache.
inline void invalidate_schedule_scroll(const View &view, int previous) {
  lv_area_t area;
  lv_obj_get_coords(view.date_grid, &area);
  const int first_y = area.y1 + schedule_header(view);
  const lv_area_t body{area.x1, first_y, area.x2, area.y2};
  if (first_y > area.y2) return;
  const int low = std::min(previous, view.schedule_top), high = std::max(previous, view.schedule_top);
  if (lv_area_get_height(&body) / view.row_height > 16) {
    lv_obj_invalidate_area(view.date_grid, &body);
    return;
  }
  const auto dirty = [&](int left, int top, int right, int bottom) {
    const lv_area_t rect{left, std::max(top, first_y), right, std::min<int>(bottom, area.y2)};
    if (rect.x1 <= rect.x2 && rect.y1 <= rect.y2) lv_obj_invalidate_area(view.date_grid, &rect);
  };
  const int gutter_end = area.x1 + schedule_gutter(view);
  const int days = timeline_days(view);
  std::array<lv_area_t, MAX_SLICE_DAYS> cards{};
  dirty(area.x1, first_y, gutter_end - 1, area.y2);
  for (int i = 0; i < days; ++i) {
    const auto column = schedule_column(view, area, i);
    auto &damage = cards[i];
    damage = {column.x1, area.y2 + 1, column.x2, first_y - 1};
    const auto include = [&](int top, int bottom) {
      damage.y1 = std::min<int>(damage.y1, top);
      damage.y2 = std::max<int>(damage.y2, bottom);
    };
    const auto &day = view.schedule[i];
    for (unsigned n = 0; n < day.count; ++n) {
      const auto &block = day.blocks[n];
      lv_area_t before, after;
      const bool was_visible = schedule_box_at(view, column, block, previous, before);
      const bool visible = schedule_box(view, column, block, after);
      // Long events can fill the viewport at both offsets, with identical rounded
      // edges, centred title and markers. Intermediate positions never reach the glass.
      if (was_visible && visible && before.y1 == after.y1 && before.y2 == after.y2) continue;
      if (was_visible) include(before.y1, before.y2);
      if (visible) include(after.y1, after.y2);
    }
    if (view.date.day + i == view.today.day && view.schedule_now >= 0) {
      for (const auto offset : {previous, view.schedule_top}) {
        if (view.schedule_now < offset) continue;
        const int y = minute_y_at(view, view.schedule_now, area, offset);
        if (y <= area.y2) include(y, std::min<int>(area.y2, y + 1));
      }
    }
    dirty(damage.x1, damage.y1, damage.x2, damage.y2);
  }

  // Pair each hourly rule with its nearest neighbour after the scroll.
  // An exact hour shift leaves the rules intact.
  const int shift = (high - low + MINUTES_PER_HOUR / 2) / MINUTES_PER_HOUR * MINUTES_PER_HOUR;
  const int first_old = hour_at_or_after(low);
  const int first_new = hour_at_or_after(high);
  for (int minute = std::min(first_old, first_new - shift); minute < MINUTES_PER_DAY; minute += MINUTES_PER_HOUR) {
    const int old_y = minute_y_at(view, minute, area, low);
    const int new_y = minute_y_at(view, minute + shift, area, high);
    if (std::min(old_y, new_y) > area.y2) break;
    const bool old_visible = minute >= first_old && old_y <= area.y2;
    const bool new_visible = minute + shift >= first_new && minute + shift < MINUTES_PER_DAY && new_y <= area.y2;
    if (!old_visible && !new_visible) continue;
    const int from = old_visible ? old_y : new_y;
    const int to = new_visible ? new_y : old_y;
    const int y1 = std::min(from, to), y2 = std::max(from, to);
    if (old_visible && new_visible && old_y == new_y) continue;
    int left = 0, right = days - 1;
    while (left <= right && cards[left].y1 <= y1 && cards[left].y2 >= y2) ++left;
    while (right >= left && cards[right].y1 <= y1 && cards[right].y2 >= y2) --right;
    if (left <= right) dirty(cards[left].x1, y1, cards[right].x2, y2);
  }
}

inline lv_area_t schedule_band_area(const View &view, const lv_area_t &grid) {
  return {grid.x1, grid.y1 + view.row_height + BAND_EDGE,
          grid.x2, grid.y1 + schedule_header(view) - 2 - BAND_EDGE};
}

inline lv_area_t schedule_span_box(const View &view, const lv_area_t &area, const ScheduleSpan &span) {
  const auto first = schedule_column(view, area, span.first);
  const auto last = schedule_column(view, area, span.end - 1);
  int top = area.y1 + view.row_height + BAND_EDGE - view.band_scroll;
  for (unsigned lane = 0; lane < span.lane; ++lane) top += view.band_heights[lane] + BAND_ROW_GAP;
  return {first.x1 + 4, top, last.x2 - 4, top + view.band_heights[span.lane] - 1};
}

inline const char *schedule_title(const Event &event, const char *title, char (&caption)[MAX_TITLE_BYTES + 8]) {
  if (!event.tentative) return title;
  std::snprintf(caption, sizeof(caption), "? %s", title);
  return caption;
}

inline int schedule_title_padding_x(const lv_area_t &box) {
  return std::min<int>(EVENT_PAD_X, lv_area_get_width(&box) / 8);
}

template<typename DrawDot>
inline int schedule_title_right(const View &view, const Event &event, const lv_area_t &box, DrawDot dot) {
  int right = box.x2 - schedule_title_padding_x(box);
  const uint8_t profiles = event.profiles;
  if ((profiles & (profiles - 1)) && lv_area_get_width(&box) >= 110) {
    for (uint8_t index = 0, displayed = 0; index < view.profiles.count && displayed < 3; ++index) {
      if (!(profiles & (1u << index))) continue;
      dot(right, index);
      right -= 9;
      ++displayed;
    }
  }
  return right;
}

inline void measure_schedule_cards(View &view) {
  const int width = lv_obj_get_style_width(view.date_grid, LV_PART_MAIN);
  const lv_area_t grid{0, 0, width - 1, 0};
  const auto &events = view.cache ? view.cache->snapshot() : *view.fixture;
  const int line = lv_font_get_line_height(view.secondary_font);
  const auto title_lines = [&](uint8_t index, const lv_area_t &box) -> uint8_t {
    const auto &event = events.event(index);
    const int right = schedule_title_right(view, event, box, [](int, uint8_t) {});
    const int text_width = right - (box.x1 + schedule_title_padding_x(box)) + 1;
    lv_point_t size;
    char caption[MAX_TITLE_BYTES + 8];
    lv_text_get_size(&size, schedule_title(event, events.title(event), caption), view.secondary_font, 0, 0,
                     std::max(1, text_width), LV_TEXT_FLAG_NONE);
    return std::max(1, int(size.y) / line);
  };
  // Wrapping depends on the lane width, so measure once per layout, outside scroll paints.
  for (int index = 0; index < timeline_days(view); ++index) {
    auto &day = view.schedule[index];
    const auto column = schedule_column(view, grid, index);
    for (unsigned n = 0; n < day.count; ++n) {
      auto &block = day.blocks[n];
      if (block.lane < SCHEDULE_LANES)
        block.title_lines = title_lines(block.index, schedule_lane_box(column, block));
    }
  }
  view.band_heights.fill(0);
  for (auto &span : view.schedule_band) {
    span.title_lines = title_lines(span.event, schedule_span_box(view, grid, span));
    view.band_heights[span.lane] = std::max({view.band_heights[span.lane], view.row_height,
                                             span.title_lines * line + 2 * EVENT_PAD_Y});
  }
  int rows_height = 0;
  for (int height : view.band_heights)
    if (height) rows_height += (rows_height ? BAND_ROW_GAP : 0) + height;
  const int content = rows_height ? rows_height + 2 * BAND_EDGE + 1 : view.row_height;
  const int available = std::max(view.row_height, view.pane_bottom - view.pane_top - 2 * view.row_height);
  view.band_viewport = std::min(content, available);
  view.band_scroll_max = content - view.band_viewport;
  view.band_scroll = std::clamp(view.band_scroll, 0, view.band_scroll_max);
}

inline void draw_schedule_card(const View &view, lv_layer_t *layer, const lv_area_t &box, const Event &event,
                               const char *title, uint8_t title_lines, bool active, bool before, bool after) {
  if (!intersects_clip(layer, box)) return;
  const auto &theme = current_theme();
  const auto *profile = display_profile(view, event);
  const auto source_colour = view.source_colours.get(event.source);
  const bool has_source_colour = source_colour != NO_SOURCE_COLOUR;
  auto fill = view.event_fill(active);
  if (!fill && has_source_colour) fill = calendar_tint(theme.control_neutral, source_colour, 34);
  const auto rgb = fill ? *fill : profile ? calendar_tint(theme.surface_card, profile->colour, 42) : theme.control_neutral;
  const auto text = lv_color_hex(fill ? display_text_color_for_bg(rgb) :
                                 display_relative_luminance(rgb) >= 179000 ? 0x101617 : 0xFFFFFF);
  const auto marker = lv_color_hex(profile ? profile->colour : theme.text_muted);
  draw_fill(layer, box, lv_color_hex(rgb), 8);
  if (has_source_colour) draw_source_accent(layer, box, source_colour);
  if (lv_area_get_height(&box) >= 6) {
    if (before) draw_fill(layer, {box.x1 + 5, box.y1 + 2, box.x2 - 5, box.y1 + 3}, marker, 1);
    if (after) draw_fill(layer, {box.x1 + 5, box.y2 - 3, box.x2 - 5, box.y2 - 2}, marker, 1);
  }
  const int line = lv_font_get_line_height(view.secondary_font);
  const int height = lv_area_get_height(&box);
  if (height < line + 4 || lv_area_get_width(&box) < 24) return;
  const int pad_y = std::min(EVENT_PAD_Y, (height - line) / 2);
  const int inner_top = box.y1 + std::max(pad_y, before ? 5 : 0);
  const int inner_height = box.y2 - std::max(pad_y, after ? 5 : 0) - inner_top + 1;
  const int lines = std::min<int>(title_lines, inner_height / line);
  if (lines <= 0) return;
  const int top = inner_top + (inner_height - lines * line) / 2;
  const int left = box.x1 + schedule_title_padding_x(box);
  const int right = schedule_title_right(view, event, box, [&](int x, uint8_t index) {
    draw_fill(layer, {x - 6, top + 5, x, top + 11}, lv_color_hex(view.profiles.entries[index].colour), 3);
  });
  const lv_area_t title_area{left, top, right, top + lines * line - 1};
  if (!intersects_clip(layer, title_area)) return;
  char caption[MAX_TITLE_BYTES + 8];
  draw_text(layer, view.secondary_font, schedule_title(event, title, caption), title_area, text, LV_TEXT_ALIGN_LEFT);
}

inline void draw_schedule(const View &view, lv_layer_t *layer, const lv_area_t &area) {
  const auto &theme = current_theme();
  const auto text = lv_color_hex(theme.text_primary);
  const auto muted = lv_color_hex(theme.text_muted);
  const auto divider = calendar_grid_line(theme.surface_secondary);
  const auto hour_line = lv_color_darken(divider, LV_OPA_20);
  const auto block_bg = lv_color_hex(theme.surface_secondary);
  const auto &events = view.cache ? view.cache->snapshot() : *view.fixture;
  const int first_y = area.y1 + schedule_header(view);
  const int line = lv_font_get_line_height(view.font);
  const int first_line = hour_at_or_after(view.schedule_top);
  char caption[64];
  draw_fill(layer, {area.x1, first_y - 1, area.x2, first_y - 1}, divider);
  draw_text(layer, view.secondary_font, espcontrol_i18n("All day"),
            {area.x1, area.y1 + view.row_height + 3, area.x1 + schedule_gutter(view) - 2, first_y - 2},
            muted, LV_TEXT_ALIGN_LEFT);
  for (int minute = first_line; minute < MINUTES_PER_DAY; minute += MINUTES_PER_HOUR) {
    const int y = minute_y(view, minute, area);
    if (y > area.y2) break;
    draw_fill(layer, {area.x1 + schedule_gutter(view), y, area.x2, y}, hour_line);
    if (layer->_clip_area.x1 >= area.x1 + schedule_gutter(view) ||
        y > layer->_clip_area.y2 || y + line <= layer->_clip_area.y1) continue;
    format_clock_time_without_suffix(caption, sizeof(caption), minute / MINUTES_PER_HOUR, 0, view.use_12h);
    if (view.use_12h) {
      const auto used = std::strlen(caption);
      std::snprintf(caption + used, sizeof(caption) - used, " %s", minute < 720 ? "AM" : "PM");
    }
    draw_text(layer, view.secondary_font, caption,
              {area.x1, y, area.x1 + schedule_gutter(view) - 2, std::min<int32_t>(area.y2, y + line - 1)},
              muted, LV_TEXT_ALIGN_LEFT);
  }
  for (int index = 0; index < timeline_days(view); ++index) {
    const auto column = schedule_column(view, area, index);
    if (column.x1 > layer->_clip_area.x2 || column.x2 < layer->_clip_area.x1) continue;
    const Date date{view.date.day + index};
    const auto &day = view.schedule[index];
    const bool today = date.day == view.today.day;
    draw_fill(layer, {column.x1, column.y1, column.x1, column.y2}, divider);
    if (today) draw_fill(layer, {column.x1 + 2, column.y1 + 2, column.x2 - 2, column.y1 + view.row_height - 2}, block_bg, 5);
    if (layer->_clip_area.y1 < area.y1 + view.row_height) {
      const char *weekday = weekday_caption(date);
      const auto fields = civil_fields(date);
      if (timeline_days(view) == 1) {
        std::snprintf(caption, sizeof(caption), "%s %d %s", weekday, fields.day, calendar_month_name(fields.month));
      } else std::snprintf(caption, sizeof(caption), "%s %d", weekday, fields.day);
      const auto header = lv_area_t{column.x1 + 8, column.y1 + 4, column.x2 - 6, column.y1 + view.row_height - 2};
      draw_text(layer, view.font, caption, header, text, LV_TEXT_ALIGN_LEFT);
      if (!day.complete || day.hidden || day.all_day > view.schedule_band.visible(index))
        draw_text(layer, view.secondary_font, "…", header, muted, LV_TEXT_ALIGN_RIGHT);
    }
    for (uint8_t entry = 0; entry < day.count; ++entry) {
      const auto &block = day.blocks[entry];
      lv_area_t box;
      if (!schedule_box(view, column, block, box)) continue;
      if (block.lane == SCHEDULE_LANES) {
        draw_fill(layer, box, muted, 3);
        continue;
      }
      const auto &event = events.event(block.index);
      draw_schedule_card(view, layer, box, event, events.title(event), block.title_lines,
                         today && event.active_at(view.event_now, view.today),
                         block.continues_before && minute_y(view, block.start, area) <= first_y,
                         block.continues_after && box.y2 < area.y2 && minute_y(view, MINUTES_PER_DAY, area) <= area.y2);
    }
    if (today && view.schedule_now >= view.schedule_top) {
      const int y = minute_y(view, view.schedule_now, area);
      if (y <= area.y2) draw_fill(layer, {column.x1, y, column.x2, std::min<int32_t>(y + 1, area.y2)}, lv_color_hex(0x168C95));
    }
  }
  const auto original_clip = layer->_clip_area;
  const auto band = schedule_band_area(view, area);
  if (!intersects_clip(layer, band)) return;
  if (view.band_scroll_max) {
    const int track = lv_area_get_height(&band) - 4;
    const int thumb = std::max(8, track * view.band_viewport / (view.band_viewport + view.band_scroll_max));
    const int y = band.y1 + 2 + (track - thumb) * view.band_scroll / view.band_scroll_max;
    const int x = area.x1 + schedule_gutter(view) - 5;
    draw_fill(layer, {x, y, x + 2, y + thumb - 1}, muted, 1);
  }
  layer->_clip_area.y1 = std::max(original_clip.y1, band.y1);
  layer->_clip_area.y2 = std::min(original_clip.y2, band.y2);
  for (const auto &span : view.schedule_band) {
    const auto &event = events.event(span.event);
    draw_schedule_card(view, layer, schedule_span_box(view, area, span), event, events.title(event), span.title_lines,
                       view.date.day + span.first <= view.today.day && view.today.day < view.date.day + span.end,
                       event.interval.start < view.date.day + span.first, event.interval.end > view.date.day + span.end);
  }
  layer->_clip_area = original_clip;
}

inline void update_schedule_clock(View &view, int minute) {
  if (!shows_timeline(view) || view.schedule_now == minute) return;
  const int index = view.today.day - view.date.day;
  const int previous = view.schedule_now;
  view.schedule_now = minute;
  if (index < 0 || index >= timeline_days(view) || view.selection.open) return;
  lv_area_t area;
  lv_obj_get_coords(view.date_grid, &area);
  const auto column = schedule_column(view, area, index);
  for (const int value : {previous, minute}) {
    if (value < view.schedule_top) continue;
    const int y = minute_y(view, value, area);
    if (y <= area.y2) {
      const lv_area_t line{column.x1, y, column.x2, std::min<int32_t>(y + 1, area.y2)};
      lv_obj_invalidate_area(view.date_grid, &line);
    }
  }
}

inline void draw_grid(lv_event_t *event) {
  auto &view = *static_cast<View *>(lv_event_get_user_data(event));
#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
  struct DrawTrace {
    View &view;
    ~DrawTrace() {
      view.bench_drawn = true;
      bench::record(bench::Drawing::QUEUED);
    }
  } trace{view};
  bench::record(bench::Drawing::DRAWING);
#endif
  auto *layer = lv_event_get_layer(event);
  lv_area_t area;
  lv_obj_get_coords(view.date_grid, &area);
  if (shows_timeline(view)) return draw_schedule(view, layer, area);
  if (view.mode == CalendarView::MONTH) return draw_month(view, layer, area);
  draw_agenda(view, layer, area);
}

inline void drill_to_day(View &view, Date date, bool cached) {
  if (view.mode != CalendarView::DAY) {
    view.return_view = view.mode;
    view.return_date = view.date;
  }
  view.band_scroll = 0;
  view.date = date;
  view.mode = CalendarView::DAY;
  view.agenda_scroll = 0;
  if (cached && view.window == selected_window(view)) render(view);
  else show_range(view);
}

inline void on_schedule_touch(View &view, lv_event_code_t code, lv_point_t touch, const lv_area_t &area) {
  if (code == LV_EVENT_PRESSED) {
    const bool stopped = lv_anim_delete(&view, animate_scroll);
    const int body_top = area.y1 + schedule_header(view);
    view.dragging_band = view.band_scroll_max && touch.y >= area.y1 + view.row_height && touch.y < body_top;
    view.drag = {static_cast<int>(touch.y), view.dragging_band || touch.y >= body_top, stopped};
    view.drag_origin_y = touch.y;
    view.drag_origin_minute = view.schedule_top;
    view.drag_sample_at = lv_tick_get();
    view.drag_velocity = 0;
    return;
  }
  const int delta = view.drag.distance(touch.y);
  if (delta && view.dragging_band) {
    view.drag.last_y = touch.y;
    const int offset = std::clamp(view.band_scroll + delta, 0, view.band_scroll_max);
    if (offset != view.band_scroll) {
      view.band_scroll = offset;
      const lv_area_t band{area.x1, area.y1 + view.row_height, area.x2, area.y1 + schedule_header(view) - 1};
      lv_obj_invalidate_area(view.date_grid, &band);
    }
  } else if (delta) {
    // Measure from the press to preserve sub-minute movement between samples.
    const int elapsed = std::max<uint32_t>(1, lv_tick_elaps(view.drag_sample_at));
    view.drag_velocity = std::clamp(delta * 1000 / elapsed, -2000, 2000);
    view.drag_sample_at = lv_tick_get();
    view.drag.last_y = touch.y;
    const int target = view.drag_origin_minute + (view.drag_origin_y - touch.y) * view.schedule_scale / view.row_height;
    scroll_schedule(view, target);
    if (target != view.schedule_top) {
      view.drag_origin_minute = view.schedule_top;
      view.drag_origin_y = touch.y;
    }
  }
  if (code == LV_EVENT_PRESSING) return;
  if (view.drag.moved) {
    if (!view.dragging_band && view.drag.tracking && lv_tick_elaps(view.drag_sample_at) < 100 && std::abs(view.drag_velocity) >= 250) {
      const int travel = view.drag_velocity * view.schedule_scale / (7 * view.row_height);
      const int end = std::clamp(view.schedule_top + travel, 0, schedule_scroll_limit(view));
      if (end == view.schedule_top) return;
      lv_anim_t glide;
      lv_anim_init(&glide);
      lv_anim_set_var(&glide, &view);
      lv_anim_set_exec_cb(&glide, animate_scroll);
      lv_anim_set_values(&glide, view.schedule_top, end);
      lv_anim_set_duration(&glide, std::max(1, 280 * std::abs(end - view.schedule_top) / std::abs(travel)));
      lv_anim_set_path_cb(&glide, lv_anim_path_ease_out);
      lv_anim_start(&glide);
    }
    return;
  }
  if (touch.y < area.y1 || touch.y > area.y2) return;
  const int index = grid_index_at(touch.x - area.x1 - schedule_gutter(view),
                                 lv_area_get_width(&area) - schedule_gutter(view), timeline_days(view));
  if (index < 0) return;
  const Date date{view.date.day + index};
  const auto &day = view.schedule[index];
  const auto open_day = [&]() {
    drill_to_day(view, date, coverage(view, {date, 1}, 1) == ReadState::READY);
  };
  if (touch.y < area.y1 + view.row_height) return open_day();
  if (touch.y < area.y1 + schedule_header(view)) {
    const auto band = schedule_band_area(view, area);
    if (touch.y < band.y1 || touch.y > band.y2) return open_day();
    for (const auto &span : view.schedule_band) {
      const auto box = schedule_span_box(view, area, span);
      if (touch.x >= box.x1 && touch.x <= box.x2 && touch.y >= box.y1 && touch.y <= box.y2)
        return open_event(view, span.event);
    }
    return open_day();
  }
  const auto column = schedule_column(view, area, index);
  for (int entry = day.count - 1; entry >= 0; --entry) {
    const auto &block = day.blocks[entry];
    lv_area_t box;
    if (!schedule_box(view, column, block, box) || touch.x < box.x1 || touch.x > box.x2 ||
        touch.y < box.y1 || touch.y > box.y2) continue;
    if (block.lane == SCHEDULE_LANES || lv_area_get_height(&box) < 40) return open_day();
    return open_event(view, block.index);
  }
}

inline void on_agenda_touch(View &view, lv_event_code_t code, lv_point_t touch, const lv_area_t &area) {
  const int top = area.y1;
  if (code == LV_EVENT_PRESSED) {
    view.drag = {static_cast<int>(touch.y), touch.y >= top, false};
    return;
  }
  if (code == LV_EVENT_PRESSING) {
    const int delta = view.drag.distance(touch.y);
    if (!delta) return;
    view.drag.last_y = touch.y;
    const int target = view.agenda.clamp_scroll(view.agenda_scroll + delta, area.y2 - top + 1, agenda_row_height(view), ROW_GAP);
    if (target == view.agenda_scroll) return;
    view.agenda_scroll = target;
    lv_obj_invalidate(view.date_grid);
    return;
  }
  if (code != LV_EVENT_RELEASED || view.drag.moved || !view.drag.tracking || touch.x < area.x1 || touch.x > area.x2 ||
      touch.y < top || touch.y > area.y2) return;
  const int index = view.agenda.hit(touch.y - top + view.agenda_scroll, agenda_row_height(view), ROW_GAP);
  if (index >= 0) open_event(view, index);
}

inline void on_grid(lv_event_t *event) {
  auto &view = *static_cast<View *>(lv_event_get_user_data(event));
  auto *input = lv_indev_get_act();
  if (!input || active() != &view || !accepts_input(&view) || view.selection.open || view.editor) return;
  lv_point_t touch;
  lv_indev_get_point(input, &touch);
  lv_area_t area;
  lv_obj_get_coords(view.date_grid, &area);
  const auto code = lv_event_get_code(event);
  if (code == LV_EVENT_PRESSED) {
    view.grid_press = touch;
    view.grid_gesture = GridGesture::TAP;
  } else {
    if (view.grid_gesture == GridGesture::IDLE) return;
    const int dx = touch.x - view.grid_press.x;
    const int dy = touch.y - view.grid_press.y;
    const bool sideways = std::abs(dx) > std::abs(dy) * 3 / 2;
    if (view.grid_gesture == GridGesture::TAP && std::max(std::abs(dx), std::abs(dy)) >= GRID_DRAG_SLOP)
      view.grid_gesture = sideways ? GridGesture::HORIZONTAL : GridGesture::VERTICAL;
    const auto gesture = view.grid_gesture;
    if (code == LV_EVENT_RELEASED) view.grid_gesture = GridGesture::IDLE;
    if (gesture == GridGesture::HORIZONTAL) {
      if (code == LV_EVENT_RELEASED && sideways && std::abs(dx) >= GRID_SWIPE_DISTANCE)
        perform_action(dx < 0 ? Action::NEXT : Action::PREVIOUS);
      return;
    }
    if (gesture == GridGesture::VERTICAL) {
      view.drag.moved = true;
      if (view.mode == CalendarView::MONTH) return;
    }
  }
  if (shows_timeline(view)) return on_schedule_touch(view, code, touch, area);
  if (view.mode == CalendarView::DAY) return on_agenda_touch(view, code, touch, area);
  if (code != LV_EVENT_RELEASED) return;
  if (touch.x < area.x1 || touch.x > area.x2 || touch.y < area.y1 || touch.y > area.y2) return;
  const int column = week_column_at(touch.x - area.x1, lv_area_get_width(&area));
  if (column < 0) return;
  const int header = month_header(view);
  const int week = grid_index_at(touch.y - area.y1 - header, lv_area_get_height(&area) - header,
                                 view.window.range.days / 7);
  if (week < 0) return;
  const int index = week * 7 + column;
  drill_to_day(view, {view.window.range.first.day + index}, view.month[index].complete);
}

inline lv_obj_t *label(View &view, lv_obj_t *parent, int width) {
  auto *obj = lv_label_create(parent);
  if (!obj) return nullptr;
  lv_obj_set_width(obj, width);
  lv_obj_set_style_text_font(obj, view.secondary_font, LV_PART_MAIN);
  lv_obj_set_style_text_color(obj, lv_color_hex(current_theme().text_primary), LV_PART_MAIN);
  return obj;
}

inline lv_obj_t *make_button(View &view, int left, int top, int width, int height) {
  auto *obj = lv_btn_create(view.panel);
  if (!obj) return nullptr;
  lv_obj_set_pos(obj, left, top);
  lv_obj_set_size(obj, width, height);
  lv_obj_set_style_bg_color(obj, lv_color_hex(theme_display_color(current_theme().surface_primary)), LV_PART_MAIN);
  if (view.wide_toolbar) lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN);
  lv_obj_set_style_radius(obj, 8, LV_PART_MAIN);
  control_modal_apply_pressed_fill(obj);
  return obj;
}

inline void draw_navigation_icon(lv_event_t *event) {
  const auto *view = active();
  if (!view) return;
  const auto action = static_cast<Action>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(event)));
  lv_area_t box;
  lv_obj_get_coords(lv_event_get_target_obj(event), &box);
  using nav_icons::Icon;
  Icon icon;
  switch (action) {
    case Action::BACK: icon = Icon::BACK; break;
    case Action::PREVIOUS: icon = Icon::LEFT; break;
    case Action::NEXT: icon = Icon::RIGHT; break;
    case Action::TODAY: icon = Icon::TODAY; break;
    case Action::NEXT_VIEW:
      icon = view->mode == CalendarView::MONTH ? Icon::MONTH :
             view->mode == CalendarView::SCHEDULE ? Icon::MULTI_DAY : Icon::DAY;
      break;
    default: return;
  }
  nav_icons::draw(lv_event_get_layer(event), box, view->icon_size, icon, lv_color_hex(current_theme().text_primary));
}

inline lv_obj_t *action_button(View &view, Action action, const char *caption, int x, int y, int width, int height) {
  auto *data = reinterpret_cast<void *>(static_cast<uintptr_t>(action));
  if (!caption) {
    auto *obj = lv_btn_create(view.panel);
    if (!obj) return nullptr;
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, width, height);
    lv_obj_set_pos(obj, x, y);
    lv_obj_add_event_cb(obj, draw_navigation_icon, LV_EVENT_DRAW_MAIN, data);
    if (action == Action::NEXT_VIEW) {
      lv_obj_add_event_cb(obj, on_action, LV_EVENT_SHORT_CLICKED, data);
      lv_obj_add_event_cb(obj, on_action, LV_EVENT_LONG_PRESSED,
                          reinterpret_cast<void *>(static_cast<uintptr_t>(Action::REFRESH)));
    } else {
      bind_navigation_button_action(obj, on_action, data);
    }
    return obj;
  }
  auto *obj = make_button(view, x, y, width, height);
  if (!obj) return nullptr;
  auto *text = label(view, obj, width - 8);
  if (!text) return nullptr;
  lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_label_set_long_mode(text, LV_LABEL_LONG_CLIP);
  lv_label_set_text_static(text, espcontrol_i18n(caption));
  lv_obj_center(text);
  if (action == Action::LATER) view.later_label = text;
  bind_navigation_button_action(obj, on_action, reinterpret_cast<void *>(static_cast<uintptr_t>(action)));
  return obj;
}

inline bool build_widgets(View &view, int width, int height, int nav_height) {
  constexpr int button_height = 46;
  const int gap = width >= 1100 ? 14 : 8;
  const int content_width = width;
  const int row_height = std::max(button_height, static_cast<int>(lv_font_get_line_height(view.font)) + 10);
  view.pane_bottom = height;
  view.row_height = view.band_viewport = row_height;
  view.wide_detail = content_width >= 840;
  view.wide_toolbar = width >= 1100;
  const int nav_width = view.wide_toolbar ? 112 : (content_width - gap * 4) / 5;
  const int title_row_height = view.wide_toolbar ? 0 : 44;
  const int header_y = -std::min(6, view.panel_padding);
  const int nav_y = header_y + title_row_height;
  view.pane_top = title_row_height + nav_height + gap;
  view.roomy_grid = view.wide_detail && view.pane_bottom - view.pane_top >= row_height * 6;
  view.schedule_band_rows = view.roomy_grid ? SCHEDULE_ALL_DAY_ROWS : 1;
  if (view.wide_toolbar) view.schedule_scale = 30;
  const int detail_top = view.write_sources ? std::max(view.pane_top, DEFAULT_PANE_TOP) : view.pane_top;
  view.multi_days = schedule_day_count(width, content_width, schedule_gutter(view), view.schedule_limit);
  const int action_width = std::min(146, content_width / 4);
  const int icon_width = view.wide_toolbar ? nav_height : (content_width - gap * 4) / 5;
  view.icon_size = std::max(24, std::min(icon_width, nav_height) / 2);
  const int controls_right = width - (view.write_sources ? action_width + gap : 0);
  const int prev_x = view.wide_toolbar ? controls_right - 4 * icon_width - 3 * gap : icon_width + gap;
  const int today_x = prev_x + icon_width + gap;
  const int next_x = today_x + icon_width + gap;
  const int heading_x = view.wide_toolbar ? icon_width + gap : 0;
  view.heading_width = view.wide_toolbar ? prev_x - heading_x - gap : content_width;
  view.heading_action_width = action_width + gap;
  view.heading = label(view, view.panel, view.heading_width);
  view.detail = label(view, view.panel, content_width);
  if (!view.heading || !view.detail) return false;
  const int heading_y = view.wide_toolbar ? (nav_height - lv_font_get_line_height(view.font)) / 2 : 6;
  lv_obj_set_pos(view.heading, heading_x, header_y + heading_y);
  lv_label_set_long_mode(view.heading, LV_LABEL_LONG_CLIP);
  lv_obj_set_pos(view.detail, 0, view.pane_top);
  lv_obj_set_style_text_align(view.heading, view.wide_toolbar ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  if (view.write_sources) {
    const int add_y = view.wide_toolbar ? (nav_height - 44) / 2 : 0;
    view.write_actions[0] = action_button(view, Action::ADD, "+ Event", width - action_width, header_y + add_y, action_width, 44);
    view.write_actions[1] = action_button(view, Action::EDIT, "Edit", width - 2 * action_width - gap, 44, action_width, 46);
    view.write_actions[2] = action_button(view, Action::DELETE, "Delete", width - action_width, 44, action_width, 46);
    if (std::any_of(view.write_actions.begin(), view.write_actions.end(), [](const auto *button) { return !button; }))
      return false;
  }
  if (!action_button(view, Action::BACK, nullptr, 0, nav_y, icon_width, nav_height)) return false;
  view.toolbar[0] = action_button(view, Action::PREVIOUS, nullptr, prev_x, nav_y, icon_width, nav_height);
  view.toolbar[1] = action_button(view, Action::TODAY, nullptr, today_x, nav_y, icon_width, nav_height);
  view.source_button = action_button(view, Action::TODAY, "Source", today_x, nav_y, icon_width, nav_height);
  view.toolbar[2] = action_button(view, Action::NEXT, nullptr, next_x, nav_y, icon_width, nav_height);
  view.toolbar[3] = action_button(view, Action::NEXT_VIEW, nullptr, next_x + icon_width + gap, nav_y, icon_width, nav_height);
  if (!view.source_button || std::any_of(view.toolbar.begin(), view.toolbar.end(), [](const auto *obj) { return !obj; }))
    return false;
  view.date_grid = lv_obj_create(view.panel);
  if (!view.date_grid) return false;
  lv_obj_remove_style_all(view.date_grid);
  lv_obj_set_pos(view.date_grid, 0, view.pane_top);
  lv_obj_set_width(view.date_grid, content_width);
  lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(view.date_grid, true);
  lvgl_flags::set<LV_OBJ_FLAG_PRESS_LOCK>(view.date_grid, true);
  lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(view.date_grid, false);
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.date_grid, true);
  if (!lv_obj_add_event_cb(view.date_grid, draw_grid, LV_EVENT_DRAW_MAIN, &view) ||
      !lv_obj_add_event_cb(view.date_grid, on_grid, LV_EVENT_PRESSED, &view) ||
      !lv_obj_add_event_cb(view.date_grid, on_grid, LV_EVENT_PRESSING, &view) ||
      !lv_obj_add_event_cb(view.date_grid, on_grid, LV_EVENT_RELEASED, &view)) return false;
  const int status_width = content_width - 2 * (nav_width + gap);
  view.read_status = label(view, view.panel, status_width);
  if (!view.read_status) return false;
  lv_obj_set_x(view.read_status, nav_width + gap);
  lv_obj_set_style_text_align(view.read_status, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  view.later = action_button(view, Action::LATER, "More", width - nav_width, 0, nav_width, button_height);
  if (!view.later) return false;
  view.detail_panel = lv_obj_create(view.panel);
  if (!view.detail_panel) return false;
  const int detail_width = view.wide_detail ? content_width / 2 : content_width;
  constexpr int pad = 16;
  control_modal_style_panel(view.detail_panel, 10);
  lv_obj_set_style_bg_color(view.detail_panel, lv_color_hex(theme_display_color(current_theme().surface_primary)), LV_PART_MAIN);
  lv_obj_set_width(view.detail_panel, detail_width);
  lv_obj_set_pos(view.detail_panel, width - detail_width, detail_top);
  lv_obj_set_style_pad_all(view.detail_panel, pad, LV_PART_MAIN);
  lv_obj_set_scroll_dir(view.detail_panel, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(view.detail_panel, LV_SCROLLBAR_MODE_AUTO);
  lvgl_flags::set<LV_OBJ_FLAG_SCROLLABLE>(view.detail_panel, true);
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.detail_panel, true);
  lv_obj_set_flex_flow(view.detail_panel, LV_FLEX_FLOW_COLUMN);
  view.event_title = label(view, view.detail_panel, detail_width - 2 * pad);
  view.event_date = label(view, view.detail_panel, detail_width - 2 * pad);
  if (!view.event_title || !view.event_date) return false;
  lv_obj_set_style_text_font(view.event_date, view.font, LV_PART_MAIN);
  view.event_text = label(view, view.detail_panel, detail_width - 2 * pad);
  if (!view.event_text) return false;
  return true;
}

inline bool configure_sources(View &view, std::string_view list, char delimiter) {
  const auto previous = view.source_count;
  if (!append_sources(view.sources, view.source_count, list, delimiter)) return false;
  for (uint8_t index = previous; index < view.source_count; ++index) {
    const auto name = view.sources[index];
    auto *storage = view.source_names[index];
    std::memcpy(storage, name.data(), name.size());
    storage[name.size()] = '\0';
    view.sources[index] = {storage, name.size()};
  }
  return true;
}

inline int clock_bar_height() {
  auto *page = lv_screen_active();
  return page && clock_bar_left_text_state().bar_visible ? lv_obj_get_style_pad_top(page, LV_PART_MAIN) : 0;
}

inline void apply_panel_frame(View &view, const ControlModalLayout &layout) {
  view.clock_height = clock_bar_height();
  control_modal_apply_panel_layout(view.overlay, view.panel, layout, control_modal_card_radius(nullptr));
}

inline bool initialize(View &view, bool fixture, CompactEventCache::Bank **warm = nullptr) {
  auto *display = lv_disp_get_default();
  if (active() || !display || !view.font) return false;
  if (!view.secondary_font) view.secondary_font = view.font;
#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
  bench::record(bench::Calendar::OPENING);
  bench::record(bench::Drawing::IDLE);
  view.bench_started = lv_tick_get();
  view.diagnostics = true;
#endif
  view.overlay = lv_obj_create(lv_layer_top());
  if (!view.overlay) return false;
  control_modal_style_overlay(view.overlay);
  lvgl_flags::set<LV_OBJ_FLAG_CLICKABLE>(view.overlay, false);
  const auto layout = control_modal_calc_layout(100, false);
  view.panel_padding = layout.inset;
  view.panel = lv_obj_create(view.overlay);
  if (!view.panel) return false;
  control_modal_style_panel(view.panel, control_modal_card_radius(nullptr));
  apply_panel_frame(view, layout);
  lv_obj_set_style_pad_all(view.panel, view.panel_padding, LV_PART_MAIN);
  if (!build_widgets(view, layout.panel_w - 2 * view.panel_padding,
                     layout.panel_h - 2 * view.panel_padding, layout.back_size)) return false;
  if (view.automatic_view && view.roomy_grid) view.mode = CalendarView::SCHEDULE;
  if (shows_timeline(view)) center_schedule(view);
  if (view.source_count) {
    const bool reuse = warm && *warm;
    auto *published = reuse ? *warm : allocate<CompactEventCache::Bank>();
    if (!published) return false;
    view.cache.emplace(*published);
    if (reuse) *warm = nullptr;
  } else if (fixture) {
    view.fixture = allocate<CompactSnapshot>();
    if (!view.fixture) return false;
    populate_fixture(view);
  }
  active() = &view;
  if (lv_display_add_event_cb(display, refresh_scroll, LV_EVENT_REFR_START, &view))
    view.scroll_display = display;
  modal_page_cover::attach(view.panel);
#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
  view.bench_display = display;
  lv_display_add_event_cb(display, bench_refresh_complete, LV_EVENT_REFR_READY, &view);
  bench::record(bench::Calendar::OPEN);
  log_memory("open");
#endif
  show_range(view);
  return true;
}

inline void open(Date today, const lv_font_t *font, bool use_12h, const char *sources) {
  auto *core = active_espcontrol_app_core();
  if (active() || !core || screen_lock_enabled() ||
      control_modal_active().kind != ControlModalKind::NONE ||
      !core->display().current_mode_is(DisplayMode::ACTIVE)) return;
  log_memory("before open");
  auto *storage = allocate<View>();
  if (!storage) return;
  auto &view = *storage;
  if (!configure_sources(view, sources, ',')) {
    ESP_LOGW("family_calendar", "Expected up to eight distinct calendar entity IDs");
    return release(storage);
  }
  view.today = view.date = today;
  view.font = font;
  view.use_12h = use_12h;
  view.diagnostics = true;
  if (!initialize(view, true)) {
    destroy(storage);
    return;
  }
  control_modal_set_active(ControlModalKind::FAMILY_CALENDAR, view.overlay, close,
                           ControlModalDismissPolicy::DISMISS);
  log_memory("open");
}

}  // namespace espcontrol::family_calendar::ui

#include "family_calendar_editor.h"
