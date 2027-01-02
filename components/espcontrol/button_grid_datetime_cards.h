#pragma once

#include "external_memory_allocator.h"
#include "calendar_state_events.h"
#include "calendar_weekday.h"
#include "timezone_state_events.h"
#include "page_scene_selection.h"

// Internal implementation detail for button_grid.h. Include button_grid.h from device YAML.

struct CalendarCardRef {
  lv_obj_t *value_lbl;
  lv_obj_t *unit_lbl;
  lv_obj_t *label_lbl;
  bool show_time;
  bool show_weekday{false};
};

inline CalendarCardRef *calendar_card_refs() {
  // Fixed capacity keeps card references stable while storing metadata in PSRAM.
  static std::vector<CalendarCardRef, EspControlExternalAllocator<CalendarCardRef>>
      refs(MAX_GRID_SLOTS + MAX_SUBPAGE_ITEMS);
  return refs.data();
}

inline int &calendar_card_count() {
  static int count = 0;
  return count;
}

struct CalendarDateState {
  bool date_valid;
  int day;
  int month;
  bool time_valid;
  int hour;
  int minute;
  bool use_12h;
  int weekday{0};
};

inline CalendarDateState &calendar_date_state() {
  static CalendarDateState state = {false, 0, 0, false, 0, 0, false};
  return state;
}

inline bool calendar_date_valid() {
  return calendar_date_state().date_valid;
}

inline bool calendar_card_shows_time(const ParsedCfg &p) {
  return p.precision == "datetime";
}

inline void apply_calendar_card_text(const CalendarCardRef &ref,
                                     const CalendarDateState &state);

inline bool calendar_card_ref_ready(const CalendarCardRef &ref) {
  if (!ref.value_lbl || !ref.unit_lbl || !ref.label_lbl) return false;
  return lv_obj_is_valid(ref.value_lbl) &&
         lv_obj_is_valid(ref.unit_lbl) &&
         lv_obj_is_valid(ref.label_lbl);
}

inline void compact_calendar_card_refs() {
  CalendarCardRef *refs = calendar_card_refs();
  int &count = calendar_card_count();
  int write_index = 0;
  for (int read_index = 0; read_index < count; read_index++) {
    if (!calendar_card_ref_ready(refs[read_index])) continue;
    if (write_index != read_index) refs[write_index] = refs[read_index];
    write_index++;
  }
  count = write_index;
}

inline void reset_calendar_cards() {
  calendar_card_count() = 0;
}

inline void register_calendar_card(lv_obj_t *value_lbl, lv_obj_t *unit_lbl,
                                   lv_obj_t *label_lbl, bool show_time, bool show_weekday = false) {
  compact_calendar_card_refs();
  int &count = calendar_card_count();
  if (count >= MAX_GRID_SLOTS + MAX_SUBPAGE_ITEMS) {
    ESP_LOGW("calendar", "Too many calendar cards; skipping date updates");
    return;
  }
  calendar_card_refs()[count++] = {value_lbl, unit_lbl, label_lbl, show_time, show_weekday};
  CalendarDateState &state = calendar_date_state();
  apply_calendar_card_text(calendar_card_refs()[count - 1], state);
}

inline const char *calendar_month_name(int month) {
  static const char *months[] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
  };
  if (month < 1 || month > 12) return espcontrol_i18n("Date");
  return espcontrol_i18n(months[month - 1]);
}

