#pragma once

// Internal implementation detail for button_grid.h. Include button_grid.h from device YAML.

#include <functional>

#include "espcontrol_app_core.h"
#include "grid_navigation_service.h"
#include "lvgl_object_flags.h"
#include "page_scene_selection.h"
#include "wallpaper_background.h"

// Implemented by button_grid_image.h; navigation calls this when a subpage
// becomes active after the S3 camera screensaver released image buffers.
inline void refresh_visible_image_cards();

// ── Home Assistant-driven home-screen navigation ─────────────────────

struct NavigationHomeTargetEntry {
  int slot = 0;
  int display_order = 0;
  std::string label;
  std::string config;
  lv_obj_t *button = nullptr;
};

struct NavigationSubpageEntry {
  int slot = 0;
  int display_order = 0;
  std::string kind;
  lv_obj_t *screen = nullptr;
  lv_obj_t *back_button = nullptr;
  bool back_neutral_background = true;
  BtnSlot back_slot{};
  struct Card {
    int index = 0;
    lv_obj_t *button = nullptr;
    BtnSlot slot{};
    SubpageBtn definition{};
    int display_order = 0;
    bool neutral_background = true;
    bool sensor_surface = false;
    bool secondary_surface = false;
  };
  std::vector<Card> cards;
};

inline void navigation_release_subpage_runtime(NavigationSubpageEntry &entry);

using ButtonGridNavigationService =
    GridNavigationService<NavigationHomeTargetEntry, NavigationSubpageEntry>;

inline ButtonGridNavigationService &grid_navigation_service() {
  if (espcontrol::EspControlAppCore *core =
          espcontrol::active_espcontrol_app_core()) {
    return core->grid_navigation_service<ButtonGridNavigationService>();
  }
  // ESPHome may dispatch navigation cleanup while the core is still being
  // registered during startup. Preserve that state until core ownership is
  // available instead of turning the callback into a reboot.
  static ButtonGridNavigationService service;
  return service;
}

// Compatibility accessors for existing grid code. New runtime ownership lives
// in GridNavigationService so it can be migrated independently of the UI.
inline std::vector<NavigationHomeTargetEntry> &navigation_home_targets() {
  return grid_navigation_service().home_targets();
}

inline std::vector<NavigationSubpageEntry> &navigation_subpages() {
  return grid_navigation_service().subpages();
}

inline std::string navigation_trim(const std::string &value) {
  size_t start = 0;
  while (start < value.size() &&
         std::isspace(static_cast<unsigned char>(value[start]))) {
    start++;
  }
  size_t end = value.size();
  while (end > start &&
         std::isspace(static_cast<unsigned char>(value[end - 1]))) {
    end--;
  }
  return value.substr(start, end - start);
}

inline std::string navigation_lower(const std::string &value) {
  std::string out = value;
  for (char &ch : out) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return out;
}

inline void navigation_hide_modals() {
  if (espcontrol::pooled_application_selected()) {
    if (auto *scene = espcontrol::application_scene_navigation())
      scene->close_modal();
    return;
  }
  control_modal_close_nested_menu();
  control_modal_force_close_active();
}

inline void navigation_close_modals_for_display_takeover() {
  if (espcontrol::pooled_application_selected()) {
    if (auto *scene = espcontrol::application_scene_navigation())
      scene->display_takeover();
    return;
  }
  control_modal_close_nested_menu();
  control_modal_close_for_display_takeover(alarm_display_takeover_active());
}

inline bool navigation_return_home(lv_obj_t *main_page_obj) {
  if (espcontrol::pooled_application_selected()) {
    auto *scene = espcontrol::application_scene_navigation();
    return main_page_obj && scene && scene->home();
  }
  navigation_hide_modals();
  if (main_page_obj == nullptr) {
    ESP_LOGW("navigation", "Main page is not ready");
    return false;
  }
  if (lv_scr_act() != main_page_obj) {
    lv_scr_load_anim(main_page_obj, LV_SCR_LOAD_ANIM_NONE, 0, 0, false);
  }
  return true;
}

