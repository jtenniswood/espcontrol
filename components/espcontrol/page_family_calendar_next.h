#pragma once

#include <utility>

#include "family_calendar_next.h"
#include "page_family_calendar_modal.h"

namespace espcontrol::pages {

// One bounded action lane shared by the visible, opted-in wide cards. Entries
// own only the next event. The full calendar remains the sole range-cache owner.
class PageFamilyCalendarNext {
 public:
  ~PageFamilyCalendarNext() { clear(); }

  void bind(PageBindingToken token) {
    if (!token.binding || token.back || find(token)) return;
    auto *entry = family_calendar::ui::allocate<Entry>();
    if (!entry) return;
    entry->token = token;
    entry->next = entries_;
    entries_ = entry;
    force_ = true;
  }

  void unbind(PageBindingToken token) {
    auto **link = &entries_;
    while (*link && !matches((*link)->token, token)) link = &(*link)->next;
    auto *entry = *link;
    if (!entry) return;
    if (pending_ == entry) cancel();
    *link = entry->next;
    family_calendar::ui::release(entry);
  }

  void clear() {
    cancel();
    while (entries_) {
      auto *entry = entries_;
      entries_ = entry->next;
      family_calendar::ui::release(entry);
    }
  }

  bool label(PageBindingToken token, char *text, size_t size) const {
    const auto *entry = find(token);
    if (!entry || !entry->preview.found || size < 2) return false;
    const auto &event = entry->preview.event;
    auto date = entry->day;
    char clock[16];
    const char *when = espcontrol_i18n("All day");
    if (event.all_day) date.day = std::max<int64_t>(date.day, event.interval.start);
    else {
      family_calendar::local_date(event.interval.start, date);
      family_calendar::ui::format_time(clock, sizeof(clock), event.interval.start, calendar_date_state().use_12h);
      when = clock;
    }
    const char *day = date.day > entry->day.day ? espcontrol_i18n("Tomorrow") : "";
    const int count = std::snprintf(text, size, "%s%s%s%s", day, *day ? " " : "", when, entry->preview.title[0] ? " · " : "");
    if (count < 0 || static_cast<size_t>(count) >= size) return false;
    copy_display_text(text + count, size - count, entry->preview.title);
    return true;
  }

  bool loop(const PageStore &store, const PageFamilyCalendarModal &calendar, bool exposed) {
    if (!entries_) return false;
    const bool changed = std::exchange(changed_, false);
    if (!exposed) {
      if (pending_) { pending_->attempted = false; cancel(); }
      return changed;
    }
    const auto tick = lv_tick_get();
    if (!force_ && tick - last_poll_ < 1000) return changed;
    force_ = false;
    last_poll_ = tick;
    const auto now = std::time(nullptr);
    family_calendar::Date date;
    if (!family_calendar::local_date(now, date) || family_calendar::civil_fields(date).year < 2019) return changed;
    const family_calendar::NextWindow window{family_calendar::local_day(date), family_calendar::local_day({date.day + 1}), now};
    const auto connection = ha_read_coordinator().connection_generation();
    const bool new_connection = connection != connection_;
    if (new_connection) { cancel(); connection_ = connection; }
    for (auto *entry = entries_; entry; entry = entry->next) {
      if (entry->day.day != date.day) {
        changed_ |= entry->preview.found;
        entry->preview = {};
        entry->day = date;
        entry->known = false;
        entry->attempted = false;
        if (pending_ == entry) cancel();
      } else if (entry->preview.found && family_calendar::next_time(entry->preview.event, window) == family_calendar::NO_NEXT_TIME) {
        entry->preview = {};
        entry->known = false;
        entry->attempted = false;
        changed_ = true;
      }
      if (new_connection) entry->attempted = false;
    }

    const bool connected = ha_api_state_connected();
    if (pending_) {
      if (!connected || tick - sent_ >= 12000) cancel();
      else return std::exchange(changed_, false) || changed;
    }
    Entry *due = nullptr;
    for (auto *entry = entries_; entry; entry = entry->next) {
      if (!connected && entry->known) continue;
      if (entry->attempted && tick - entry->last_attempt < REFRESH_MILLISECONDS) continue;
      if (!due || (due->attempted && (!entry->attempted || tick - entry->last_attempt > tick - due->last_attempt))) due = entry;
    }
    if (due) request(store, calendar, *due, window, tick, connected);
    return std::exchange(changed_, false) || changed;
  }

 private:
  static constexpr uint32_t REFRESH_MILLISECONDS = 120000;
  struct Entry {
    PageBindingToken token;
    family_calendar::NextEvent preview;
    family_calendar::Date day;
    Entry *next{nullptr};
    uint32_t last_attempt{0};
    bool attempted{false}, known{false};
  };

  static bool matches(const PageBindingToken &a, const PageBindingToken &b) {
    return a.configuration == b.configuration && a.binding == b.binding && a.page == b.page && a.card == b.card &&
           a.shell == b.shell && a.back == b.back;
  }

