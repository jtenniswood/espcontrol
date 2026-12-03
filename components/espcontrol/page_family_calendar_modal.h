#pragma once

#include "page_modal_runtime.h"

namespace espcontrol::pages {

struct PageFamilyCalendarStyle {
  void *owner{nullptr};
  CardPalette (*palette)(void *, const ParsedCfg &){nullptr};
  const lv_font_t *(*font)(void *, PageModalToken, bool secondary){nullptr};
};

class PageFamilyCalendarModal final : public PageModalPort {
 public:
  using OriginValid = bool (*)(void *, PageBindingToken);
  PageFamilyCalendarModal(PageFamilyCalendarStyle style, void *owner, OriginValid valid)
      : style_(style), owner_(owner), valid_(valid) {}
  ~PageFamilyCalendarModal() override { clear_cache(); }
  void install(PageModalRuntime &runtime) { runtime_ = &runtime; }

  void clear_cache() {
    family_calendar::ui::release(warm_);
    warm_ = nullptr;
    cached_card_ = {};
    retain_cache_ = false;
  }

  void configuration_changed(uint32_t generation) {
    if ((warm_ && cached_card_.generation != generation) ||
        (view_ && token_.configuration != generation)) clear_cache();
  }

  void maintain_cache() {
    if (!warm_) return;
    const uint32_t now = lv_tick_get();
    if (now - cache_checked_at_ < 1000) return;
    cache_checked_at_ = now;
    if (cache_under_pressure()) clear_cache();
  }

  const family_calendar::CompactEventCache::Bank *cached_range(ConfigurationHandle card) const {
    return cached_card_.generation == card.generation && cached_card_.index == card.index ? warm_ : nullptr;
  }

  bool valid_origin(PageBindingToken token) const override {
    return valid_ && valid_(owner_, token);
  }

  ControlModalKind kind(const PageStore &store, ConfigurationHandle card) const override {
    const auto *row = store.card(card);
    if (!runtime_ || !row) return ControlModalKind::NONE;
    const auto type = store.field(*row, CardField::TYPE);
    return type == "family_calendar" || type == "agenda_now" || type == "agenda_next"
        ? ControlModalKind::FAMILY_CALENDAR : ControlModalKind::NONE;
  }

  bool ready() const override { return lv_is_initialized(); }
  // The calendar can stay on screen while Home Assistant is offline.
  bool connected() const override { return true; }
  uint32_t connection_generation() const override { return 0; }

  void *create(const PageStore &store, ConfigurationHandle card, PageModalToken token) override {
    if (view_ || family_calendar::ui::active() || kind(store, card) != token.kind || !style_.font ||
        !ha_internal_heap_available("family calendar")) return nullptr;
    if (warm_ && (cached_card_.generation != card.generation || cached_card_.index != card.index || cache_under_pressure()))
      clear_cache();
    const auto *font = style_.font(style_.owner, token, false);
    if (!font) return nullptr;
#ifdef ESPCONTROL_FAMILY_CALENDAR_BENCH
    family_calendar::ui::log_memory("before open");
#endif
    const auto *row = store.card(card);
    ParsedCfg config;
    auto &options = config.options;
    options = store.field(*row, CardField::OPTIONS);
    auto *view = family_calendar::ui::allocate<family_calendar::ui::View>();
    if (!view) return nullptr;
    const auto main_calendar = store.field(*row, CardField::ENTITY);
    const auto more = cfg_option_value(options, "calendar_sources");
    if (!family_calendar::ui::configure_sources(*view, main_calendar, '|') ||
        (!main_calendar.empty() && !family_calendar::ui::configure_sources(*view, more, '|'))) {
      view->source_count = 0;
    }
#if defined(ESPCONTROL_FAMILY_CALENDAR_EDITOR) && LV_USE_KEYBOARD && LV_USE_TEXTAREA && LV_USE_DROPDOWN && LV_USE_CHECKBOX
    const auto writable = cfg_option_value(options, "calendar_writable_sources");
    std::array<std::string_view, family_calendar::MAX_SOURCES> picked{};
    uint8_t picked_count = 0;
    if (family_calendar::append_sources(picked, picked_count, writable, '|'))
      for (uint8_t i = 0; i < view->source_count; ++i)
        if (std::find(picked.begin(), picked.begin() + picked_count, view->sources[i]) != picked.begin() + picked_count)
          view->write_sources |= 1u << i;
#endif
    const auto start_view = cfg_option_value(options, "calendar_view");
    if (start_view == "month") view->mode = family_calendar::CalendarView::MONTH;
    if (start_view == "schedule" || start_view == "week") view->mode = family_calendar::CalendarView::SCHEDULE;
    view->automatic_view = start_view.empty() && store.field(*row, CardField::TYPE) == "family_calendar";
    view->monday = cfg_option_value(options, "calendar_week_start") != "sunday";
    const auto schedule_days = cfg_option_value(options, "calendar_schedule_days");
    if (schedule_days.size() == 1 && schedule_days[0] >= '1' && schedule_days[0] <= '7')
      view->schedule_limit = schedule_days[0] - '0';
    view->source_colours.load(cfg_option_value(options, "calendar_source_colours"));
    view->profiles.load(cfg_option_value(options, "calendar_profiles"),
                        cfg_option_value(options, "calendar_source_profiles"));
    if (style_.palette) {
      const auto palette = style_.palette(style_.owner, config);
      view->on_color = palette.on_val;
      if (palette.custom_background) view->custom_off_color = palette.off_val;
    }
    view->font = font;
    view->secondary_font = style_.font(style_.owner, token, true);
    view->use_12h = calendar_date_state().use_12h;
    view->owner = this;
    view->input_allowed = [](void *owner) {
      const auto &modal = *static_cast<PageFamilyCalendarModal *>(owner);
      return modal.runtime_->interactive(modal.token_);
    };
    view->request_close = [](void *owner) {
      const auto &modal = *static_cast<PageFamilyCalendarModal *>(owner);
      modal.runtime_->notify_closed(modal.token_);
    };
    view->time_valid = local_today(view->event_now, view->today);
    view->date = view->today;
    modal_label_ = store.field(*row, CardField::LABEL);
    if (modal_label_.empty()) modal_label_ = espcontrol_i18n("Calendar");
    view_ = view;
    token_ = token;
    retain_cache_ = false;
    return view;
  }