inline void navigation_clear_home_targets() {
  grid_navigation_service().clear_home_targets();
}

inline void navigation_clear_subpages() {
  lv_obj_t *active = lv_scr_act();
  for (auto &entry : navigation_subpages()) {
    if (entry.screen != nullptr && entry.screen != active) {
      navigation_release_subpage_runtime(entry);
      lv_obj_del(entry.screen);
    }
  }
  grid_navigation_service().clear_subpages();
  clock_bar_clear_button_grid_pages();
}

inline void navigation_register_home_target(int slot, int display_order,
                                            const std::string &label,
                                            const std::string &config,
                                            lv_obj_t *button) {
  if (slot <= 0 || button == nullptr) return;
  NavigationHomeTargetEntry entry;
  entry.slot = slot;
  entry.display_order = display_order;
  entry.label = navigation_trim(label);
  entry.config = config;
  entry.button = button;
  navigation_home_targets().push_back(entry);
}

// The device supplies the clock-bar refresh with its visibility and temperature state.
inline std::function<void()> &navigation_subpage_clock_bar_refresh() {
  static std::function<void()> refresh;
  return refresh;
}

inline void navigation_subpage_screen_changed(lv_event_t *) {
  auto &refresh = navigation_subpage_clock_bar_refresh();
  if (refresh) refresh();
}

inline void navigation_register_subpage(int slot, int display_order,
                                        const std::string &kind,
                                        lv_obj_t *screen) {
  if (slot <= 0 || screen == nullptr) return;
  NavigationSubpageEntry entry;
  entry.slot = slot;
  entry.display_order = display_order;
  entry.kind = navigation_lower(navigation_trim(kind));
  entry.screen = screen;
  navigation_subpages().push_back(entry);
  espcontrol::wallpaper_register_background(screen);
  clock_bar_register_button_grid_page(screen);
  // Both events run after LVGL has changed the active screen. Unloading also
  // restores temperatures immediately when returning home or opening another UI.
  lv_obj_add_event_cb(screen, navigation_subpage_screen_changed,
                      LV_EVENT_SCREEN_LOADED, nullptr);
  lv_obj_add_event_cb(screen, navigation_subpage_screen_changed,
                      LV_EVENT_SCREEN_UNLOADED, nullptr);
}

inline int navigation_slot_from_target(const std::string &target) {
  std::string value = navigation_lower(navigation_trim(target));
  const std::string prefix = "slot:";
  if (value.rfind(prefix, 0) != 0) return -1;
  value = navigation_trim(value.substr(prefix.size()));
  if (value.empty()) return -1;
  int slot = 0;
  for (char ch : value) {
    if (ch < '0' || ch > '9') return -1;
    slot = slot * 10 + (ch - '0');
    if (slot > MAX_GRID_SLOTS) return -1;
  }
  return slot;
}

inline NavigationHomeTargetEntry *navigation_find_label_target(
    const std::string &target, bool *duplicate_found = nullptr) {
  if (duplicate_found) *duplicate_found = false;
  std::string wanted = navigation_lower(navigation_trim(target));
  if (wanted.empty()) return nullptr;

  NavigationHomeTargetEntry *best = nullptr;
  for (auto &entry : navigation_home_targets()) {
    if (entry.button == nullptr || entry.label.empty()) continue;
    if (navigation_lower(entry.label) != wanted) continue;
    if (best == nullptr || entry.display_order < best->display_order) {
      if (best != nullptr && duplicate_found) *duplicate_found = true;
      best = &entry;
    } else if (duplicate_found) {
      *duplicate_found = true;
    }
  }
  return best;
}

inline NavigationHomeTargetEntry *navigation_find_slot_target(int slot) {
  if (slot <= 0) return nullptr;
  for (auto &entry : navigation_home_targets()) {
    if (entry.slot == slot && entry.button != nullptr) return &entry;
  }
  return nullptr;
}