inline void apply_calendar_card_text(const CalendarCardRef &ref,
                                     const CalendarDateState &state) {
  char value_buf[8];
  char label_buf[32];
  const char *value_text = "--";
  const char *unit_text = "";
  const char *label_text = espcontrol_i18n("Date");

  const int weekday = ref.show_weekday ? state.weekday : 0;
  if (ref.show_time) {
    if (state.time_valid &&
        state.day >= 1 && state.day <= 31 &&
        state.month >= 1 && state.month <= 12 &&
        state.hour >= 0 && state.hour <= 23 &&
        state.minute >= 0 && state.minute <= 59) {
      format_clock_time_without_suffix(value_buf, sizeof(value_buf),
                                       state.hour, state.minute, state.use_12h);
      value_text = value_buf;
      espcontrol::calendar_caption(label_buf, sizeof(label_buf), weekday, state.day, calendar_month_name(state.month));
      label_text = label_buf;
    }
  } else if (state.date_valid &&
             state.day >= 1 && state.day <= 31 &&
             state.month >= 1 && state.month <= 12) {
    snprintf(value_buf, sizeof(value_buf), "%d", state.day);
    value_text = value_buf;
    label_text = calendar_month_name(state.month);
    if (weekday) {
      espcontrol::calendar_caption(label_buf, sizeof(label_buf), weekday, 0, label_text);
      label_text = label_buf;
    }
  }
  if (ref.value_lbl) lv_label_set_display_text(ref.value_lbl, value_text);
  if (ref.unit_lbl) lv_label_set_display_text(ref.unit_lbl, unit_text);
  if (ref.label_lbl) lv_label_set_display_text(ref.label_lbl, label_text);
}

inline void refresh_calendar_cards() {
  if (espcontrol::pooled_application_selected()) {
    if (auto *scene = espcontrol::application_scene_navigation()) scene->refresh_content();
    return;
  }
  CalendarDateState &state = calendar_date_state();
  compact_calendar_card_refs();
  CalendarCardRef *refs = calendar_card_refs();
  int count = calendar_card_count();
  for (int i = 0; i < count; i++) {
    apply_calendar_card_text(refs[i], state);
  }
}

inline void update_calendar_cards(bool valid, int day, int month, int weekday = 0) {
  CalendarDateState &state = calendar_date_state();
  state.date_valid = valid && day >= 1 && day <= 31 && month >= 1 && month <= 12;
  state.day = state.date_valid ? day : 0;
  state.month = state.date_valid ? month : 0;
  state.weekday = state.date_valid ? weekday : 0;
  if (!state.date_valid && !state.time_valid) {
    state.hour = 0;
    state.minute = 0;
    state.use_12h = false;
  }

  const auto events = espcontrol::calendar_state_events();
  if (events.date) events.date(events.owner, valid, day, month, state.weekday);
  if (!espcontrol::pooled_application_selected()) refresh_calendar_cards();
}

inline void update_calendar_cards_time(bool valid, int day, int month,
                                       int hour, int minute, bool use_12h) {
  CalendarDateState &state = calendar_date_state();
  state.time_valid = valid &&
                     day >= 1 && day <= 31 &&
                     month >= 1 && month <= 12 &&
                     hour >= 0 && hour <= 23 &&
                     minute >= 0 && minute <= 59;
  state.hour = state.time_valid ? hour : 0;
  state.minute = state.time_valid ? minute : 0;
  state.use_12h = state.time_valid ? use_12h : false;
  if (state.time_valid) {
    if (state.day != day || state.month != month) state.weekday = 0;
    state.date_valid = true;
    state.day = day;
    state.month = month;
  }

  const auto events = espcontrol::calendar_state_events();
  if (events.time) events.time(events.owner, valid, day, month, hour, minute, use_12h);
  if (!espcontrol::pooled_application_selected()) refresh_calendar_cards();
}

inline bool parse_calendar_date_text(const std::string &value, int &day, int &month) {
  if (value.length() < 10) return false;
  if (!std::isdigit(static_cast<unsigned char>(value[0])) ||
      !std::isdigit(static_cast<unsigned char>(value[1])) ||
      !std::isdigit(static_cast<unsigned char>(value[2])) ||
      !std::isdigit(static_cast<unsigned char>(value[3])) ||
      value[4] != '-' ||
      !std::isdigit(static_cast<unsigned char>(value[5])) ||
      !std::isdigit(static_cast<unsigned char>(value[6])) ||
      value[7] != '-' ||
      !std::isdigit(static_cast<unsigned char>(value[8])) ||
      !std::isdigit(static_cast<unsigned char>(value[9]))) {
    return false;
  }
  int parsed_month = (value[5] - '0') * 10 + (value[6] - '0');
  int parsed_day = (value[8] - '0') * 10 + (value[9] - '0');
  if (parsed_day < 1 || parsed_day > 31 || parsed_month < 1 || parsed_month > 12) return false;
  day = parsed_day;
  month = parsed_month;
  return true;
}

