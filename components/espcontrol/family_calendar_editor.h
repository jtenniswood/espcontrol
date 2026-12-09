#pragma once

#include "family_calendar_ui.h"
#include "family_calendar_write.h"

namespace espcontrol::family_calendar::ui {

#if defined(ESPCONTROL_FAMILY_CALENDAR_EDITOR) && LV_USE_KEYBOARD && LV_USE_TEXTAREA && LV_USE_DROPDOWN && LV_USE_CHECKBOX

enum class WriteIntent : uint8_t { NONE, CAPABILITIES, DETAIL, CREATE, UPDATE, DELETE };
enum class EditField : uint8_t { TITLE, FIRST_DATE, FIRST_TIME, LAST_DATE, LAST_TIME, LOCATION, NOTES, COUNT };

struct Editor {
  lv_obj_t *panel{nullptr}, *fields{nullptr}, *keyboard{nullptr}, *status{nullptr};
  lv_obj_t *destination{nullptr}, *repeat{nullptr}, *all_day{nullptr}, *summary{nullptr}, *save{nullptr};
  lv_obj_t *profile_fields{nullptr}, *default_profiles{nullptr};
  std::array<lv_obj_t *, MAX_PROFILES> profile_checks{};
  std::array<lv_obj_t *, static_cast<size_t>(EditField::COUNT)> text{};
  std::array<lv_obj_t *, 2> time_rows{};
  std::array<uint8_t, MAX_SOURCES> destinations{};
  EventDraftTimes times;
  char ticket[EDIT_TICKET_BYTES + 1]{}, id[EDIT_TICKET_BYTES + 1]{};
  char location[EDIT_LOCATION_BYTES + 1]{}, notes[EDIT_NOTES_BYTES + 1]{};
  char delete_title[EDIT_TITLE_BYTES + 1]{};
  Action action{Action::ADD};
  WriteIntent queued{WriteIntent::NONE}, sent{WriteIntent::NONE};
  uint32_t saved_at{0};
  uint8_t source{0};
  bool ready{false}, saved{false}, reconcile{false}, profiles_dirty{false};
};

inline void editor_message(Editor &editor, const char *message) {
  lv_label_set_text_static(editor.status, *message ? espcontrol_i18n(message) : "");
}

inline void editor_ready(Editor &editor, bool ready) {
  editor.ready = ready;
  const auto set_ready = [ready](lv_obj_t *control) {
    if (control) lv_obj_set_state(control, LV_STATE_DISABLED, !ready);
  };
  set_ready(editor.save);
  set_ready(editor.default_profiles);
  for (auto *profile : editor.profile_checks) set_ready(profile);
}

inline void destroy_editor(View &view) {
  if (!view.editor) return;
  auto *editor = view.editor;
  view.editor = nullptr;
  if (editor->panel) lv_obj_del(editor->panel);
  release(editor);
}

inline bool paint_write_controls(View &view) {
  if (!view.write_actions[0]) return false;
  const bool connected = ha_api_state_connected() && view.write_connection == ha_read_coordinator().connection_generation();
  const bool detail = connected && view.selection.open && !view.editor;
  const uint8_t source = detail ? 1u << view.selection.event.source : 0;
  const bool add = connected && view.create_sources && !view.selection.open &&
      !view.editor && !view.pager.active();
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.write_actions[0], !add);
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.write_actions[1], !(source & view.edit_sources));
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(view.write_actions[2], !(source & view.delete_sources));
  return add;
}

inline void hide_editor_keyboard(Editor &editor) {
  if (!editor.keyboard) return;
  lv_keyboard_set_textarea(editor.keyboard, nullptr);
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(editor.keyboard, true);
  lv_obj_set_height(editor.fields, lv_obj_get_height(editor.panel) - 118);
}