inline NavigationSubpageEntry *navigation_find_first_kind(const std::string &kind) {
  std::string wanted = navigation_lower(navigation_trim(kind));
  if (wanted.empty()) return nullptr;
  NavigationSubpageEntry *best = nullptr;
  for (auto &entry : navigation_subpages()) {
    if (entry.screen == nullptr || entry.kind != wanted) continue;
    if (best == nullptr || entry.display_order < best->display_order) {
      best = &entry;
    }
  }
  return best;
}

inline NavigationSubpageEntry *navigation_find_slot(int slot) {
  if (slot <= 0) return nullptr;
  for (auto &entry : navigation_subpages()) {
    if (entry.screen != nullptr && entry.slot == slot) return &entry;
  }
  return nullptr;
}

inline int navigation_active_subpage_slot() {
  if (espcontrol::pooled_application_selected()) {
    auto *scene = espcontrol::application_scene_navigation();
    return scene ? scene->subpage_slot() : 0;
  }
  lv_obj_t *active = lv_scr_act();
  for (const auto &entry : navigation_subpages()) {
    if (entry.screen == active) return entry.slot;
  }
  return 0;
}

inline std::string navigation_active_subpage_label() {
  if (espcontrol::pooled_application_selected()) {
    auto *scene = espcontrol::application_scene_navigation();
    return scene ? std::string(scene->subpage_label()) : std::string{};
  }
  NavigationHomeTargetEntry *parent =
      navigation_find_slot_target(navigation_active_subpage_slot());
  return parent == nullptr ? "" : parent->label;
}

inline std::string navigation_visible_dashboard_page(lv_obj_t *main_page_obj) {
  std::string path;
  if (!main_page_obj) return path;
  if (espcontrol::pooled_application_selected()) {
    if (auto *scene = espcontrol::application_scene_navigation())
      path = scene->visible_page_path();
  } else if (!screen_lock_enabled() && !alarm_display_takeover_active()) {
    if (lv_scr_act() == main_page_obj) {
      path = "Home";
    } else if (const auto slot = navigation_active_subpage_slot(); slot > 0) {
      const auto label = navigation_active_subpage_label();
      path = "Home / " + (label.empty() ? "Folder " + std::to_string(slot) : label);
      if (!label.empty()) {
        for (const auto &sibling : navigation_home_targets()) {
          const auto *page = navigation_find_slot(sibling.slot);
          if (sibling.slot != slot && page && sibling.button &&
              !espcontrol::lvgl_flags::is_set<LV_OBJ_FLAG_HIDDEN>(sibling.button) &&
              navigation_lower(sibling.label) == navigation_lower(label)) {
            path += " [slot " + std::to_string(slot) + "]";
            break;
          }
        }
      }
    }
  }
  espcontrol::limit_home_assistant_page_state(path);
  return path;
}

inline void navigation_refresh_subpage_label() {
  if (espcontrol::pooled_application_selected()) {
    if (auto *scene = espcontrol::application_scene_navigation())
      scene->refresh_chrome();
    return;
  }
  if (network_status_modal_ui().overlay != nullptr) {
    set_clock_bar_subpage_label(espcontrol_i18n(std::string("Settings")));
    return;
  }
  set_clock_bar_subpage_label(navigation_active_subpage_label());
}

inline bool navigation_restore_subpage_slot(int slot) {
  NavigationSubpageEntry *entry = navigation_find_slot(slot);
  if (entry == nullptr || entry->screen == nullptr) return false;
  lv_scr_load_anim(entry->screen, LV_SCR_LOAD_ANIM_NONE, 0, 0, false);
  refresh_visible_image_cards();
  return true;
}

inline void navigation_register_subpage_back_button(int slot,
                                                    const BtnSlot &back_slot,
                                                    bool neutral_background = true) {
  NavigationSubpageEntry *entry = navigation_find_slot(slot);
  if (entry != nullptr) {
    entry->back_button = back_slot.btn;
    entry->back_neutral_background = neutral_background;
    entry->back_slot = back_slot;
  }
}