inline bool parse_calendar_date_text_dmy(const std::string &value, int &day, int &month) {
  if (value.length() < 10) return false;
  if (!std::isdigit(static_cast<unsigned char>(value[0])) ||
      !std::isdigit(static_cast<unsigned char>(value[1])) ||
      (value[2] != '/' && value[2] != '-') ||
      !std::isdigit(static_cast<unsigned char>(value[3])) ||
      !std::isdigit(static_cast<unsigned char>(value[4])) ||
      (value[5] != '/' && value[5] != '-') ||
      !std::isdigit(static_cast<unsigned char>(value[6])) ||
      !std::isdigit(static_cast<unsigned char>(value[7])) ||
      !std::isdigit(static_cast<unsigned char>(value[8])) ||
      !std::isdigit(static_cast<unsigned char>(value[9]))) {
    return false;
  }
  int parsed_day = (value[0] - '0') * 10 + (value[1] - '0');
  int parsed_month = (value[3] - '0') * 10 + (value[4] - '0');
  if (parsed_day < 1 || parsed_day > 31 || parsed_month < 1 || parsed_month > 12) return false;
  day = parsed_day;
  month = parsed_month;
  return true;
}

inline bool update_calendar_cards_from_date_text(const std::string &value) {
  int day = 0;
  int month = 0;
  bool valid = parse_calendar_date_text(value, day, month) ||
               parse_calendar_date_text_dmy(value, day, month);
  if (valid) update_calendar_cards(true, day, month, espcontrol::calendar_weekday(value, day, month));
  return valid;
}

inline std::string calendar_date_entity_or_default(const std::string &entity_id) {
  return entity_id.empty() ? std::string("sensor.date") : entity_id;
}

inline void subscribe_calendar_date_source(const std::string &entity_id) {
  std::string source = calendar_date_entity_or_default(entity_id);
  static std::vector<std::string> subscribed;
  static uint32_t subscribed_generation = 0;
  const uint32_t generation = ha_subscription_generation();
  if (subscribed_generation != generation) {
    subscribed.clear();
    subscribed_generation = generation;
  }
  for (const auto &existing : subscribed) {
    if (existing == source) return;
  }
  subscribed.push_back(source);
  ha_subscribe_state(
    source,
    std::function<void(esphome::StringRef)>([](esphome::StringRef state) {
      update_calendar_cards_from_date_text(string_ref_limited(state, 16));
    })
  );
}

struct TimezoneCardRef {
  lv_obj_t *value_lbl;
  lv_obj_t *unit_lbl;
  lv_obj_t *label_lbl;
  std::string timezone;
  std::string label;
  bool show_label;
};

struct TimezoneCardState {
  bool valid = false;
  time_t epoch = 0;
  std::string active_timezone;
  bool use_12h = false;
};

inline TimezoneCardState &timezone_card_state() {
  static TimezoneCardState state;
  return state;
}

inline TimezoneCardRef *timezone_card_refs() {
  // Fixed capacity keeps card references stable while storing metadata in PSRAM.
  static std::vector<TimezoneCardRef, EspControlExternalAllocator<TimezoneCardRef>>
      refs(MAX_GRID_SLOTS + MAX_SUBPAGE_ITEMS);
  return refs.data();
}

inline int &timezone_card_count() {
  static int count = 0;
  return count;
}

inline void reset_timezone_cards() {
  timezone_card_count() = 0;
}

inline std::string timezone_city_label(const std::string &tz_option) {
  std::string tz_id = timezone_id_from_option(effective_timezone_option(tz_option));
  if (tz_id.empty()) return espcontrol_i18n("World Clock");
  if (tz_id == "UTC") return "UTC";
  size_t slash = tz_id.rfind('/');
  std::string city = slash == std::string::npos ? tz_id : tz_id.substr(slash + 1);
  for (char &ch : city) {
    if (ch == '_') ch = ' ';
  }
  return city.empty() ? espcontrol_i18n(std::string("World Clock")) : city;
}