inline void editor_keyboard(lv_event_t *event) {
  auto *view = active();
  if (!accepts_input(view) || !view->editor || !view->editor->ready) return;
  auto &editor = *view->editor;
  auto *input = static_cast<lv_obj_t *>(lv_event_get_target(event));
  if (!editor.keyboard) {
    editor.keyboard = lv_keyboard_create(editor.panel);
    if (!editor.keyboard) return;
    lv_obj_set_size(editor.keyboard, lv_pct(100), lv_pct(44));
    lv_obj_align(editor.keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    static const char *const number_keys[] = {
        "1", "2", "3", LV_SYMBOL_BACKSPACE, "\n",
        "4", "5", "6", LV_SYMBOL_LEFT, "\n",
        "7", "8", "9", LV_SYMBOL_RIGHT, "\n",
        "-", "0", ":", LV_SYMBOL_OK, "",
    };
    constexpr auto width = static_cast<lv_buttonmatrix_ctrl_t>(1);
    static constexpr lv_buttonmatrix_ctrl_t number_widths[] = {
        width, width, width, width, width, width, width, width,
        width, width, width, width, width, width, width, width,
    };
    lv_keyboard_set_map(editor.keyboard, LV_KEYBOARD_MODE_USER_1, number_keys, number_widths);
    for (const auto code : {LV_EVENT_READY, LV_EVENT_CANCEL})
      lv_obj_add_event_cb(editor.keyboard, [](lv_event_t *) {
        if (auto *current = active(); accepts_input(current) && current->editor)
          hide_editor_keyboard(*current->editor);
      }, code, nullptr);
  }
  const bool numeric = input == editor.text[1] || input == editor.text[2] ||
      input == editor.text[3] || input == editor.text[4];
  lv_keyboard_set_mode(editor.keyboard, numeric ? LV_KEYBOARD_MODE_USER_1 : LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_obj_set_height(editor.fields, lv_obj_get_height(editor.panel) * 56 / 100 - 60);
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(editor.keyboard, false);
  lv_keyboard_set_textarea(editor.keyboard, input);
  lv_obj_scroll_to_view_recursive(input, LV_ANIM_OFF);
}

inline lv_obj_t *editor_caption_button(View &view, lv_obj_t *parent, const char *title, int width, int height) {
  auto *button = lv_btn_create(parent);
  if (!button) return nullptr;
  lv_obj_set_size(button, width, height);
  lv_obj_set_style_bg_color(button, lv_color_hex(current_theme().surface_primary), LV_PART_MAIN);
  control_modal_apply_pressed_fill(button);
  auto *caption = label(view, button, width - 12);
  if (!caption) return nullptr;
  lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_label_set_long_mode(caption, LV_LABEL_LONG_CLIP);
  lv_label_set_text_static(caption, espcontrol_i18n(title));
  lv_obj_center(caption);
  return button;
}

inline lv_obj_t *editor_row(View &view, const char *caption) {
  auto *row = lv_obj_create(view.editor->fields);
  if (!row) return nullptr;
  lv_obj_remove_style_all(row);
  lv_obj_set_width(row, lv_pct(100));
  lv_obj_set_height(row, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(row, 4, LV_PART_MAIN);
  auto *text = label(view, row, lv_pct(100));
  if (!text) return nullptr;
  lv_label_set_text_static(text, espcontrol_i18n(caption));
  return row;
}

inline bool editor_field(View &view, EditField field, const char *caption, const char *hint, size_t limit) {
  auto &editor = *view.editor;
  auto *row = editor_row(view, caption);
  auto *input = row ? lv_textarea_create(row) : nullptr;
  if (!input) return false;
  const bool notes = field == EditField::NOTES;
  lv_obj_set_width(input, lv_pct(100));
  const bool date_field = field == EditField::FIRST_DATE || field == EditField::LAST_DATE;
  lv_obj_set_style_text_font(input, date_field ? view.font : view.secondary_font, LV_PART_MAIN);
  lv_textarea_set_one_line(input, !notes);
  lv_obj_set_height(input, notes ? 106 : 45);
  lv_textarea_set_max_length(input, limit);
  if (date_field) lv_textarea_set_accepted_chars(input, "0123456789-");
  if (field == EditField::FIRST_TIME || field == EditField::LAST_TIME) lv_textarea_set_accepted_chars(input, "0123456789:");
  if (hint) lv_textarea_set_placeholder_text(input, hint);
  lv_obj_add_event_cb(input, editor_keyboard, LV_EVENT_CLICKED, nullptr);
  editor.text[static_cast<size_t>(field)] = input;
  if (field == EditField::FIRST_TIME) editor.time_rows[0] = row;
  if (field == EditField::LAST_TIME) editor.time_rows[1] = row;
  return true;
}

inline void editor_paint_times(Editor &editor) {
  lv_obj_t *controls[] = {editor.text[1], editor.text[2], editor.text[3], editor.text[4]};
  const char *values[] = {editor.times.first_date, editor.times.first_time, editor.times.last_date, editor.times.last_time};
  for (size_t i = 0; i < std::size(controls); ++i) lv_textarea_set_text(controls[i], values[i]);
  if (editor.times.all_day) lv_obj_add_state(editor.all_day, LV_STATE_CHECKED);
  else lv_obj_clear_state(editor.all_day, LV_STATE_CHECKED);
  for (auto *row : editor.time_rows) lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(row, editor.times.all_day);
}

inline void close_editor(View &view, bool saved) {
  const bool reconcile = view.editor->reconcile;
  cancel_request(view);
  destroy_editor(view);
  if (saved) {
    view.selection.open = false;
    view.preview_state = PreviewState::NONE;
    return show_range(view);
  }
  if (reconcile) return show_range(view);
  read_next(view, true);
}

inline void queue_editor_save(lv_event_t *) {
  auto *view = active();
  if (!accepts_input(view) || !view->editor || !view->editor->ready) return;
  auto &editor = *view->editor;
  hide_editor_keyboard(editor);
  editor.queued = editor.action == Action::ADD ? WriteIntent::CREATE :
      editor.action == Action::EDIT ? WriteIntent::UPDATE : WriteIntent::DELETE;
  editor_ready(editor, false);
  editor_message(editor, "Saving");
}

inline void paint_editor_profiles(View &view) {
  auto &editor = *view.editor;
  if (!editor.profile_fields) return;
  const uint8_t source = editor.destination ? editor.destinations[lv_dropdown_get_selected(editor.destination)] : editor.source;
  lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(editor.profile_fields, !(view.profile_sources & (1u << source)));
  for (uint8_t index = 0; index < view.profiles.count; ++index)
    lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(editor.profile_checks[index],
        lv_obj_has_state(editor.default_profiles, LV_STATE_CHECKED));
}

inline bool build_editor_profiles(View &view) {
  auto &editor = *view.editor;
  const auto eligible = editor.destination ? view.create_sources : 1u << editor.source;
  if (!(view.profile_sources & eligible)) return true;
  editor.profile_fields = editor_row(view, "Profiles");
  if (!editor.profile_fields) return false;
  const auto checkbox = [&](const char *text) {
    auto *field = lv_checkbox_create(editor.profile_fields);
    if (!field) return field;
    lv_obj_set_height(field, 45);
    lv_checkbox_set_text_static(field, text);
    lv_obj_set_style_text_font(field, view.secondary_font, LV_PART_MAIN);
    lv_obj_add_event_cb(field, [](lv_event_t *) {
      auto *current = active();
      if (!accepts_input(current) || !current->editor || !current->editor->ready) return;
      current->editor->profiles_dirty = true;
      paint_editor_profiles(*current);
    }, LV_EVENT_VALUE_CHANGED, nullptr);
    return field;
  };
  editor.default_profiles = checkbox(espcontrol_i18n("Use default profiles"));
  if (!editor.default_profiles) return false;
  lv_obj_add_state(editor.default_profiles, LV_STATE_CHECKED);
  for (uint8_t index = 0; index < view.profiles.count; ++index) {
    editor.profile_checks[index] = checkbox(view.profiles.entries[index].name);
    if (!editor.profile_checks[index]) return false;
  }
  if (editor.destination) lv_obj_add_event_cb(editor.destination, [](lv_event_t *) {
    auto *current = active();
    if (accepts_input(current) && current->editor) paint_editor_profiles(*current);
  }, LV_EVENT_VALUE_CHANGED, nullptr);
  paint_editor_profiles(view);
  return true;
}

inline bool build_editor_form(View &view) {
  auto &editor = *view.editor;
  auto *row = editor_row(view, "Calendar");
  if (!row) return false;
  if (editor.action == Action::ADD) {
    editor.destination = lv_dropdown_create(row);
    if (!editor.destination) return false;
    lv_obj_set_width(editor.destination, lv_pct(100));
    lv_obj_set_height(editor.destination, 45);
    lv_obj_set_style_text_font(editor.destination, view.secondary_font, LV_PART_MAIN);
    std::string names;
    uint8_t count = 0;
    for (uint8_t source = 0; source < view.sources.size(); ++source) {
      if (!(view.create_sources & (1u << source))) continue;
      if (count) names += '\n';
      editor.destinations[count++] = source;
      names.append(view.sources[source]);
    }
    if (!count) return false;
    lv_dropdown_set_options(editor.destination, names.c_str());
  } else {
    auto *source = label(view, row, lv_pct(100));
    if (!source) return false;
    lv_label_set_text_static(source, view.sources[editor.source].data());
  }
  if (!editor_field(view, EditField::TITLE, "Title", nullptr, EDIT_TITLE_BYTES)) return false;
  editor.all_day = lv_checkbox_create(editor.fields);
  if (!editor.all_day) return false;
  lv_obj_set_height(editor.all_day, 45);
  lv_checkbox_set_text_static(editor.all_day, espcontrol_i18n("All day"));
  lv_obj_set_style_text_font(editor.all_day, view.secondary_font, LV_PART_MAIN);
  lv_obj_add_event_cb(editor.all_day, [](lv_event_t *) {
    auto *current = active();
    if (!accepts_input(current) || !current->editor) return;
    auto &edit = *current->editor;
    edit.times.all_day = lv_obj_has_state(edit.all_day, LV_STATE_CHECKED);
    for (auto *time : edit.time_rows) lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(time, edit.times.all_day);
  }, LV_EVENT_VALUE_CHANGED, nullptr);
  if (!editor_field(view, EditField::FIRST_DATE, "Start date", "YYYY-MM-DD", 10) ||
      !editor_field(view, EditField::FIRST_TIME, "Start time", "HH:MM", 5) ||
      !editor_field(view, EditField::LAST_DATE, "End date", "YYYY-MM-DD", 10) ||
      !editor_field(view, EditField::LAST_TIME, "End time", "HH:MM", 5) ||
      !build_editor_profiles(view) ||
      !editor_field(view, EditField::LOCATION, "Location", nullptr, EDIT_LOCATION_BYTES) ||
      !editor_field(view, EditField::NOTES, "Notes", nullptr, EDIT_NOTES_BYTES)) return false;
  if (editor.action == Action::ADD) {
    row = editor_row(view, "Repeat");
    editor.repeat = row ? lv_dropdown_create(row) : nullptr;
    if (!editor.repeat) return false;
    lv_obj_set_width(editor.repeat, lv_pct(100));
    lv_obj_set_height(editor.repeat, 45);
    lv_obj_set_style_text_font(editor.repeat, view.secondary_font, LV_PART_MAIN);
    std::string options;
    for (const char *title : {"Never", "Daily", "Weekly", "Monthly", "Yearly"}) {
      if (!options.empty()) options += '\n';
      options += espcontrol_i18n(title);
    }
    lv_dropdown_set_options(editor.repeat, options.c_str());
  }
  return true;
}

inline bool build_editor(View &view) {
  auto &editor = *view.editor;
  editor.panel = lv_obj_create(view.panel);
  if (!editor.panel) return false;
  lv_obj_remove_style_all(editor.panel);
  const auto panel_width = lv_obj_get_style_width(view.panel, LV_PART_MAIN) - 2 * view.panel_padding;
  const auto panel_height = lv_obj_get_style_height(view.panel, LV_PART_MAIN) - 2 * view.panel_padding;
  const int width = std::min<int>(640, panel_width);
  lv_obj_set_size(editor.panel, width, panel_height);
  lv_obj_center(editor.panel);
  control_modal_style_panel(editor.panel, 10);
  lv_obj_set_style_bg_color(editor.panel, lv_color_hex(theme_display_color(current_theme().surface_primary)), LV_PART_MAIN);
  auto *heading = label(view, editor.panel, width - 28);
  if (!heading) return false;
  lv_obj_set_pos(heading, 14, 12);
  lv_label_set_text_static(heading, espcontrol_i18n(editor.action == Action::ADD ? "Add event" :
      editor.action == Action::EDIT ? "Edit event" : "Delete event"));
  editor.fields = lv_obj_create(editor.panel);
  if (!editor.fields) return false;
  lv_obj_remove_style_all(editor.fields);
  lv_obj_set_pos(editor.fields, 14, 48);
  lv_obj_set_size(editor.fields, width - 28, panel_height - 118);
  lv_obj_set_flex_flow(editor.fields, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(editor.fields, 12, LV_PART_MAIN);
  lv_obj_set_scroll_dir(editor.fields, LV_DIR_VER);
  editor.status = label(view, editor.panel, width - 28);
  if (!editor.status) return false;
  lv_obj_set_pos(editor.status, 14, panel_height - 78);
  lv_obj_set_height(editor.status, 26);
  lv_label_set_long_mode(editor.status, LV_LABEL_LONG_CLIP);
  auto *cancel = editor_caption_button(view, editor.panel, "Cancel", (width - 36) / 2, 46);
  editor.save = editor_caption_button(view, editor.panel, editor.action == Action::DELETE ? "Delete" : "Save",
      (width - 36) / 2, 46);
  if (!cancel || !editor.save) return false;
  lv_obj_align(cancel, LV_ALIGN_BOTTOM_LEFT, 14, -4);
  lv_obj_align(editor.save, LV_ALIGN_BOTTOM_RIGHT, -14, -4);
  bind_navigation_button_action(cancel, [](lv_event_t *) {
    auto *current = active();
    if (!accepts_input(current) || !current->editor || current->editor->saved || current->editor->sent != WriteIntent::NONE ||
        current->editor->queued != WriteIntent::NONE) return;
    close_editor(*current, false);
  }, nullptr);
  bind_navigation_button_action(editor.save, queue_editor_save, nullptr);
  if (editor.action == Action::DELETE) {
    editor.summary = label(view, editor.fields, lv_pct(100));
    return editor.summary != nullptr;
  }
  return build_editor_form(view);
}

inline void open_editor(View &view, Action action) {
  if (view.editor || !view.time_valid || !ha_api_state_connected() ||
      view.write_connection != ha_read_coordinator().connection_generation()) return;
  const bool creating = action == Action::ADD;
  const uint8_t source = creating ? 0 : view.selection.event.source;
  if (creating ? !view.create_sources :
      !view.selection.open || !((action == Action::EDIT ? view.edit_sources : view.delete_sources) & (1u << source))) return;
  view.editor = allocate<Editor>();
  if (!view.editor) return;
  auto &editor = *view.editor;
  editor.action = action;
  editor.source = source;
  if (!build_editor(view)) return destroy_editor(view);
  lv_obj_move_foreground(editor.panel);
  if (view.preview_state == PreviewState::IN_FLIGHT) view.preview_state = PreviewState::PENDING;
  cancel_request(view);
  if (view.cache && !view.pager.active()) release_working_buffers(*view.cache);
  if (!creating) {
    editor.queued = WriteIntent::DETAIL;
    editor_ready(editor, false);
    editor_message(editor, "Loading");
    return;
  }
  Event initial;
  initial.all_day = true;
  initial.interval = {view.date.day, view.date.day + 1};
  load_draft_times(initial, editor.times);
  editor.times.all_day = false;
  editor_paint_times(editor);
  editor_ready(editor, true);
  editor_message(editor, "");
}

inline bool detail_editor(View &view, JsonObjectConst result) {
  auto &editor = *view.editor;
  if (!copy_edit_field(editor.ticket, sizeof(editor.ticket), result["ticket"].as<const char *>()) ||
      std::strlen(editor.ticket) != EDIT_TICKET_BYTES ||
      !result[editor.action == Action::EDIT ? "update" : "delete"].as<bool>()) return false;
  const auto event = result["event"].as<JsonObjectConst>();
  const auto *title = event["title"].as<const char *>();
  if (!copy_edit_field(editor.delete_title, sizeof(editor.delete_title), title)) return false;
  if (editor.action == Action::DELETE) {
    lv_label_set_text_static(editor.summary, editor.delete_title);
  } else {
    const auto *start = event["start"].as<const char *>();
    const auto *end = event["end"].as<const char *>();
    Event original;
    if (!start || !end || !parse_event_interval(start, end, original) || !load_draft_times(original, editor.times) ||
        !copy_edit_field(editor.location, sizeof(editor.location), event["location"].as<const char *>()) ||
        !copy_edit_field(editor.notes, sizeof(editor.notes), event["notes"].as<const char *>())) return false;
    editor_paint_times(editor);
    lv_textarea_set_text(editor.text[0], title);
    lv_textarea_set_text(editor.text[5], editor.location);
    lv_textarea_set_text(editor.text[6], editor.notes);
    if (editor.default_profiles) {
      const auto *raw_mask = event["profile_mask"].as<const char *>();
      uint32_t mask = 0;
      const std::string_view value = raw_mask ? raw_mask : "";
      if (value.size() == 2 && profile_hex(value, mask)) {
        lv_obj_clear_state(editor.default_profiles, LV_STATE_CHECKED);
        for (uint8_t index = 0; index < view.profiles.count; ++index)
          if (mask & (1u << index)) lv_obj_add_state(editor.profile_checks[index], LV_STATE_CHECKED);
        paint_editor_profiles(view);
      }
    }
  }
  editor_message(editor, event["occurrence"].as<bool>() ? "This occurrence" : "");
  return true;
}

inline void finish_write(View &view, WriteIntent intent, uint8_t source, JsonObjectConst result) {
  const bool version = result["protocol"].as<int>() == 1;
  const char *value = version ? result["status"].as<const char *>() : nullptr;
  const std::string_view status = value ? value : "";
  if (intent == WriteIntent::CAPABILITIES) {
    const uint8_t bit = 1u << source;
    view.write_checked |= bit;
    if (status == "ok") {
      if (result["create"].as<bool>()) view.create_sources |= bit;
      if (result["update"].as<bool>()) view.edit_sources |= bit;
      if (result["delete"].as<bool>()) view.delete_sources |= bit;
      if (!result["profile_overrides"].as<bool>()) view.profile_sources &= ~bit;
      if (view.profiles.count && result["profile_overrides"].as<bool>() && !(view.profile_sources & bit)) {
        view.profile_sources |= bit;
        view.profile_refresh_pending = true;
      }
    }
    return render(view);
  }
  if (!view.editor) return;
  auto &editor = *view.editor;
  editor.sent = WriteIntent::NONE;
  if (intent == WriteIntent::DETAIL) {
    const bool ready = status == "ok" && detail_editor(view, result);
    editor_ready(editor, ready);
    if (!ready) editor_message(editor, status == "conflict" ? "Event changed" : "Editing unavailable");
  } else if (status == "saved") {
    editor.saved = true;
    editor.saved_at = lv_tick_get();
    editor_message(editor, "Saved");
  } else if (status == "invalid") {
    editor_ready(editor, true);
    editor_message(editor, "Check event details");
  } else if (status == "read_only" || status == "unavailable") {
    editor_message(editor, "Editing unavailable");
  } else {
    editor.reconcile = true;
    editor_message(editor, status == "conflict" ? "Event changed" : "Check calendar to confirm");
  }
}

inline bool launch_write(View &view, WriteIntent intent, uint8_t source, esphome::api::HomeassistantActionRequest &request, uint32_t call) {
  const auto connection = view.write_connection;
  request.wants_response = true;
  view.timeout = lv_timer_create([](lv_timer_t *) {
    auto *current = active();
    if (!current) return;
    const auto probe = current->write_probe;
    cancel_request(*current);
    if (current->editor) finish_write(*current, current->editor->sent, current->editor->source, {});
    else if (probe < MAX_SOURCES) finish_write(*current, WriteIntent::CAPABILITIES, probe, {});
  }, 12000, nullptr);
  if (!view.timeout) return false;
  view.request = call;
  if (intent == WriteIntent::CAPABILITIES) view.write_probe = source;
  if (!ha_register_action_response_callback(call, [intent, source, call, connection](const esphome::api::ActionResponse &response) {
        auto *current = active();
        if (!current || current->request != call) return;
        clear_request(*current);
        const bool accepted = response.is_success() && ha_api_state_connected() &&
            connection == ha_read_coordinator().connection_generation();
        finish_write(*current, intent, source, accepted ? response.get_json()["response"].as<JsonObjectConst>() : JsonObjectConst{});
      }) || !ha_action_send(request)) {
    cancel_request(view);
    return false;
  }
  return true;
}

inline bool write_form(View &view, std::string &wire) {
  auto &editor = *view.editor;
  const auto text = [&](EditField field) { return lv_textarea_get_text(editor.text[static_cast<size_t>(field)]); };
  const char *title = text(EditField::TITLE), *location = text(EditField::LOCATION), *notes = text(EditField::NOTES);
  if (!title[0] || strnlen(title, EDIT_TITLE_BYTES + 1) > EDIT_TITLE_BYTES ||
      strnlen(location, EDIT_LOCATION_BYTES + 1) > EDIT_LOCATION_BYTES ||
      strnlen(notes, EDIT_NOTES_BYTES + 1) > EDIT_NOTES_BYTES ||
      !copy_edit_field(editor.times.first_date, sizeof(editor.times.first_date), text(EditField::FIRST_DATE)) ||
      !copy_edit_field(editor.times.last_date, sizeof(editor.times.last_date), text(EditField::LAST_DATE)) ||
      !copy_edit_field(editor.times.first_time, sizeof(editor.times.first_time), text(EditField::FIRST_TIME)) ||
      !copy_edit_field(editor.times.last_time, sizeof(editor.times.last_time), text(EditField::LAST_TIME))) return false;
  char start[24], end[24];
  if (!draft_wire_range(editor.times, start, end)) return false;
  JsonDocument fields;
  fields["title"] = title;
  fields["start"] = static_cast<const char *>(start);
  fields["end"] = static_cast<const char *>(end);
  if (std::strcmp(location, editor.location) != 0) fields["location"] = location;
  if (std::strcmp(notes, editor.notes) != 0) fields["notes"] = notes;
  if (editor.profiles_dirty && (view.profile_sources & (1u << editor.source))) {
    if (lv_obj_has_state(editor.default_profiles, LV_STATE_CHECKED)) {
      fields["profiles"] = nullptr;
    } else {
      auto selected = fields["profiles"].to<JsonArray>();
      for (uint8_t index = 0; index < view.profiles.count; ++index)
        if (lv_obj_has_state(editor.profile_checks[index], LV_STATE_CHECKED))
          selected.add(static_cast<const char *>(view.profiles.entries[index].name));
    }
  }
  if (editor.repeat) {
    static constexpr const char *choices[] = {"", "daily", "weekly", "monthly", "yearly"};
    const auto selected = lv_dropdown_get_selected(editor.repeat);
    if (selected && selected < std::size(choices)) fields["repeat"] = choices[selected];
  }
  return !fields.overflowed() && serializeJson(fields, wire) != 0 && wire.size() <= 2500;
}

inline bool send_write(View &view, WriteIntent intent, uint8_t source) {
  if (!ha_internal_heap_available("calendar editor")) return false;
  static uint32_t sequence = 0;
  const uint32_t call = 0x45000000u | (++sequence & 0x00ffffffu);
  constexpr const char *commands[] = {"", "capabilities", "detail", "create", "update", "delete"};
  constexpr size_t fields[] = {0, 2, 6, 4, 5, 4};
  const uint8_t kind = static_cast<uint8_t>(intent);
  esphome::api::HomeassistantActionRequest request;
  if (!ha_action_begin(request, "espcontrol_calendar.panel", false, fields[kind], call)) return false;
  ha_action_add_data(request, "command", commands[kind]);
  ha_action_add_data(request, "entity_id", view.sources[source].data());
  // The native action stores references to its fields until launch_write sends it.
  char start[24], end[24];
  std::string wire;
  if (intent == WriteIntent::DETAIL) {
    const auto &event = view.selection.event;
    if (event.all_day) {
      char first[11], last[11];
      if (!write_date({static_cast<int32_t>(event.interval.start)}, first) ||
          !write_date({static_cast<int32_t>(event.interval.end)}, last)) return false;
      std::memcpy(start, first, sizeof(first));
      std::memcpy(end, last, sizeof(last));
    } else if (!write_instant(event.interval.start, start) || !write_instant(event.interval.end, end)) return false;
    ha_action_add_data(request, "start", start);
    ha_action_add_data(request, "end", end);
    ha_action_add_data(request, "title", view.selection.title);
    if ((view.profile_sources & (1u << source)) && !add_profile_names(request, view.profiles, wire)) return false;
  } else if (intent != WriteIntent::CAPABILITIES) {
    auto &editor = *view.editor;
    if (intent != WriteIntent::DELETE) {
      if (!write_form(view, wire)) {
        editor_ready(editor, true);
        editor_message(editor, "Check event details");
        return true;
      }
      ha_action_add_data(request, "fields", wire.c_str());
    }
    if (intent != WriteIntent::CREATE) ha_action_add_data(request, "ticket", editor.ticket);
    for (size_t offset = 0; offset < EDIT_TICKET_BYTES; offset += 8)
      std::snprintf(editor.id + offset, 9, "%08x", static_cast<unsigned>(esphome::random_uint32()));
    ha_action_add_data(request, "request_id", editor.id);
  }
  if (view.editor) view.editor->sent = intent;
  return launch_write(view, intent, source, request, call);
}

inline void update_editor(View &view) {
  if (!view.write_sources || !accepts_input(&view)) return;
  if (view.editor && view.editor->saved && lv_tick_get() - view.editor->saved_at >= 800)
    return close_editor(view, true);
  const auto connection = ha_read_coordinator().connection_generation();
  const bool online = ha_api_state_connected();
  if (!online || view.write_connection != connection) {
    view.write_connection = connection;
    const bool had_controls = view.create_sources || view.edit_sources || view.delete_sources;
    view.write_checked = view.create_sources = view.edit_sources = view.delete_sources = 0;
    if (!view.editor) view.profile_sources = 0;
    view.profile_refresh_pending = false;
    if (view.editor && view.editor->sent != WriteIntent::NONE) {
      cancel_request(view);
      finish_write(view, view.editor->sent, view.editor->source, {});
    } else if (view.editor && view.editor->queued != WriteIntent::NONE) {
      auto &editor = *view.editor;
      editor_ready(editor, editor.queued != WriteIntent::DETAIL);
      editor.queued = WriteIntent::NONE;
      editor_message(editor, "Offline");
    }
    if (had_controls) render(view);
    if (!online) return;
  }
  if (view.request || view.timeout) return;
  if (view.editor) {
    auto &editor = *view.editor;
    if (editor.queued == WriteIntent::NONE) return;
    const auto intent = editor.queued;
    editor.queued = WriteIntent::NONE;
    if (editor.destination) editor.source = editor.destinations[lv_dropdown_get_selected(editor.destination)];
    if (!send_write(view, intent, editor.source)) {
      editor.sent = WriteIntent::NONE;
      editor_ready(editor, intent != WriteIntent::DETAIL);
      editor_message(editor, "Calendar unavailable");
    }
    return;
  }
  if (view.slices_remaining || view.preview_state == PreviewState::PENDING) return;
  for (uint8_t source = 0; source < view.sources.size(); ++source) {
    const uint8_t bit = 1u << source;
    if (!(view.write_sources & bit) || view.write_checked & bit) continue;
    if (!send_write(view, WriteIntent::CAPABILITIES, source)) view.write_checked |= bit;
    return;
  }
  if (view.profile_refresh_pending) {
    view.profile_refresh_pending = false;
    show_range(view);
  }
}

#else

inline void destroy_editor(View &) {}
inline void open_editor(View &, Action) {}
inline void update_editor(View &) {}
inline bool paint_write_controls(View &) { return false; }

#endif
}  // namespace espcontrol::family_calendar::ui