inline void navigation_register_subpage_card(int slot, int index,
                                             const BtnSlot &card_slot,
                                             const SubpageBtn &definition,
                                             bool neutral_background,
                                             bool sensor_surface,
                                             bool secondary_surface = false) {
  if (index <= 0 || card_slot.btn == nullptr) return;
  NavigationSubpageEntry *entry = navigation_find_slot(slot);
  if (entry == nullptr) return;
  entry->cards.push_back({index, card_slot.btn, card_slot, definition,
                          static_cast<int>(entry->cards.size()),
                          neutral_background, sensor_surface, secondary_surface});
}

inline void navigation_retire_subpage(int slot, lv_obj_t *main_page_obj) {
  std::vector<NavigationSubpageEntry> &entries = navigation_subpages();
  for (auto it = entries.begin(); it != entries.end(); ++it) {
    if (it->slot != slot) continue;
    if (it->screen != nullptr && it->screen == lv_scr_act()) {
      navigation_return_home(main_page_obj);
    }
    navigation_release_subpage_runtime(*it);
    clock_bar_unregister_button_grid_page(it->screen);
    if (it->screen != nullptr) lv_obj_del(it->screen);
    entries.erase(it);
    return;
  }
}

inline NavigationSubpageEntry::Card *navigation_subpage_card(
    NavigationSubpageEntry &entry, int index) {
  for (auto &card : entry.cards) {
    if (card.index == index) return &card;
  }
  return nullptr;
}

inline lv_obj_t *navigation_subpage_card_button(
    const NavigationSubpageEntry &entry, int index) {
  for (const auto &card : entry.cards) {
    if (card.index == index) return card.button;
  }
  return nullptr;
}

inline bool navigation_open_first_kind(const std::string &kind,
                                       lv_obj_t *main_page_obj) {
  navigation_hide_modals();
  NavigationSubpageEntry *target = navigation_find_first_kind(kind);
  if (target == nullptr) {
    ESP_LOGW("navigation", "No subpage of kind '%s'", navigation_trim(kind).c_str());
    return false;
  }
  lv_scr_load_anim(target->screen, LV_SCR_LOAD_ANIM_NONE, 0, 0, false);
  refresh_visible_image_cards();
  return true;
}

inline bool navigation_activate_home_target(NavigationHomeTargetEntry *target,
                                            lv_obj_t *main_page_obj) {
  if (target == nullptr || target->button == nullptr) return false;
  if (!navigation_return_home(main_page_obj)) return false;
  handle_button_click(target->config, target->slot, target->button);
  return true;
}

inline bool espcontrol_navigate(const std::string &target,
                                lv_obj_t *main_page_obj) {
  if (espcontrol::pooled_application_selected()) {
    auto *scene = espcontrol::application_scene_navigation();
    return main_page_obj && scene && scene->navigate(target);
  }
  std::string normalized = navigation_lower(navigation_trim(target));
  if (normalized.empty()) {
    ESP_LOGW("navigation", "Navigation target is empty");
    return false;
  }

  if (normalized == "home" || normalized == "main") {
    return navigation_return_home(main_page_obj);
  }

  navigation_hide_modals();

  bool duplicate_found = false;
  NavigationHomeTargetEntry *label_target =
    navigation_find_label_target(target, &duplicate_found);
  if (label_target != nullptr) {
    if (duplicate_found) {
      ESP_LOGW("navigation",
        "Multiple home-screen cards are labelled '%s'; activating slot %d",
        navigation_trim(target).c_str(), label_target->slot);
    }
    return navigation_activate_home_target(label_target, main_page_obj);
  }

  int slot = navigation_slot_from_target(target);
  if (slot > 0) {
    NavigationHomeTargetEntry *slot_target = navigation_find_slot_target(slot);
    if (slot_target != nullptr) {
      return navigation_activate_home_target(slot_target, main_page_obj);
    }
    ESP_LOGW("navigation", "Slot %d is not a configured home-screen card", slot);
    return false;
  }

  ESP_LOGW("navigation", "No home-screen card labelled '%s'", navigation_trim(target).c_str());
  return false;
}