  const Entry *find(PageBindingToken token) const {
    for (const auto *entry = entries_; entry; entry = entry->next)
      if (matches(entry->token, token)) return entry;
    return nullptr;
  }

  void cancel() {
    const auto call = std::exchange(call_, 0);
    pending_ = nullptr;
    if (call) ha_cancel_action_response_callback(call, "calendar launcher retired");
  }

  void request(const PageStore &store, const PageFamilyCalendarModal &calendar, Entry &entry,
               const family_calendar::NextWindow &window, uint32_t tick, bool connected) {
    entry.attempted = true;
    entry.last_attempt = tick;
    const ConfigurationHandle card{entry.token.configuration, entry.token.card};
    const auto *config = store.card(card);
    if (!config) return;
    const auto primary = store.field(*config, CardField::ENTITY);
    if (primary.empty()) return;
    const auto extras = cfg_option_value(std::string(store.field(*config, CardField::OPTIONS)), "calendar_sources");
    std::array<std::string_view, family_calendar::MAX_SOURCES> sources;
    uint8_t count = 0;
    if (!family_calendar::append_sources(sources, count, primary, '|') || count != 1 ||
        !family_calendar::append_sources(sources, count, extras, '|')) return;
    const auto *warm = calendar.cached_range(card);
    family_calendar::NextEvent preview;
    int64_t oldest;
    const auto oldest_allowed = connected ? window.now - REFRESH_MILLISECONDS / 1000 : 0;
    if (warm && family_calendar::next_from_cache<family_calendar::CompactSnapshot>(*warm, window, count, oldest_allowed, preview, oldest)) {
      if (connected) entry.last_attempt -= static_cast<uint32_t>(std::min<int64_t>(REFRESH_MILLISECONDS, (window.now - oldest) * 1000));
      publish(entry, preview);
      return;
    }
    if (!connected || !ha_internal_heap_available("calendar launcher")) return;

    char start[24], end[24];
    if (!family_calendar::ui::format_utc(window.today.instants.start, start) ||
        !family_calendar::ui::format_utc(window.tomorrow.instants.end, end)) return;
    char ids[family_calendar::MAX_SOURCES * (family_calendar::MAX_SOURCE_BYTES + 1)];
    size_t used = 0;
    for (uint8_t index = 0; index < count; ++index) {
      if (index) ids[used++] = ',';
      std::memcpy(ids + used, sources[index].data(), sources[index].size());
      used += sources[index].size();
    }
    ids[used] = '\0';
    const auto projection = family_calendar::next_event_template(window, count);
    static uint32_t sequence = 0;
    const uint32_t call = 0x44000000u | (++sequence & 0x00ffffffu);
    esphome::api::HomeassistantActionRequest action;
    if (!ha_action_begin(action, "calendar.get_events", false, 3, call)) return;
    action.wants_response = true;
    ha_set_action_string(action.response_template, projection.c_str());
    ha_action_add_data(action, "entity_id", ids);
    ha_action_add_data(action, "start_date_time", start);
    ha_action_add_data(action, "end_date_time", end);
    call_ = call;
    pending_ = &entry;
    sent_ = tick;
    const auto connection = connection_;
    if (!ha_register_action_response_callback(call, [this, call, connection](const esphome::api::ActionResponse &response) {
          accept(call, connection, response);
        }) || !ha_action_send(action)) cancel();
  }

  void publish(Entry &entry, const family_calendar::NextEvent &preview) {
    const auto &previous = entry.preview;
    changed_ |= previous.found != preview.found || (preview.found &&
        (previous.event.interval.start != preview.event.interval.start || previous.event.all_day != preview.event.all_day ||
         std::strcmp(previous.title, preview.title) != 0));
    entry.known = true;
    entry.preview = preview;
  }

  void accept(uint32_t call, uint32_t connection, const esphome::api::ActionResponse &response) {
    if (!pending_ || call != call_) return;
    auto *entry = std::exchange(pending_, nullptr);
    call_ = 0;
    if (!response.is_success() || !ha_api_state_connected() || connection != ha_read_coordinator().connection_generation()) return;
    const auto now = std::time(nullptr);
    family_calendar::Date date;
    if (!family_calendar::local_date(now, date) || date.day != entry->day.day) return;
    const family_calendar::NextWindow window{family_calendar::local_day(date), family_calendar::local_day({date.day + 1}), now};
    const auto json = response.get_json();
    const auto *payload = json["response"].as<const char *>();
    if (!payload) return;
    family_calendar::NextEvent preview;
    const auto size = strnlen(payload, family_calendar::MAX_NEXT_RESPONSE_BYTES + 1);
    if (family_calendar::next_result({payload, size}, window, preview)) publish(*entry, preview);
    force_ = true;
  }

  Entry *entries_{nullptr}, *pending_{nullptr};
  uint32_t call_{0}, sent_{0}, last_poll_{0}, connection_{0};
  bool force_{false}, changed_{false};
};

}  // namespace espcontrol::pages