inline bool timezone_localtime(const std::string &tz_option, time_t epoch, struct tm &out) {
  int offset_minutes = 0;
  if (!timezone_offset_minutes_at_utc(effective_timezone_option(tz_option), epoch, offset_minutes)) return false;
  time_t local_epoch = epoch + static_cast<time_t>(offset_minutes) * 60;
  return gmtime_r(&local_epoch, &out) != nullptr;
}

inline void apply_timezone_card_text(const TimezoneCardRef &ref,
                                     bool valid,
                                     time_t epoch,
                                     const std::string &active_timezone,
                                     bool use_12h) {
  std::string tz_option = ref.timezone.empty() ? active_timezone : ref.timezone;
  std::string label = ref.show_label
    ? (ref.label.empty() ? timezone_city_label(tz_option) : ref.label)
    : std::string("");
  const char *value_text = "--:--";
  const char *unit_text = "";
  char value_buf[8];

  if (valid) {
    struct tm local_tm;
    if (timezone_localtime(tz_option, epoch, local_tm)) {
      int hour = local_tm.tm_hour;
      int minute = local_tm.tm_min;
      format_clock_time_without_suffix(value_buf, sizeof(value_buf),
                                       hour, minute, use_12h);
      value_text = value_buf;
    }
  }

  if (ref.value_lbl) lv_label_set_display_text(ref.value_lbl, value_text);
  if (ref.unit_lbl) lv_label_set_display_text(ref.unit_lbl, unit_text);
  if (ref.label_lbl) lv_label_set_display_text(ref.label_lbl, label.c_str());
}

inline bool timezone_card_ref_ready(const TimezoneCardRef &ref) {
  if (!ref.value_lbl || !ref.unit_lbl || !ref.label_lbl) return false;
  return lv_obj_is_valid(ref.value_lbl) &&
         lv_obj_is_valid(ref.unit_lbl) &&
         lv_obj_is_valid(ref.label_lbl);
}

inline void compact_timezone_card_refs() {
  TimezoneCardRef *refs = timezone_card_refs();
  int &count = timezone_card_count();
  int write_index = 0;
  for (int read_index = 0; read_index < count; read_index++) {
    if (!timezone_card_ref_ready(refs[read_index])) continue;
    if (write_index != read_index) refs[write_index] = refs[read_index];
    write_index++;
  }
  count = write_index;
}

inline void register_timezone_card(lv_obj_t *value_lbl, lv_obj_t *unit_lbl,
                                   lv_obj_t *label_lbl,
                                   const std::string &timezone,
                                   const std::string &label,
                                   bool show_label = true) {
  compact_timezone_card_refs();
  int &count = timezone_card_count();
  if (count >= MAX_GRID_SLOTS + MAX_SUBPAGE_ITEMS) {
    ESP_LOGW("timezone", "Too many timezone cards; skipping time updates");
    return;
  }
  timezone_card_refs()[count++] = {value_lbl, unit_lbl, label_lbl, timezone, label, show_label};
  const TimezoneCardState &state = timezone_card_state();
  apply_timezone_card_text(timezone_card_refs()[count - 1], state.valid,
                           state.epoch, state.active_timezone, state.use_12h);
}

inline void update_timezone_cards(bool valid,
                                  time_t epoch,
                                  const std::string &active_timezone,
                                  bool use_12h) {
  TimezoneCardState &state = timezone_card_state();
  state.valid = valid;
  state.epoch = epoch;
  state.active_timezone = active_timezone;
  state.use_12h = use_12h;
  const auto& events = espcontrol::timezone_state_events();
  if (events.update) events.update(events.owner, valid, epoch, active_timezone, use_12h);
  if (espcontrol::pooled_application_selected()) return;
  compact_timezone_card_refs();
  TimezoneCardRef *refs = timezone_card_refs();
  int count = timezone_card_count();
  for (int i = 0; i < count; i++) {
    apply_timezone_card_text(refs[i], valid, epoch, active_timezone, use_12h);
  }
}