  bool initialize(void *context, PageModalToken token) override {
    if (context != view_ || token.opening != token_.opening) return false;
    last_check_ = lv_tick_get();
    connection_ = ha_read_coordinator().connection_generation();
    if (!family_calendar::ui::initialize(*view_, false, &warm_)) return false;
    set_clock_bar_modal_label(modal_label_);
    return true;
  }
  bool visible(void *context) const override {
    return context == view_ && view_ && view_->overlay &&
        !lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(view_->overlay);
  }
  void update(void *context, PageModalToken token) override {
    if (context != view_ || token.opening != token_.opening) return;
    family_calendar::ui::update_editor(*view_);
    const uint32_t tick = lv_tick_get();
    if (tick - last_check_ < 1000) return;
    last_check_ = tick;
    if (!view_->editor && view_->clock_height != family_calendar::ui::clock_bar_height()) {
      family_calendar::ui::apply_panel_frame(*view_, control_modal_calc_layout(100, false));
      family_calendar::ui::render(*view_);
    }
    family_calendar::Date today;
    const auto now = std::time(nullptr);
    if (!local_today(now, today)) return;
    family_calendar::ui::update_event_clock(*view_, now);
    const auto connection = ha_read_coordinator().connection_generation();
    const bool day_changed = today.day != view_->today.day;
    const bool refresh_due = view_->cache && !view_->pager.active() && !view_->slices_remaining &&
        tick - view_->last_read >= 120000;
    if (!view_->time_valid || day_changed || connection != connection_ || refresh_due) {
      const bool background = refresh_due && view_->time_valid && !day_changed && connection == connection_ && ha_api_state_connected();
      const bool move_to_today = !view_->time_valid || (day_changed && !view_->selection.open &&
          !view_->pager.active() && view_->date.day == view_->today.day);
      if (move_to_today) {
        view_->date = today;
        view_->agenda_scroll = 0;
      }
      view_->time_valid = true;
      view_->today = today;
      if (connection != connection_ && view_->selection.open && view_->preview_state == family_calendar::ui::PreviewState::UNAVAILABLE)
        view_->preview_state = family_calendar::ui::PreviewState::PENDING;
      connection_ = connection;
      if (move_to_today && family_calendar::ui::shows_timeline(*view_))
        family_calendar::ui::center_schedule(*view_);
      if (view_->pager.active()) family_calendar::ui::render(*view_);
      else family_calendar::ui::show_range(*view_, background);
    }
    if (family_calendar::ui::shows_timeline(*view_))
      family_calendar::ui::update_schedule_clock(*view_, family_calendar::local_minute(now));
  }
  ControlModalDismissPolicy dismiss_policy(void *) const override { return ControlModalDismissPolicy::DISMISS; }
  void retire(void *, PageModalClose reason) override {
    retain_cache_ = reason == PageModalClose::USER || reason == PageModalClose::SWITCH;
    if (family_calendar::ui::active() == view_) set_clock_bar_modal_label("");
    family_calendar::ui::retire(*view_);
  }
  void destroy(void *) override {
    if (auto *saved = family_calendar::ui::destroy(view_, retain_cache_)) {
      clear_cache();
      warm_ = saved;
      cached_card_ = {token_.configuration, token_.card};
      cache_checked_at_ = lv_tick_get();
      if (cache_under_pressure()) clear_cache();
    }
    view_ = nullptr;
    token_ = {};
  }

 private:
  using CacheBank = family_calendar::CompactEventCache::Bank;

  static bool cache_under_pressure() {
    constexpr auto memory = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    return heap_caps_get_free_size(memory) < IMAGE_CARD_MEMORY_HEADROOM_BYTES + sizeof(CacheBank) ||
        heap_caps_get_largest_free_block(memory) < sizeof(CacheBank);
  }

  static bool local_today(time_t now, family_calendar::Date &result) {
    std::tm local{};
    if (!localtime_r(&now, &local) || local.tm_year < 119) return false;
    result = family_calendar::civil_date(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
    return true;
  }

  PageFamilyCalendarStyle style_;
  std::string modal_label_;
  void *owner_;
  OriginValid valid_;
  PageModalRuntime *runtime_{nullptr};
  family_calendar::ui::View *view_{nullptr};
  CacheBank *warm_{nullptr};
  ConfigurationHandle cached_card_{};
  PageModalToken token_{};
  uint32_t last_check_{0}, connection_{0}, cache_checked_at_{0};
  bool retain_cache_{false};
};

}  // namespace espcontrol::pages
