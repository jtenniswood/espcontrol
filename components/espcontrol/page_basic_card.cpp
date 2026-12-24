#include "page_basic_card.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <limits>
#include <utility>

#include "bounded_sensor_text.h"
#include "bounded_percent_state.h"
#include "page_alarm_policy.h"
#include "button_grid_contract_generated.h"
#include "button_grid_subpage_parser.h"
#include "calendar_card_text.h"
#include "climate_state_logic.h"
#include "i18n_generated.h"
#include "media_display_text.h"
#include "media_playlist_match.h"
#include "page_fan_mode.h"
#include "page_media_group.h"
#include "page_image_tile_policy.h"
#include "page_modal_admission.h"
#include "page_power_readings.h"
#include "page_toggle_state.h"
#include "timer_state_policy.h"
#include "trigger_card_id.h"
#include "weather_condition.h"
#include "weather_reading_display.h"
#include "wifi_qr_codec.h"
#include "wind_direction.h"

namespace espcontrol::pages {
namespace {
// Records are copied into the prepared card arena and read without allocations.
// Rule operands follow the header. Read via memcpy because the arena packs text.
struct PreparedSensorColorRule {
  uint32_t color;
  float value, upper;
  uint16_t state_size;
  SensorColorCondition condition;
};
std::string_view trim(std::string_view text) {
  while(!text.empty()&&std::isspace(static_cast<unsigned char>(text.front())))text.remove_prefix(1);
  while(!text.empty()&&std::isspace(static_cast<unsigned char>(text.back())))text.remove_suffix(1);
  return text;
}
bool equal_state(std::string_view text,std::string_view expected) {
  text=trim(text.substr(0,HA_SHORT_STATE_MAX_LEN));
  if(text.size()!=expected.size())return false;
  for(size_t i=0;i<text.size();++i)if(std::tolower(static_cast<unsigned char>(text[i]))!=expected[i])return false;
  return true;
}
bool on(std::string_view text) {
  return page_toggle_on(text);
}
bool available(const PageEntityValue &value) {
  return value.status==PageEntityStatus::AVAILABLE && !equal_state(value.value,"unknown") &&
         !equal_state(value.value,"unavailable");
}
PageEntityValue find(PageEntityStateRuntime &state,ConfigurationHandle handle,
                     std::string_view entity,std::string_view attribute={}) {
  return state.read_attribute(handle, entity, attribute);
}
}
void format_cover_sublabel(char* text, size_t capacity, unsigned percent, bool tilt, PageCardTranslate translate) {
  const char* key = tilt ? "Tilt" : "Open";
  const char* caption = translate ? translate(key) : nullptr;
  if (!caption || std::strcmp(caption, key) == 0) caption = tilt ? "tilt" : "open";
  std::snprintf(text, capacity, "%u%% %s", percent, caption);
}

bool basic_card_is_forecast(const PageStore &store,CardId id) {
  const auto* card = store.card(id);
  if (!card) return false;
  return card_runtime_weather_forecast_supported() && admission::daily_forecast(store.field(*card, CardField::TYPE),
      store.field(*card, CardField::PRECISION), store.field(*card, CardField::OPTIONS));
}
bool prepare_basic_card(const PageStore& store, CardId id, BasicCardDefinition& out,
                        BasicCardTextSink* strings, PageLocalRelayRuntime* relay) {
  out={};const auto *card=store.card(id);if(card==nullptr)return false;
  out.entity=store.field(*card,CardField::ENTITY);out.sensor=store.field(*card,CardField::SENSOR);
  out.label=store.field(*card,CardField::LABEL);out.unit=trim(store.field(*card,CardField::UNIT));
  out.icon=store.field(*card,CardField::ICON);out.icon_on=store.field(*card,CardField::ICON_ON);
  const auto stored_type = store.field(*card, CardField::TYPE);
  const auto precision = store.field(*card, CardField::PRECISION);
  const std::string options(store.field(*card, CardField::OPTIONS));
  const auto preview_type = subpage_card_preview_type(stored_type, out.entity, out.sensor, options);
  const auto type = preview_type.empty() ? stored_type : preview_type;
  if (!preview_type.empty()) out.folder_mode = BasicFolderMode::PREVIEW;
  auto supporting = additional_card_supporting_information(type, out.sensor, precision, options);
  if (supporting == "off") {
    supporting = "hide";
  } else if (supporting.empty()) {
    supporting = type == "screen_lock" && cfg_option_enabled(options, "show_status") ? "status"
                 : type == "media" && out.sensor != "control_modal" ? ""
                 : card_supporting_information(type, options);
  }
  out.supporting_information =
      supporting == "brightness" ? BasicSupportingInformation::BRIGHTNESS
      : supporting == "temperature" ? BasicSupportingInformation::TEMPERATURE
      : supporting == "speed" ? BasicSupportingInformation::SPEED
      : supporting == "preset" ? BasicSupportingInformation::PRESET
      : supporting == "status" ? BasicSupportingInformation::STATUS
      : supporting == "state" ? BasicSupportingInformation::STATE
      : supporting == "reading" ? BasicSupportingInformation::READING
      : supporting == "group" ? BasicSupportingInformation::GROUP
      : supporting == "position" ? BasicSupportingInformation::POSITION
      : supporting == "tilt" ? BasicSupportingInformation::TILT
      : supporting == "battery" ? BasicSupportingInformation::BATTERY
      : supporting == "age" ? BasicSupportingInformation::AGE
      : supporting == "source" ? BasicSupportingInformation::MEDIA_SOURCE
      : supporting == "player" ? BasicSupportingInformation::MEDIA_PLAYER
      : supporting == "media_type" ? BasicSupportingInformation::MEDIA_TYPE
      : supporting == "power" ? BasicSupportingInformation::POWER
      : supporting == "finishes_at" ? BasicSupportingInformation::FINISHES_AT
      : supporting == "track_title" ? BasicSupportingInformation::TRACK_TITLE
      : supporting == "apparent_temperature" ? BasicSupportingInformation::APPARENT_TEMPERATURE
      : supporting == "humidity" ? BasicSupportingInformation::HUMIDITY
      : supporting == "image_age" ? BasicSupportingInformation::IMAGE_AGE
      : supporting == "hide" ? BasicSupportingInformation::HIDE
      : BasicSupportingInformation::OFF;
  std::optional<uint32_t> sensor_color_fallback;
  const auto copy=[strings](const std::string &value,std::string_view &stored) {
    if(value.empty()){stored={};return true;}
    return strings&&strings->copy(value,stored);
  };
  const auto set_light_icons = [&out]() {
    if (out.icon.empty() || out.icon == "Auto") out.icon = "Lightbulb Off";
    if (out.icon_on.empty() || out.icon_on == "Auto") out.icon_on = "Lightbulb";
  };
  const auto prepare_color_rules = [&](const SensorColorRules &rules) {
    if (rules.rules.empty()) return true;
    sensor_color_fallback = rules.fallback;
    auto &source = out.kind == BasicCardKind::DURATION ? out.text_input : out.time_unit;
    if (!strings || !strings->copy_metadata(rules.entity, source)) return false;
    std::string packed;
    for (const auto &rule : rules.rules) {
      PreparedSensorColorRule record{};
      record.color = rule.color;
      record.value = rule.value;
      record.upper = rule.upper;
      record.state_size = static_cast<uint16_t>(rule.state.size());
      record.condition = rule.condition;
      packed.append(reinterpret_cast<const char *>(&record), sizeof(record));
      packed.append(rule.state);
    }
    return strings->copy_metadata(packed, out.color_rules);
  };
  if (const auto slider = PagePercentSliderRuntime::classify(store, id);
      slider != PagePercentSliderKind::NONE) {
    out.kind = BasicCardKind::PERCENT_SLIDER;
    out.percent_slider = slider;
    if (slider == PagePercentSliderKind::LIGHT) set_light_icons();
    out.unit = {};
    out.sensor = {};
    if (type == "cover") {
      out.hide_sublabel = cfg_option_value(options, "label_display") == "off";
      if (out.icon.empty() || out.icon == "Auto") out.icon = "Blinds";
    }
    if (out.icon_on.empty() || out.icon_on == "Auto")
      out.icon_on = type == "cover" ? "Blinds Open" : out.icon;
  } else if (PageNumberSliderRuntime::supported(store, id)) {
    out.kind = BasicCardKind::NUMBER_SLIDER;
    out.unit = {};
    out.sensor = {};
    if (type == "cover" && (out.icon.empty() || out.icon == "Auto")) out.icon = "Blinds";
    out.icon_on = out.icon;
  } else if (type == "light_temperature") {
    out.kind = BasicCardKind::LIGHT_TEMPERATURE;
    out.default_label = "Light";
    out.unit = {};
    out.sensor = {};
    if (out.icon.empty() || out.icon == "Auto") {
      out.icon = "Lightbulb Off";
      out.icon_on = "Lightbulb";
    } else {
      out.icon_on = out.icon;
    }
  } else if (type == "wifi_qr" || type == "wifi_qr_card") {
    out.kind = BasicCardKind::WIFI_QR;
    out.qr_tile = type == "wifi_qr_card";
    out.unit = out.sensor = {};
    out.push_feedback = true;
    if (out.label.empty() || out.label == "Connect") {
      out.label = {};
      out.default_label = "label_connect";
      out.default_label_is_key = true;
    }
    if (out.icon.empty() || out.icon == "Auto") out.icon = "Wifi";
    out.icon_on = out.icon;
    std::string payload, ssid;
    if (wifi_qr_build_payload(cfg_option_value(options, "ssid64"), cfg_option_value(options, "security"),
                              cfg_option_value(options, "pass64"),
                              cfg_option_token_present(options, "hidden"), &payload, &ssid) &&
        !copy(payload, out.time_unit))
      return false;
  } else if (type == "screen_lock") {
    out.kind = BasicCardKind::SCREEN_LOCK;
    out.entity = out.sensor = out.label = out.unit = {};
    out.icon = "Lock Open";
    out.icon_on = "Lock";
    out.default_label = "Screen Unlocked";
    out.active_color = out.push_feedback = true;
    out.screensaver_on_lock = cfg_option_enabled(options, "screensaver_on_lock");
  } else if (type == "image") {
    out.kind = BasicCardKind::IMAGE;
    out.unit = {};
    out.sensor = {};
    out.image = {};
    out.image.refresh =
        static_cast<uint8_t>(camera::refresh_mode(cfg_option_value(options, "image_modal_refresh_mode")));
    out.image.interval_seconds =
        camera::refresh_interval_ms(cfg_option_value(options, "image_modal_refresh_interval")) / 1000;
    out.image.fit = normalize_image_modal_mode(cfg_option_value(options, IMAGE_MODAL_MODE_OPTION)) == "fit";
    out.image.label = cfg_option_token_present(options, IMAGE_LABEL_OPTION);
    out.image.icon = cfg_option_token_present(options, IMAGE_ICON_OPTION);
    const auto trigger = cfg_option_value(options, "image_modal_refresh_trigger");
    if (out.image.refresh == static_cast<uint8_t>(camera::RefreshMode::ACTIVITY) &&
        camera::valid_trigger(trigger)) {
      if (!copy(trigger, out.time_unit)) return false;
    } else
      out.time_unit = {};
    if (out.icon.empty() || out.icon == "Auto") out.icon = "Camera";
    out.icon_on = out.icon;
  } else if (type == "timer") {
    out.kind = BasicCardKind::TIMER;
    out.unit = {};
    out.sensor = {};
    out.active_color = true;
    out.icon = out.icon_on = "";
    out.default_label = "Timer";
  } else if (type == "internal" || type == "gpio_relay") {
    out.kind = BasicCardKind::LOCAL_RELAY;
    out.unit = {};
    out.sensor = {};
    out.push_feedback = card_runtime_internal_push_mode(std::string(store.field(*card, CardField::SENSOR)));
    out.active_color = !out.push_feedback;
    out.default_label = "Relay";
    if (out.icon.empty() || out.icon == "Auto")
      out.icon = out.push_feedback ? "Gesture Tap" : (type == "gpio_relay" ? "Lightbulb Outline" : "Power Plug");
    if (out.icon_on.empty() || out.icon_on == "Auto" || out.push_feedback) out.icon_on = out.icon;
    // GPIO settings can rename a control while the prepared cards stay active.
    if (type == "internal" && out.label.empty() && !out.entity.empty()) {
      const auto registered = relay ? relay->registered_label(out.entity) : std::string_view{};
      if (!registered.empty()) {
        if (!strings || !strings->copy(registered, out.label)) return false;
      } else if (!copy(sentence_cap_text(std::string(out.entity)), out.label))
        return false;
    }
  } else if (type == "option_select" ||
             (type == "action" && action_card_option_select_action(std::string(out.sensor)))) {
    out.kind = BasicCardKind::OPTION_SELECT;
    out.push_feedback = true;
    out.sensor = {};
    out.unit = {};
    out.default_label = "Option";
    if (out.icon.empty() || out.icon == "Auto") out.icon = "Check";
    out.icon_on = out.icon;
  } else if (type.empty() || type == "light_switch") {
    if (out.entity.substr(0, 6) == "light.") set_light_icons();
    out.text_overlay=!out.sensor.empty()&&precision=="text";
    out.kind=out.entity.empty()?BasicCardKind::EMPTY:BasicCardKind::TOGGLE;
  } else if (type == "sensor") {
    if (out.sensor == "local") {
      out.kind = out.entity.empty()    ? BasicCardKind::EMPTY
                 : precision == "text" ? BasicCardKind::LOCAL_TEXT
                                       : BasicCardKind::LOCAL_NUMBER;
      if (out.kind == BasicCardKind::LOCAL_TEXT) {
        out.label = {};
        out.unit = {};
      }
    } else {
      out.kind = out.sensor.empty()    ? BasicCardKind::EMPTY
                 : precision == "icon" ? BasicCardKind::ICON
                 : precision == "text" ? BasicCardKind::TEXT
                 : precision == "time" ? BasicCardKind::DURATION
                                       : BasicCardKind::NUMBER;
      out.active_color = out.kind != BasicCardKind::DURATION && cfg_option_enabled(options, "active_color");
      if (out.kind != BasicCardKind::EMPTY) {
        const auto rules = sensor_color_rules(options);
        if (!rules.rules.empty()) {
          out.active_color = false;
          if (!prepare_color_rules(rules)) return false;
        }
      }
    }
  } else if (type == "door_window" || type == "presence") {
    out.kind=out.sensor.empty()?BasicCardKind::EMPTY:BasicCardKind::STATUS;
    out.presence=type=="presence";out.active_color=cfg_option_enabled(options,"active_color");
    out.show_status=cfg_option_enabled(options,"show_status");
    const bool window=normalize_door_window_subtype(std::string(precision))=="window";
    if(out.kind==BasicCardKind::STATUS) {
      out.default_label=out.presence?"Presence":window?"Window":"Door";
      if(out.icon.empty()||out.icon=="Auto")out.icon=out.presence?"Motion Sensor Off":window?"Window Closed":"Door";
      if(out.icon_on.empty()||out.icon_on=="Auto")out.icon_on=out.presence?"Motion Sensor":window?"Window Open":"Door Open";
    }
  } else if (type == "action" || type == "local" || type == "push" || type == "webhook" ||
             type == "screensaver") {
    ParsedCfg config;config.type=type;config.entity=out.entity;config.sensor=out.sensor;config.options=options;
    if (action_card_option_select(config)) return false;
    out.kind=BasicCardKind::ACTION;
    const bool local=type=="local"||action_card_local_action(config);
    out.ha_input = !local && type != "webhook" && type != "screensaver";
    const bool trigger = uses_trigger_card_visuals(type, out.entity);
    out.push_feedback=type=="action"||local||type=="screensaver"||
      (trigger&&(out.icon.empty()||out.icon=="Auto"));
    if(type=="action"||local) {
      if(out.icon.empty()||out.icon=="Auto")out.icon=local?"Gesture Tap":"Flash";
      if(out.label.empty()) {
        if(out.entity.empty()) {
          out.default_label=local?"label_local_action":"Action";
          out.default_label_is_key=local;
        }
        else if(local) {if(!copy(sentence_cap_text(std::string(out.entity)),out.label))return false;}
        else out.label=out.entity;
      }
    } else if(type=="screensaver") {
      out.label={};out.default_label="Screensaver";out.icon="Monitor";
    } else if(trigger) {
      if(out.label.empty())out.default_label="Push";
      if(out.icon.empty()||out.icon=="Auto")out.icon="Gesture Tap";
    }
    const auto state=action_card_state_entity(config);
    out.active_color=!state.empty();
    // The Show State channel is first when present. A separate colour source
    // is looked up by entity so it cannot replace the displayed state.
    auto colors = action_card_color_rules(config, state);
    if (colors.entity == state) colors.entity.clear();
    if (!prepare_color_rules(colors)) return false;
    out.sensor={};
    if(action_card_state_display_enabled(config)) {
      const auto format=action_card_state_precision(config);
      out.action_display=format=="icon"?BasicActionDisplay::ICON:format=="text"?BasicActionDisplay::TEXT:BasicActionDisplay::NUMBER;
      out.precision=static_cast<uint8_t>(parse_precision(format));
      const auto unit=trim_display_unit(action_card_state_unit(config));
      if(unit.empty())out.unit={};
      else if(!strings||!strings->copy_unit(unit,out.unit))return false;
    }
  } else if (type == "media") {
    const auto mode=card_runtime_media_mode(std::string(out.sensor));
    if (mode != "play_pause" && mode != "previous" && mode != "next" && mode != "playlist" &&
        mode != "position" && mode != "now_playing" && mode != "cover_art" && mode != "volume" &&
        mode != "control_modal" && mode != "speaker_group")
      return false;
    const bool control = mode == "volume" || mode == "control_modal" || mode == "speaker_group";
    const bool cover = mode == "cover_art" ||
                       (mode == "now_playing" && cfg_option_token_present(options, MEDIA_COVER_ART_OPTION));
    out.kind = control                 ? BasicCardKind::MEDIA_CONTROL
               : cover                 ? BasicCardKind::MEDIA_COVER_ART
               : mode == "now_playing" ? BasicCardKind::MEDIA_NOW_PLAYING
               : mode == "position"    ? BasicCardKind::MEDIA_POSITION
                                       : BasicCardKind::MEDIA_ACTION;
    out.push_feedback = cover                   ? false
                        : mode == "now_playing" ? precision == "play_pause"
                                                : mode != "position";
    out.unit = {};
    out.media.kind = mode == "volume"          ? MediaActionKind::VOLUME
                     : mode == "control_modal" ? MediaActionKind::CONTROL_MODAL
                     : mode == "speaker_group" ? MediaActionKind::SPEAKER_GROUP
                     : cover                   ? MediaActionKind::COVER_ART
                     : mode == "previous"      ? MediaActionKind::PREVIOUS
                     : mode == "next"          ? MediaActionKind::NEXT
                     : mode == "playlist"      ? MediaActionKind::PLAYLIST
                     : mode == "position"      ? MediaActionKind::POSITION
                     : mode == "now_playing"   ? MediaActionKind::NOW_PLAYING
                                               : MediaActionKind::PLAY_PAUSE;
    out.media.show_state=(mode=="play_pause"||mode=="position")&&precision=="state";
    out.media.track_details = cover && cfg_option_token_present(options, MEDIA_COVER_ART_DETAILS_OPTION);
    out.media.progress = !cover && mode == "now_playing" && precision == "progress";
    out.media.play_pause_background = !cover && mode == "now_playing" && precision == "play_pause";
    out.active_color = mode == "control_modal" || mode == "speaker_group" || mode == "play_pause" ||
                       mode == "playlist" || out.media.play_pause_background;
    out.default_label=mode=="previous"?"Previous":mode=="next"?"Next":mode=="playlist"?"Playlist":mode=="position"?"Position":"Play/Pause";
    if (cover) out.icon = "Music";
    if (out.icon.empty() || out.icon == "Auto")
      out.icon = mode == "previous"        ? "Skip Previous"
                 : mode == "next"          ? "Skip Next"
                 : mode == "playlist"      ? "Music"
                 : mode == "speaker_group" ? "Speaker Multiple"
                                           : "Play Pause";
    if (control) {
      out.push_feedback = true;
      out.media.show_state =
          mode == "control_modal" && cfg_option_value(options, LABEL_DISPLAY_OPTION) != "label";
      out.media.volume_number =
          mode == "volume" ||
          (mode == "control_modal" && cfg_option_value(options, NUMBER_DISPLAY_OPTION) == "volume");
      out.media.volume_max = static_cast<uint8_t>(
          normalize_media_volume_max_percent(cfg_option_value(options, VOLUME_MAX_OPTION)));
      out.default_label = mode == "volume"          ? "Volume"
                          : mode == "speaker_group" ? "Speaker Group"
                                                    : "Media Control";
    }
    // Existing media action buttons keep one configured icon in both states.
    out.icon_on=out.icon;
    if(mode=="playlist") {
      if(!copy(cfg_option_value(options,MEDIA_PLAYLIST_CONTENT_ID_OPTION),out.media.playlist_id))return false;
      auto content_type=cfg_option_value(options,MEDIA_PLAYLIST_CONTENT_TYPE_OPTION);
      if(content_type.empty())out.media.playlist_type="playlist";
      else if(!copy(content_type,out.media.playlist_type))return false;
      if (supporting == "player" && !copy(cfg_option_value(options, MEDIA_PLAYLIST_PLAYER_LABEL_OPTION), out.time_unit))
        return false;
      if (supporting == "source" && !copy(cfg_option_value(options, MEDIA_PLAYLIST_PLAYER_SOURCE_OPTION), out.time_unit))
        return false;
    }
  } else if (type == "power") {
    out.kind = BasicCardKind::POWER;
    out.push_feedback = true;
    out.default_label = "Power Dashboard";
    if (out.label == out.default_label) out.label = {};
    out.unit = "W";
    ParsedCfg saved;
    saved.options = options;
    const auto config = power::decode_config_v1(saved);
    const auto summary = power::summary_index(config.summary);
    const auto color = config.palette.colors[summary];
    out.power = {config.installed_components, summary, config.invert_grid, config.invert_battery, false,
                 color != power::NEUTRAL, uint8_t(color >> 16), uint8_t(color >> 8), uint8_t(color)};
    // Reuse the numeric card's unused text mapping slots. The page arena
    // owns the decoded strings, so live updates never parse options.
    if (!copy(config.solar_entity, out.text_input) || !copy(config.grid_entity, out.text_output) ||
        !copy(config.battery_entity, out.text_input_2) ||
        !copy(config.battery_soc_entity, out.text_output_2) || !copy(config.energy_entity, out.sensor)) return false;
  } else if (type == "flights") {
    out.kind = BasicCardKind::FLIGHTS;
    out.unit = {};
    out.sensor = {};
    const auto area = cfg_option_value(options, "area");
    const char *title_key = area == "entered" ? "flights_entered_area"
                            : area == "exited" ? "flights_exited_area" : "flights_current_in_area";
    const bool sensor_title = out.label.empty() && cfg_option_value(options, "title_source") == "sensor";
    if (sensor_title) {
      out.default_label = "Flights";
    } else if (out.label.empty() || out.label == espcontrol_i18n_key_en(title_key)) {
      out.label = {};
      out.default_label = title_key;
      out.default_label_is_key = true;
    }
    if (out.icon.empty() || out.icon == "Auto" || cfg_option_value(options, "icon_source") != "custom")
      out.icon = area == "entered" ? "Connecting Airports"
                 : area == "exited" ? "Airplane Mode Inactive" : "Travel";
    out.icon_on = out.icon;
  } else if (type == "weather" || type == "weather_forecast") {
    out.label = {};
    out.icon = out.icon_on = "Weather Cloudy";
    if (card_runtime_weather_forecast_supported() && admission::daily_forecast(type, precision, options)) {
      out.kind = BasicCardKind::FORECAST;
      out.forecast_view = precision == "rainfall" ? weather::View::RAINFALL
                         : precision == "today" ? weather::View::TODAY
                         : precision == "tomorrow" || type == "weather_forecast" ? weather::View::TOMORROW
                         : weather::View::DAILY;
    } else {
      out.kind = BasicCardKind::WEATHER;
      out.weather = {BasicWeatherMode::CURRENT, false};
      if (precision == "wind") {
        out.weather = {BasicWeatherMode::WIND, cfg_option_value(options, "wind_source") != "sensors",
                       cfg_option_value(options, "wind_arrow") == "towards"};
        out.icon = out.icon_on = "Weather Windy";
      } else if (precision == "rainfall") {
        out.weather.mode = BasicWeatherMode::RAINFALL;
        out.icon = out.icon_on = "Weather Rainy";
      } else if (precision == "pressure") {
        out.weather = {BasicWeatherMode::PRESSURE, cfg_option_value(options, "pressure_source") == "forecast"};
        out.icon = out.icon_on = "Gauge";
      } else if (precision == "humidity") {
        out.weather = {BasicWeatherMode::HUMIDITY, cfg_option_value(options, "humidity_source") == "forecast"};
        out.icon = out.icon_on = "Water Percent";
      } else if (precision == "visibility") {
        out.weather = {BasicWeatherMode::VISIBILITY, true};
        out.icon = out.icon_on = "Weather Hazy";
      } else if (precision == "temperature") {
        out.weather = {BasicWeatherMode::TEMPERATURE, cfg_option_value(options, "temperature_source") == "forecast"};
        out.icon = out.icon_on = "Thermometer";
      }
    }
  } else if (type == "alarm" || type == "alarm_action") {
    out.kind = BasicCardKind::ALARM;
    const bool panel = type == "alarm";
    const std::string inherited(PageAlarmStateRuntime::effective_options(store, id));
    auto mode = alarm::action(out.sensor);
    if (!panel && mode == alarm::Action::NONE) mode = alarm::Action::AWAY;
    out.alarm = {
        panel ? alarm::Action::NONE : mode,
        panel,
        panel && normalize_alarm_icon_display(cfg_option_value(inherited, "icon_display")) == "status",
        panel && normalize_alarm_label_display(cfg_option_value(inherited, "label_display")) == "status",
        cfg_option_value(inherited, "pin_arm") != "0",
        cfg_option_value(inherited, "pin_disarm") != "0",
        panel && cfg_option_value(inherited, "card_off_color").empty()};
    out.entity = PageAlarmStateRuntime::effective_entity(store, id);
    out.default_label = panel ? "Alarm" : alarm_card_action_label(mode);
    if (out.icon.empty() || out.icon == "Auto")
      out.icon = panel ? "Security" : alarm_card_glyph_name(alarm_card_glyph(alarm::achieved(mode), {}));
    out.icon_on = out.icon;
    out.unit = {};
    out.sensor = {};
    out.active_color = true;
  } else if (type == "clock" || type == "timezone") {
    out.kind = BasicCardKind::CLOCK;
    out.clock = {type == "timezone", cfg_option_token_present(options, "large_numbers"),
                 cfg_option_token_present(options, "center_clock")};
    out.sensor = {};
    out.unit = {};
    out.icon = out.icon_on = "";
    if (!out.clock.show_label) out.label = {};
  } else if (type == "calendar") {
    out.kind = BasicCardKind::CALENDAR;
    out.calendar_time = precision == "datetime";
    out.sensor = {};
    out.label = {};
    out.unit = {};
    out.icon = out.icon_on = "";
    out.default_label = "Date";
  } else if (type == "vacuum" || type == "lawn_mower") {
    const bool mower = type == "lawn_mower";
    out.kind = BasicCardKind::CLEANING;
    if (out.supporting_information == BasicSupportingInformation::BATTERY &&
        !copy(robot_battery_entity(options), out.time_unit)) return false;
    out.cleaning = {cleaning::mode(out.sensor, mower), mower, cleaning::automatic_icon(out.icon, mower)};
    out.default_label = cleaning::default_label(out.cleaning);
    if (out.icon.empty() || out.icon == "Auto") out.icon = cleaning::default_icon(out.cleaning);
    out.icon_on = out.icon;
    out.sensor = out.cleaning.mode == cleaning::Mode::CLEAN_AREA ? store.field(*card, CardField::UNIT)
                                                                 : std::string_view{};
    out.unit = {};
    out.push_feedback = out.cleaning.mode != cleaning::Mode::STATUS;
    out.active_color = !mower && out.cleaning.mode == cleaning::Mode::START_STOP;
  } else if (type == "garage" || type == "gate" || type == "lock") {
    const std::string mode(out.sensor);
    const bool lock = type == "lock", gate = type == "gate";
    const bool command = lock   ? card_runtime_lock_command_mode(mode)
                         : gate ? card_runtime_gate_command_mode(mode)
                                : card_runtime_garage_command_mode(mode);
    const auto label_display = cfg_option_value(options, "label_display");
    const bool status = !lock && (gate ? normalize_gate_label_display(label_display)
                                       : normalize_garage_label_display(label_display)) == "status";
    out.kind = BasicCardKind::ACCESS;
    out.access = {lock   ? BasicAccessKind::LOCK
                  : gate ? BasicAccessKind::GATE
                         : BasicAccessKind::GARAGE,
                  command, status};
    out.unit = {};
    out.push_feedback = command;
    out.active_color = !command || status;
    out.default_label = command ? (out.sensor == "open"     ? "Open"
                                   : out.sensor == "close"  ? "Close"
                                   : out.sensor == "stop"   ? "Stop"
                                   : out.sensor == "unlock" ? "Unlock"
                                                            : "Lock")
                        : lock  ? "Lock"
                        : gate  ? "Gate"
                                : "Garage Door";
    if (out.icon.empty() || out.icon == "Auto") out.icon = lock ? "Lock" : gate ? "Gate" : "Garage";
    if (out.icon_on.empty() || out.icon_on == "Auto")
      out.icon_on = lock ? "Lock Open" : gate ? "Gate Open" : "Garage Open";
    if (command && !status) {
      const auto configured = store.field(*card, CardField::ICON);
      if (configured.empty() || configured == "Auto")
        out.icon = out.sensor == "open" || out.sensor == "unlock" ? (lock   ? "Lock Open"
                                                                     : gate ? "Gate Open"
                                                                            : "Garage Open")
                   : out.sensor == "stop"                         ? "Stop"
                                                                  : out.icon;
      out.icon_on = out.icon;
    }
  } else if (type == "light_control") {
    out.unit={};out.kind=BasicCardKind::LIGHT;out.active_color=true;out.push_feedback=true;out.default_label="Light";
    set_light_icons();
  } else if (type == "cover") {
    if (out.sensor == "toggle") {
      out.kind = BasicCardKind::COVER_TOGGLE;
      out.unit = {};
      out.active_color = true;
      out.default_label = "Cover";
      if (out.icon.empty() || out.icon == "Auto") out.icon = "Blinds";
      if (out.icon_on.empty() || out.icon_on == "Auto") out.icon_on = "Blinds Open";
    } else if (out.sensor == "open" || out.sensor == "close" || out.sensor == "stop" ||
               out.sensor == "set_position") {
      out.kind = BasicCardKind::COVER_COMMAND;
      out.unit = {};
      out.push_feedback = true;
      out.default_label = "Cover";
      if (out.icon.empty() || out.icon == "Auto") out.icon = "Blinds";
      out.icon_on = out.icon;
    } else {
      if (espcontrol::card_runtime::resolve_card_driver(espcontrol::card_runtime::CardTypeId::COVER,
                                                        std::string(out.sensor)) !=
          espcontrol::card_runtime::CardDriverId::COVER_MODAL)
        return false;
      out.unit = {};
      out.kind = BasicCardKind::COVER;
      const auto detail = cfg_option_value(options, LABEL_DISPLAY_OPTION);
      out.hide_sublabel = detail == "off";
      if (detail == "tilt") out.supporting_information = BasicSupportingInformation::TILT;
      if (detail == "status") out.supporting_information = BasicSupportingInformation::STATUS;
      out.push_feedback = true;
      out.default_label = "Cover";
      if (out.icon.empty() || out.icon == "Auto") out.icon = "Blinds";
      if (out.icon_on.empty() || out.icon_on == "Auto") out.icon_on = "Blinds Open";
    }
  } else if (type == "fan_switch" || type == "fan_oscillate") {
    const bool power = type == "fan_switch";
    out.kind = power ? BasicCardKind::FAN_SWITCH : BasicCardKind::FAN_OSCILLATE;
    out.active_color = true;
    out.push_feedback = !power;
    out.unit = {};
    out.default_label = power ? "Fan" : "Oscillation";
    if (out.icon.empty() || out.icon == "Auto") out.icon = fan_card_default_icon_name(std::string(type));
    if (!power)
      out.icon_on = out.icon;
    else if (out.icon_on.empty() || out.icon_on == "Auto")
      out.icon_on = "Fan";
  } else if (type == "fan_direction" || type == "fan_preset") {
    out.kind = type == "fan_direction" ? BasicCardKind::FAN_DIRECTION : BasicCardKind::FAN_PRESET;
    out.active_color = out.push_feedback = true;
    if (type == "fan_direction" && out.supporting_information == BasicSupportingInformation::OFF) out.label = {};
    out.unit = {};
    out.default_label = type == "fan_direction" ? "Direction" : "Preset";
    if (out.icon.empty() || out.icon == "Auto") out.icon = fan_card_default_icon_name(std::string(type));
    out.icon_on = out.icon;
  } else if (type == "fan_control") {
    out.kind = BasicCardKind::FAN_CONTROL;
    out.active_color = out.push_feedback = true;
    out.unit = {};
    out.default_label = "Fan";
    if (out.icon.empty() || out.icon == "Auto") out.icon = "Fan";
    if (out.icon_on.empty() || out.icon_on == "Auto") out.icon_on = out.icon;
  } else if (type == "climate" || type == "climate_control") {
    out.kind=BasicCardKind::CLIMATE;out.active_color=true;
    const auto label_option = cfg_option_value(options, "label_display");
    const auto label = !preview_type.empty() && label_option.empty() ? "off" : normalize_climate_label_display(label_option);
    if (label == "fan_mode") out.supporting_information = BasicSupportingInformation::FAN_MODE;
    if (label == "preset") out.supporting_information = BasicSupportingInformation::PRESET;
    out.climate.label = label == "off" || label == "fan_mode" || label == "preset" ? ClimateCardLabel::OFF
                        : label == "status" ? ClimateCardLabel::STATUS
                        : label == "actual" ? ClimateCardLabel::ACTUAL
                        : label == "target" ? ClimateCardLabel::TARGET
                                            : ClimateCardLabel::LABEL;
    const auto number_option = cfg_option_value(options, "number_display");
    const auto number = !preview_type.empty() && number_option.empty() ? "icon" : normalize_climate_number_display(number_option);
    out.climate.number=number=="actual"?ClimateCardNumber::ACTUAL:number=="icon"?ClimateCardNumber::ICON:ClimateCardNumber::TARGET;
    const auto step = normalize_climate_temperature_step(cfg_option_value(options, TEMPERATURE_STEP_OPTION));
    out.climate.step_tenths = step == "0.1" ? 1 : step == "0.5" ? 5 : 10;
  } else if (type == "subpage") {
    out.kind=BasicCardKind::FOLDER;
    if(out.sensor=="indicator") {
      if(out.entity.empty())out.folder_mode=BasicFolderMode::CHILDREN;
      else {
        const auto kind=normalize_subpage_kind(cfg_option_value(options,"subpage_kind"));
        if (kind == "weather") {
          out.kind = BasicCardKind::WEATHER;
          out.weather = {BasicWeatherMode::CURRENT, false};
          out.folder_mode = BasicFolderMode::PREVIEW;
        } else if (kind == "image" && page_image_entity_kind(out.entity) != PageImageEntityKind::UNSUPPORTED) {
          out.kind = BasicCardKind::IMAGE;
          out.image = {};
          out.image.label = true;
          out.folder_mode = BasicFolderMode::PREVIEW;
        } else if (kind == "cover" && precision == "position") {
          out.folder_mode = BasicFolderMode::POSITION;
          out.unit = "%";
        } else if (kind == "alarm" || kind == "cover") {
          out.folder_mode = kind == "alarm" ? BasicFolderMode::ALARM : BasicFolderMode::STATUS;
        } else if (kind == "lawn_mower") {
          out.folder_mode = BasicFolderMode::MOWER;
        } else {
          out.folder_mode = kind == "climate" ? BasicFolderMode::CLIMATE : BasicFolderMode::ENTITY;
        }
      }
      out.active_color=true;
    } else if(!out.sensor.empty())out.folder_mode=precision=="text"?BasicFolderMode::TEXT:BasicFolderMode::NUMBER;
  } else {
    if (card_runtime::card_type_id(std::string(type)) != card_runtime::CardTypeId::UNKNOWN)
      return false;
    // Keep forward-compatible records in the PageStore while rendering an
    // inert placeholder. The original card can run on firmware that knows it.
    out = {};
    out.label = store.field(*card, CardField::LABEL);
    out.default_label = "Unavailable";
    return true;
  }
  switch (out.kind) {
    case BasicCardKind::TOGGLE:
    case BasicCardKind::CLIMATE:
    case BasicCardKind::LIGHT:
    case BasicCardKind::COVER:
    case BasicCardKind::MEDIA_ACTION:
    case BasicCardKind::MEDIA_POSITION:
    case BasicCardKind::MEDIA_NOW_PLAYING:
    case BasicCardKind::MEDIA_COVER_ART:
    case BasicCardKind::MEDIA_CONTROL:
    case BasicCardKind::FAN_CONTROL:
    case BasicCardKind::FAN_DIRECTION:
    case BasicCardKind::FAN_PRESET:
    case BasicCardKind::OPTION_SELECT:
    case BasicCardKind::FAN_SWITCH:
    case BasicCardKind::FAN_OSCILLATE:
    case BasicCardKind::PERCENT_SLIDER:
    case BasicCardKind::NUMBER_SLIDER:
    case BasicCardKind::LIGHT_TEMPERATURE:
    case BasicCardKind::TIMER:
    case BasicCardKind::COVER_COMMAND:
    case BasicCardKind::COVER_TOGGLE:
    case BasicCardKind::ACCESS:
    case BasicCardKind::CLEANING:
    case BasicCardKind::ALARM:
    case BasicCardKind::IMAGE:
      out.ha_input = true;
      break;
    default:
      break;
  }
  if (out.opens_subpage()) out.ha_input = false;
  out.confirmation = page_confirmation_policy(store, {store.generation(), id}).flags();
  if (out.kind == BasicCardKind::TEXT) out.escaped_newlines = cfg_option_enabled(options, "escaped_newlines");
  if(out.kind==BasicCardKind::TEXT&&cfg_option_enabled(options,SENSOR_STATE_LABELS_OPTION)) {
    auto input=cfg_option_value(options,SENSOR_STATE_INPUT_OPTION),output=cfg_option_value(options,SENSOR_STATE_OUTPUT_OPTION);
    const auto high=cfg_option_value(options,SENSOR_STATE_HIGH_LABEL_OPTION),low=cfg_option_value(options,SENSOR_STATE_LOW_LABEL_OPTION);
    if(input.empty()&&!high.empty()){input="high";output=high;}
    else if(input.empty()&&!low.empty()){input="low";output=low;}
    if(!copy(sensor_state_translation_key(input),out.text_input)||!copy(output,out.text_output)||
       !copy(sensor_state_translation_key(cfg_option_value(options,SENSOR_STATE_INPUT_2_OPTION)),out.text_input_2)||
       !copy(cfg_option_value(options,SENSOR_STATE_OUTPUT_2_OPTION),out.text_output_2))return false;
  }
  if(out.kind==BasicCardKind::DURATION&&!copy(cfg_option_value(options,SENSOR_TIME_UNIT_OPTION),out.time_unit))return false;
  if(out.kind!=BasicCardKind::ACTION)out.precision=static_cast<uint8_t>(parse_precision(std::string(precision)));
  out.climate.precision=out.precision;
  out.large_numbers =
      (out.kind == BasicCardKind::CLOCK || out.kind == BasicCardKind::CALENDAR ||
       out.kind == BasicCardKind::NUMBER || out.kind == BasicCardKind::DURATION ||
       (out.kind == BasicCardKind::CLIMATE && out.climate.number != ClimateCardNumber::ICON)) &&
      !large_numbers_explicitly_disabled(options);
  out.explicit_large =
      out.kind == BasicCardKind::CLIMATE && cfg_option_token_present(options, "large_numbers");
  const auto mode=cfg_option_value(options,"card_active_color");out.theme_active=mode=="theme";
  out.on_pattern = normalize_card_on_pattern(cfg_option_value(options, "on_pattern")) == "stripes";
  auto color=cfg_option_value(options,"card_off_color");
  if(!color.empty()){color=normalize_card_color_value(color);if(color.empty())return false;out.off_color=static_cast<uint32_t>(std::strtoul(color.c_str(),nullptr,16));out.custom_off=true;}
  if (sensor_color_fallback) {
    out.custom_off = *sensor_color_fallback != UINT32_MAX;
    if (out.custom_off) out.off_color = *sensor_color_fallback;
  }
  color=cfg_option_value(options,"card_on_color");
  if(mode=="custom"&&!color.empty()){color=normalize_card_color_value(color);if(color.empty())return false;out.on_color=static_cast<uint32_t>(std::strtoul(color.c_str(),nullptr,16));out.custom_on=true;}
  return true;
}
std::string_view basic_folder_child_indicator(const PageStore &store,CardId id) {
  const auto *card=store.card(id);if(!card)return {};
  const auto type=store.field(*card,CardField::TYPE);
  // The currently ported children which contributed to the old indicator.
  // Sensors never contributed. Extend this policy when other drivers port their
  // indicator semantics (mower/local controls use different predicates).
  if (PagePercentSliderRuntime::classify(store, id) != PagePercentSliderKind::NONE ||
      PageNumberSliderRuntime::supported(store,id))
    return store.field(*card, CardField::ENTITY);
  if (type == "alarm") return PageAlarmStateRuntime::effective_entity(store, id);
  if (type == "timer")
    return PageTimerRuntime::supported(store, id) ? store.field(*card, CardField::ENTITY)
                                                  : std::string_view{};
  if (type == "garage" || type == "gate" || type == "lock")
    return PageAccessStateRuntime::classify(store, id) != PageAccessHistory::NONE
               ? store.field(*card, CardField::ENTITY)
               : std::string_view{};
  if (type == "cover") {
    const auto mode = store.field(*card, CardField::SENSOR);
    // The empty/tilt variants were classified above. Commands never
    // contribute. Toggle and other modes use the ordinary entity predicate.
    if (mode.empty() || mode == "tilt" || mode == "open" || mode == "close" || mode == "stop" ||
        mode == "set_position")
      return {};
    return store.field(*card, CardField::ENTITY);
  }
  if (type == "internal" || type == "gpio_relay")
    return PageLocalRelayRuntime::toggle(store, *card) ? store.field(*card, CardField::ENTITY)
                                                       : std::string_view{};
  return type.empty() || type == "light_switch" || type == "light_temperature" || type == "light_control" ||
                 type == "vacuum" || type == "lawn_mower" || type == "media" || type == "fan_control" ||
                 type == "fan_direction" || type == "fan_preset" || type == "fan_switch" ||
                 type == "fan_oscillate"
             ? store.field(*card, CardField::ENTITY)
             : std::string_view{};
}
bool read_basic_indicator(ConfigurationHandle handle,std::string_view entity,PageEntityStateRuntime &state,BasicFolderMode mode) {
  const auto primary=find(state,handle,entity);if(!available(primary))return false;
  if (mode == BasicFolderMode::TIMER) return primary.value == "active";
  if(mode==BasicFolderMode::MOWER)return equal_state(primary.value,"mowing")||equal_state(primary.value,"returning");
  if(mode==BasicFolderMode::CLIMATE) {
    const auto action=find(state,handle,entity,"hvac_action");if(action.status!=PageEntityStatus::AVAILABLE)return false;
    char mode_text[33],action_text[33];
    const auto normalized=[](std::string_view value,char *output) {
      value=trim(value.substr(0,HA_SHORT_STATE_MAX_LEN));
      for(size_t i=0;i<value.size();++i)output[i]=static_cast<char>(std::tolower(static_cast<unsigned char>(value[i])));
      return std::string_view(output,value.size());
    };
    const auto mode=normalized(primary.value,mode_text),activity=normalized(action.value,action_text);
    return climate::parent_indicator_active(!mode.empty(),mode,activity);
  }
  return on(primary.value);
}
PagePercentSliderSnapshot read_basic_percent_slider(const BasicCardDefinition& card,
                                                    ConfigurationHandle handle, PageEntityStateRuntime& state,
                                                    PagePercentSliderRuntime* runtime) {
  if (!runtime || card.kind != BasicCardKind::PERCENT_SLIDER) return {};
  auto snapshot = runtime->read(handle);
  if (snapshot.kind != card.percent_slider) return {};
  const auto primary = find(state, handle, card.entity);
  const auto level =
      find(state, handle, card.entity, PagePercentSliderRuntime::attribute(card.percent_slider));
  if (primary.status == PageEntityStatus::EXHAUSTED || level.status == PageEntityStatus::EXHAUSTED) {
    snapshot.available = false;
    snapshot.percent = 0;
    snapshot.icon_on = false;
    snapshot.preview = false;
    snapshot.fill_known = false;
  }
  return snapshot;
}
PageNumberSliderSnapshot read_basic_number_slider(const BasicCardDefinition& card, ConfigurationHandle handle,
                                                  PageEntityStateRuntime& state,
                                                  PageNumberSliderRuntime* runtime) {
  if (!runtime || card.kind != BasicCardKind::NUMBER_SLIDER) return {};
  auto snapshot = runtime->read(handle);
  for (const auto attribute : {"", "min", "max", "step"}) {
    if (find(state, handle, card.entity, attribute).status == PageEntityStatus::EXHAUSTED) {
      snapshot.available = snapshot.ready = snapshot.dragging = snapshot.gesture = false;
      break;
    }
  }
  return snapshot;
}
PageLightTemperatureSnapshot read_basic_light_temperature(const BasicCardDefinition& card,
                                                          ConfigurationHandle handle,
                                                          PageEntityStateRuntime& state,
                                                          PageLightTemperatureRuntime* runtime) {
  if (!runtime || card.kind != BasicCardKind::LIGHT_TEMPERATURE) return {};
  auto snapshot = runtime->read(handle);
  for (const auto attribute : {"", "color_temp_kelvin"})
    if (find(state, handle, card.entity, attribute).status == PageEntityStatus::EXHAUSTED)
      snapshot.available = snapshot.dragging = snapshot.gesture = false;
  return snapshot;
}
PageTimerSnapshot read_basic_timer(const BasicCardDefinition& card, ConfigurationHandle handle,
                                   PageEntityStateRuntime& state, PageTimerRuntime* runtime) {
  if (!runtime || card.kind != BasicCardKind::TIMER) return {};
  auto snapshot = runtime->read(handle);
  for (const auto attribute : {"", "duration", "remaining", "finishes_at"})
    if (find(state, handle, card.entity, attribute).status == PageEntityStatus::EXHAUSTED)
      snapshot.mode = PageTimerMode::UNAVAILABLE;
  return snapshot;
}
PageCoverCommandSnapshot read_basic_cover_command(const BasicCardDefinition& card, ConfigurationHandle handle,
                                                  PageEntityStateRuntime& state) {
  if (card.kind != BasicCardKind::COVER_COMMAND || card.entity.empty()) return {};
  const auto value = find(state, handle, card.entity, "supported_features");
  PageCoverCommandSnapshot result;
  if (value.status == PageEntityStatus::EXHAUSTED) return result;
  result.known = value.status == PageEntityStatus::AVAILABLE &&
                 cover_command::parse_features(value.value, result.features);
  result.supported = cover_command::supported(card.sensor, result.known, result.features);
  result.tilt = cover_command::use_tilt(card.sensor, result.known, result.features);
  return result;
}
PageCleaningSnapshot read_basic_cleaning(const BasicCardDefinition& card, ConfigurationHandle handle,
                                         PageEntityStateRuntime& state) {
  PageCleaningSnapshot result;
  if (card.kind != BasicCardKind::CLEANING || card.entity.empty()) return result;
  std::string_view raw;
  bool exhausted = false;
  if (cleaning::needs_state(card.cleaning)) {
    const auto primary = find(state, handle, card.entity);
    if (primary.entity != card.entity) return result;
    exhausted = primary.status == PageEntityStatus::EXHAUSTED;
    result.state_seen = primary.status != PageEntityStatus::UNKNOWN || primary.revision != 0;
    if (primary.status == PageEntityStatus::AVAILABLE)
      raw =
          cleaning::unavailable(card.entity, primary.value) ? std::string_view("unavailable") : primary.value;
    else if (result.state_seen)
      raw = "unavailable";
    result.glyph = cleaning::state_glyph(raw, card.cleaning.mower);
    result.on = !card.cleaning.mower && card.cleaning.mode == cleaning::Mode::START_STOP && raw == "cleaning";
    if (card.cleaning.mode == cleaning::Mode::STATUS && result.state_seen)
      result.label_key = cleaning::state_label(raw, card.cleaning.mower);
  }
  if (!exhausted && (card.cleaning.mode != cleaning::Mode::CLEAN_AREA || !card.sensor.empty()))
    result.service = cleaning::service(card.cleaning, raw);
  return result;
}
PageAccessCardSnapshot read_basic_access(const BasicCardDefinition& card, ConfigurationHandle handle,
                                         PageEntityStateRuntime& state, PageAccessStateRuntime* access) {
  PageAccessCardSnapshot result;
  if (card.kind != BasicCardKind::ACCESS || !access || !access->owns(handle) || card.entity.empty())
    return result;
  result.history = access->read(handle);
  const auto primary = find(state, handle, card.entity);
  if (primary.status == PageEntityStatus::EXHAUSTED) return result;
  result.enabled = card.access.kind != BasicAccessKind::GATE ||
                   (primary.status == PageEntityStatus::UNKNOWN && primary.revision == 0) ||
                   (primary.status == PageEntityStatus::AVAILABLE && !equal_state(primary.value, "unknown") &&
                    !equal_state(primary.value, "unavailable") &&
                    !trim(primary.value.substr(0, HA_SHORT_STATE_MAX_LEN)).empty());
  return result;
}
PageAlarmCardSnapshot read_basic_alarm(const BasicCardDefinition& card, ConfigurationHandle handle,
                                       PageEntityStateRuntime& cache, PageAlarmStateRuntime* owner) {
  PageAlarmCardSnapshot result;
  if (!owner || card.kind != BasicCardKind::ALARM) return result;
  owner->loop();
  result.history = owner->read(handle);
  if (find(cache, handle, card.entity).status == PageEntityStatus::EXHAUSTED)
    result.history.command_available = false;
  result.enabled = result.history.valid && (card.alarm.panel || result.history.command_available);
  result.dynamic_icon = card.alarm.panel && card.alarm.status_icon && result.history.icon_reported;
  result.glyph = alarm_card_glyph(result.history.state, result.history.arm_mode);
  return result;
}
const char *basic_card_default_label(const BasicCardDefinition &card,PageCardTranslate translate) {
  if(card.default_label&&card.default_label_is_key)return espcontrol_i18n_key(card.default_label);
  const auto *translated=card.default_label&&translate?translate(card.default_label):nullptr;
  return translated?translated:card.default_label;
}
static BasicCardState read_basic_card_base(
    const BasicCardDefinition& card, ConfigurationHandle handle, PageEntityStateRuntime& state,
    int duration_components, std::string_view temperature_unit, PageCardTranslate translate,
    PageMediaStateRuntime* media_owner, PageLocalSensorRuntime* local, PageLocalRelayRuntime* relay,
    PageFanStatusRuntime* fan_status, PagePercentSliderRuntime* percent_slider,
    PageNumberSliderRuntime* number_slider, PageLightTemperatureRuntime* temperature, PageTimerRuntime* timer,
    PageCoverToggleRuntime* cover_toggle, PageAccessStateRuntime* access, PageCalendarRuntime* calendar,
    PageTimezoneRuntime* timezone, PageAlarmStateRuntime* alarm_owner, bool screen_locked) {
  BasicCardState result;
  if(card.kind==BasicCardKind::FORECAST)return result;
  if (card.kind == BasicCardKind::SCREEN_LOCK) {
    result.on = screen_locked;
    const auto* key = screen_locked ? "Screen Locked" : "Screen Unlocked";
    const auto* caption = translate ? translate(key) : nullptr;
    result.label = caption ? caption : key;
    return result;
  }

  if (card.kind == BasicCardKind::WIFI_QR) {
    result.label = card.label;
    if (result.label.empty() && card.default_label)
      result.label = basic_card_default_label(card, translate);
    return result;
  }
  if (card.kind == BasicCardKind::IMAGE) {
    result.label = card.label;
    if (result.label.empty()) {
      result.label = card.entity;
      const auto name = find(state, handle, card.entity, "friendly_name");
      if (name.status == PageEntityStatus::AVAILABLE) {
        const auto raw = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
        result.label = raw.substr(0, raw.find('\0'));
      }
    }
    return result;
  }
  if (card.kind == BasicCardKind::PERCENT_SLIDER) {
    result.percent_slider = read_basic_percent_slider(card, handle, state, percent_slider);
    const bool inverted = card.percent_slider == PagePercentSliderKind::COVER_POSITION ||
                          card.percent_slider == PagePercentSliderKind::COVER_TILT;
    result.fill_percent = !result.percent_slider.fill_known ? 0
                          : inverted                        ? 100 - result.percent_slider.percent
                                                            : result.percent_slider.percent;
    result.label = card.label;
    if (result.label.empty()) {
      const auto name = find(state, handle, card.entity, "friendly_name");
      if (name.status == PageEntityStatus::AVAILABLE)
        result.label = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
    }
    return result;
  }
  if (card.kind == BasicCardKind::ALARM) {
    result.alarm = read_basic_alarm(card, handle, state, alarm_owner);
    const auto& history = result.alarm.history;
    result.on = card.alarm.panel
                    ? history.active
                    : history.available && alarm::matches(card.alarm.mode, history.state, history.arm_mode);
    const auto* translated = translate && card.default_label ? translate(card.default_label) : nullptr;
    result.label = card.label.empty() ? std::string_view(translated           ? translated
                                                         : card.default_label ? card.default_label
                                                                              : "Alarm")
                                      : card.label;
    if (card.alarm.panel) {
      const auto* unavailable = translate ? translate("Unavailable") : nullptr;
      result.sublabel = history.available && history.status_known
          ? alarm_card_visible_caption(history.status)
          : std::string_view(unavailable ? unavailable : "Unavailable");
      if (card.label.empty()) {
        const auto name = find(state, handle, card.entity, "friendly_name");
        if (name.status == PageEntityStatus::AVAILABLE)
          result.label = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
      }
    }
    return result;
  }
  if (card.kind == BasicCardKind::CLOCK) {
    const auto text = format_clock_card(timezone ? timezone->read(handle) : PageTimezoneSnapshot{},
                                        card.clock.show_label, card.label, translate);
    result.numeric = true;
    std::memcpy(result.number, text.value, sizeof(text.value));
    result.label = text.label;
    result.clock_city_label = text.city;
    return result;
  }
  if (card.kind == BasicCardKind::CALENDAR) {
    const auto text = format_calendar_card(calendar ? calendar->read(handle) : PageCalendarState{},
                                           card.calendar_time, translate);
    result.numeric = true;
    std::memcpy(result.number, text.value, sizeof(text.value));
    if (text.static_label)
      result.label = text.static_label;
    else {
      std::memcpy(result.text, text.label, sizeof(text.label));
      result.formatted_label = true;
    }
    return result;
  }
  if (card.kind == BasicCardKind::CLEANING) {
    result.cleaning = read_basic_cleaning(card, handle, state);
    result.on = result.cleaning.on;
    if (card.cleaning.mode == cleaning::Mode::STATUS) {
      const auto* key = result.cleaning.label_key ? result.cleaning.label_key
                       : result.cleaning.state_seen ? "Unknown" : "Unavailable";
      const auto* caption = translate ? translate(key) : nullptr;
      result.sublabel = caption ? caption : key;
      if (card.label.empty()) {
        const auto name = find(state, handle, card.entity, "friendly_name");
        if (name.status == PageEntityStatus::AVAILABLE)
          result.label = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
      }
    }
    if (!card.label.empty())
      result.label = card.label;
    else if (result.label.empty())
      result.label = basic_card_default_label(card, translate);
    return result;
  }
  if (card.kind == BasicCardKind::ACCESS) {
    result.access = read_basic_access(card, handle, state, access);
    const auto& history = result.access.history;
    result.on = history.on;
    result.cover_icon_open = history.icon_on;
    const bool exhausted = find(state, handle, card.entity).status == PageEntityStatus::EXHAUSTED;
    if (exhausted) result.on = result.cover_icon_open = false;
    if (!card.access.command || card.access.status) {
      const auto* unavailable = translate ? translate("Unavailable") : nullptr;
      result.sublabel = !exhausted && history.available && !history.status.empty()
          ? history.status : std::string_view(unavailable ? unavailable : "Unavailable");
    }
    result.label = card.label;
    if (result.label.empty() && !card.access.command) {
      const auto name = find(state, handle, card.entity, "friendly_name");
      if (available(name)) result.label = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
    }
    if (result.label.empty()) {
      const auto* caption = translate ? translate(card.default_label) : nullptr;
      result.label = caption ? caption : card.default_label;
    }
    return result;
  }
  if (card.kind == BasicCardKind::COVER_TOGGLE) {
    const auto snapshot = cover_toggle ? cover_toggle->read(handle) : PageCoverToggleSnapshot{};
    result.on = snapshot.on;
    result.cover_icon_open = snapshot.icon_open;
    if (find(state, handle, card.entity).status == PageEntityStatus::EXHAUSTED) {
      result.on = result.cover_icon_open = false;
      const auto* caption = translate ? translate("Unavailable") : nullptr;
      result.label = caption ? caption : "Unavailable";
    } else if (snapshot.showing)
      result.label = snapshot.status;
    else if (!card.label.empty())
      result.label = card.label;
    else {
      const auto name = find(state, handle, card.entity, "friendly_name");
      if (name.status == PageEntityStatus::AVAILABLE)
        result.label = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
      else {
        const auto* caption = translate ? translate("Cover") : nullptr;
        result.label = caption ? caption : "Cover";
      }
    }
    return result;
  }
  if (card.kind == BasicCardKind::COVER_COMMAND) {
    result.cover_command = read_basic_cover_command(card, handle, state);
    result.label = card.label;
    if (result.label.empty()) {
      const auto name = find(state, handle, card.entity, "friendly_name");
      if (name.status == PageEntityStatus::AVAILABLE && !name.value.empty())
        result.label = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
      else {
        const auto* text = translate ? translate("Cover") : nullptr;
        result.label = text ? text : "Cover";
      }
    }
    return result;
  }
  if (card.kind == BasicCardKind::TIMER) {
    result.timer = read_basic_timer(card, handle, state, timer);
    result.numeric = true;
    result.on = result.timer.mode == PageTimerMode::ACTIVE;
    result.label = card.label;
    if (result.label.empty()) {
      const auto name = find(state, handle, card.entity, "friendly_name");
      if (name.status == PageEntityStatus::AVAILABLE && !name.value.empty())
        result.label = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
      else {
        const auto* text = translate ? translate("Timer") : nullptr;
        result.label = text ? text : "Timer";
      }
    }
    if (card.supporting_information == BasicSupportingInformation::FINISHES_AT) {
      result.sublabel = "--";
      if (result.timer.mode == PageTimerMode::ACTIVE && result.timer.finish_epoch > 0) {
        const auto epoch = static_cast<std::time_t>(result.timer.finish_epoch);
        std::tm local{};
        if (localtime_r(&epoch, &local))
          result.formatted_sublabel = std::strftime(result.text, sizeof(result.text), "%H:%M", &local) > 0;
      }
    } else if (card.supporting_information == BasicSupportingInformation::STATUS) {
      const char* key = result.timer.mode == PageTimerMode::ACTIVE ? "Running"
                      : result.timer.mode == PageTimerMode::PAUSED ? "Paused"
                      : result.timer.mode == PageTimerMode::IDLE ? "Idle" : "Unavailable";
      const auto* caption = translate ? translate(key) : nullptr;
      result.sublabel = caption ? caption : key;
    }
    if (result.timer.mode == PageTimerMode::UNAVAILABLE)
      std::snprintf(result.number, sizeof(result.number), "--:--");
    else
      timer_state::format_seconds(result.timer.seconds, result.number, sizeof(result.number));
    return result;
  }
  if (card.kind == BasicCardKind::LIGHT_TEMPERATURE) {
    const auto primary = find(state, handle, card.entity);
    result.on = available(primary) && primary.value == "on";
    result.light_temperature = read_basic_light_temperature(card, handle, state, temperature);
    result.fill_percent = result.light_temperature.percent;
    result.label = card.label;
    if (result.label.empty()) {
      const auto name = find(state, handle, card.entity, "friendly_name");
      if (name.status == PageEntityStatus::AVAILABLE)
        result.label = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
    }
    if (result.label.empty()) result.label = basic_card_default_label(card, translate);
    const auto& live = result.light_temperature;
    if (live.available && (live.dragging || live.kelvin_known)) {
      std::snprintf(result.number, sizeof(result.number), "%d",
                    live.dragging ? live.display_kelvin : live.reported_kelvin);
      result.unit = "K";
    } else {
      std::strcpy(result.number, "--");
    }
    return result;
  }
  if (card.kind == BasicCardKind::NUMBER_SLIDER) {
    result.number_slider = read_basic_number_slider(card, handle, state, number_slider);
    result.fill_percent = result.number_slider.fill_percent;
    result.label = card.label;
    if (result.label.empty()) {
      const auto name = find(state, handle, card.entity, "friendly_name");
      if (name.status == PageEntityStatus::AVAILABLE)
        result.label = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
    }
    result.numeric = true;
    std::strcpy(result.number, "--");
    if (result.number_slider.available) {
      const auto reading = find(state, handle, card.entity);
      const auto &slider = result.number_slider;
      if (slider.preview) {
        number_slider::format_value_into(result.number,
            number_slider::value_for_position(slider.metadata, slider.position), slider.metadata);
      } else if (available(reading)) {
        const auto text = reading.value.substr(0, sizeof(result.number) - 1);
        std::memcpy(result.number, text.data(), text.size());
        result.number[text.size()] = '\0';
      }
      const auto unit = find(state, handle, card.entity, "unit_of_measurement");
      if (unit.status == PageEntityStatus::AVAILABLE && !equal_state(unit.value, "none") &&
          !equal_state(unit.value, "null") && !equal_state(unit.value, "unknown") &&
          !equal_state(unit.value, "unavailable"))
        result.unit = unit.value.substr(0, HA_SHORT_STATE_MAX_LEN);
    }
    return result;
  }
  if (card.kind == BasicCardKind::LOCAL_RELAY) {
    result.label = card.label;
    if (result.label.empty() && relay && !card.entity.empty())
      result.label = relay->registered_label(card.entity);
    if (result.label.empty()) {
      const auto* text = translate ? translate("Relay") : nullptr;
      result.label = text ? text : "Relay";
    }
    result.on = !card.push_feedback && relay && relay->on(handle.generation, card.entity);
    return result;
  }
  if (card.kind == BasicCardKind::LOCAL_NUMBER || card.kind == BasicCardKind::LOCAL_TEXT) {
    const bool text = card.kind == BasicCardKind::LOCAL_TEXT;
    const auto value = local ? local->read(handle, card.entity, text) : PageEntityValue{};
    if (text) {
      result.label = value.status == PageEntityStatus::AVAILABLE
                         ? value.value.substr(0, value.value.find('\0'))
                         : std::string_view("--");
      return result;
    }
    result.label = card.label;
    result.unit = card.unit;
    result.numeric = true;
    float number = std::numeric_limits<float>::quiet_NaN();
    if (value.status == PageEntityStatus::AVAILABLE && value.value.size() == sizeof(number))
      std::memcpy(&number, value.value.data(), sizeof(number));
    if (!std::isfinite(number))
      std::strcpy(result.number, "--");
    else
      std::snprintf(result.number, 32,
                    card.precision == 1   ? "%.1f"
                    : card.precision == 2 ? "%.2f"
                                          : "%.0f",
                    static_cast<double>(number));
    return result;
  }
  if (card.kind == BasicCardKind::OPTION_SELECT) {
    result.label = card.label;
    if (result.label.empty()) {
      const auto name = find(state, handle, card.entity, "friendly_name");
      if (name.status == PageEntityStatus::AVAILABLE)
        result.label = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
    }
    if (result.label.empty()) result.label = card.entity;
    if (result.label.empty()) {
      const auto* text = translate ? translate("Option") : nullptr;
      result.label = text ? text : "Option";
    }
    if (card.supporting_information == BasicSupportingInformation::HIDE) return result;
    const auto primary = find(state, handle, card.entity);
    const auto value = available(primary) && !equal_state(primary.value, {})
                           ? primary.value.substr(0, HA_STATE_TEXT_MAX_LEN)
                           : std::string_view("--");
    const auto length = std::min(value.size(), sizeof(result.text) - 1);
    if (length) std::memcpy(result.text, value.data(), length);
    result.text[length] = '\0';
    result.formatted_sublabel = true;
    return result;
  }
  if (card.kind == BasicCardKind::FAN_SWITCH || card.kind == BasicCardKind::FAN_OSCILLATE) {
    const auto snapshot = fan_status ? fan_status->read(handle) : PageFanStatusSnapshot{};
    result.on = snapshot.on;
    const bool exhausted = find(state, handle, card.entity).status == PageEntityStatus::EXHAUSTED;
    const bool oscillation_exhausted = !exhausted && card.kind == BasicCardKind::FAN_OSCILLATE &&
        find(state, handle, card.entity, "oscillating").status == PageEntityStatus::EXHAUSTED;
    if (exhausted || oscillation_exhausted) result.on = false;
    const bool persistent = card.supporting_information == BasicSupportingInformation::STATUS;
    if (persistent || exhausted || oscillation_exhausted || snapshot.showing) {
      // Use the same interpretation of HA values for the button and its caption.
      const auto status = exhausted ? PageFanStatus::UNAVAILABLE
                        : oscillation_exhausted ? PageFanStatus::UNSUPPORTED : snapshot.status;
      const auto* key = PageFanStatusRuntime::text(status);
      const auto* caption = translate ? translate(key) : nullptr;
      (persistent ? result.sublabel : result.label) = caption ? caption : key;
      if (!persistent) return result;
    }
    result.label = card.label;
    if (result.label.empty()) {
      const auto name = find(state, handle, card.entity, "friendly_name");
      const bool use_name = persistent ? available(name) && !name.value.empty()
                                       : name.status == PageEntityStatus::AVAILABLE;
      if (use_name)
        result.label = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
      else if (card.default_label)
        result.label = basic_card_default_label(card, translate);
    }
    return result;
  }
  if (card.kind == BasicCardKind::FAN_DIRECTION || card.kind == BasicCardKind::FAN_PRESET) {
    const bool direction = card.kind == BasicCardKind::FAN_DIRECTION;
    const bool direction_title = direction && card.supporting_information == BasicSupportingInformation::OFF;
    const auto field = find(state, handle, card.entity, direction ? "direction" : "preset_mode");
    const auto value = field.status == PageEntityStatus::AVAILABLE
                           ? field.value.substr(0, HA_SHORT_STATE_MAX_LEN)
                           : std::string_view{};
    result.on = direction ? fan_mode_equal(value, "reverse") : fan_mode_preset_active(value);
    if (!direction_title) {
      result.label = card.label;
      if (result.label.empty()) {
        const auto name = find(state, handle, card.entity, "friendly_name");
        if (available(name))
          result.label = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
      }
      if (result.label.empty()) result.label = basic_card_default_label(card, translate);
    }
    if (card.supporting_information == BasicSupportingInformation::HIDE) return result;
    const auto label = [&](const char* key) {
      const auto* translated = translate ? translate(key) : nullptr;
      (direction_title ? result.label : result.sublabel) = translated ? translated : key;
    };
    const auto primary = find(state, handle, card.entity);
    if (!available(primary) || equal_state(primary.value, {})) {
      label("Unavailable");
      return result;
    }
    if (direction) {
      if (!fan_mode_equal(value, "forward") && !fan_mode_equal(value, "reverse")) {
        label("Unsupported");
        return result;
      }
    } else {
      const auto options = find(state, handle, card.entity, "preset_modes");
      if (options.status != PageEntityStatus::AVAILABLE ||
          !fan_mode_has_options(options.value.substr(0, HA_TEXT_SENSOR_STATE_MAX_LEN))) {
        label("Unsupported");
        return result;
      }
      if (!result.on) {
        label("None");
        return result;
      }
    }
    format_fan_mode_text(result.text, sizeof(result.text), value);
    const auto* translated = translate ? translate(result.text) : nullptr;
    if (translated && translated != result.text) {
      const size_t length = std::min(std::strlen(translated), sizeof(result.text) - 1);
      std::memmove(result.text, translated, length);
      result.text[length] = '\0';
    }
    result.formatted_label = direction_title;
    result.formatted_sublabel = !direction_title;
    return result;
  }
  if (card.kind == BasicCardKind::MEDIA_NOW_PLAYING || card.kind == BasicCardKind::MEDIA_COVER_ART) {
    const bool cover = card.kind == BasicCardKind::MEDIA_COVER_ART;
    PageMediaRouteSnapshot route;
    if (cover && (!media_owner || !media_owner->cover_route(handle, route))) return result;
    const auto entity = cover ? route.entity : card.entity;
    if (!cover) {
      const auto name = find(state, handle, entity, "friendly_name");
      result.label = available(name) ? name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN) : entity;
    }
    result.media_idle = cover && route.idle_placeholder;
    result.media_source_title = cover && route.external_fallback;
    const auto primary = find(state, handle, entity);
    result.on=available(primary)&&primary.value=="playing";
    if(media_owner) {
      for(const auto attribute:{std::string_view("media_title"),std::string_view("media_artist")}) {
        const auto value = find(state, handle, entity, attribute);
        if (value.status == PageEntityStatus::AVAILABLE && media_owner->current(handle, entity, attribute)) {
          if (attribute == "media_title")
            result.media_title = value.value.substr(0, HA_STATE_TEXT_MAX_LEN);
          else
            result.media_artist = value.value.substr(0, HA_STATE_TEXT_MAX_LEN);
        }
      }
      result.media_external_input = media_owner->external_input(handle, entity);
      if (result.media_source_title) {
        const auto raw = find(state, handle, entity, "source");
        char decoded[HA_STATE_TEXT_MAX_LEN + 1];
        const auto source = raw.status == PageEntityStatus::AVAILABLE
                                ? decode_html_entities_bounded(decoded, sizeof(decoded),
                                                               raw.value.substr(0, HA_STATE_TEXT_MAX_LEN))
                                : std::string_view{};
        const auto effective = media_owner->effective_source(handle, entity, source);
        const auto count = std::min(effective.size(), sizeof(result.text) - 1);
        if (count) std::memcpy(result.text, effective.data(), count);
        result.text[count] = '\0';
      }
      if (card.media.progress) {
        PageMediaPlaybackSnapshot progress;
        if (media_owner->playback(handle, entity, progress)) result.fill_percent = progress.percent;
      }
    }
    return result;
  }
  if (card.kind == BasicCardKind::MEDIA_ACTION || card.kind == BasicCardKind::MEDIA_POSITION ||
      card.kind == BasicCardKind::MEDIA_CONTROL) {
    result.label=card.label;
    if(result.label.empty()&&card.default_label) {
      result.label=basic_card_default_label(card,translate);
    }
    const auto playback=find(state,handle,card.entity);
    // Playback state uses the same exact "playing" predicate as the existing
    // media owner; previous/next never acquire a checked background.
    const bool playing=playback.status==PageEntityStatus::AVAILABLE&&playback.value=="playing";
    if(card.media.kind==MediaActionKind::PLAY_PAUSE)result.on=playing;
    else if (card.media.kind == MediaActionKind::PLAYLIST && playing) {
      const auto content=find(state,handle,card.entity,"media_content_id");
      const auto type=find(state,handle,card.entity,"media_content_type");
      char id_text[HA_STATE_TEXT_MAX_LEN+1],type_text[HA_SHORT_STATE_MAX_LEN+1];
      const auto metadata = [](char* output, size_t capacity, const PageEntityValue& value) {
        auto text = value.status == PageEntityStatus::AVAILABLE
                        ? decode_html_entities_bounded(output, capacity, value.value.substr(0, capacity - 1))
                        : std::string_view{};
        return text=="unknown"||text=="unavailable"?std::string_view{}:text;
      };
      const auto id = metadata(id_text, sizeof(id_text), content),
                 content_type = metadata(type_text, sizeof(type_text), type);
      const bool id_current = media_owner && media_owner->current(handle, card.entity, "media_content_id");
      const bool type_current =
          media_owner && media_owner->current(handle, card.entity, "media_content_type");
      result.on = id_current && !id.empty() &&
                  media::playlist_content_id_matches(card.media.playlist_id, id) &&
                  type.status != PageEntityStatus::EXHAUSTED &&
                  (!type_current || content_type.empty() ||
                   media::playlist_content_type_matches(card.media.playlist_type, content_type));
    }
    if (card.kind == BasicCardKind::MEDIA_CONTROL) {
      if (card.media.kind == MediaActionKind::SPEAKER_GROUP) {
        const auto members = find(state, handle, card.entity, "group_members");
        const bool show_count = card.supporting_information == BasicSupportingInformation::GROUP;
        if (playback.status != PageEntityStatus::AVAILABLE ||
            !media_group_source_available(playback.value.substr(0, HA_SHORT_STATE_MAX_LEN)) ||
            !available(members) || members.value.empty()) {
          if (show_count) result.sublabel = "--";
          return result;
        }
        if (!show_count) {
          result.on = media_group_has_multiple(card.entity, members.value);
          return result;
        }
        const auto count = media_group_member_count(card.entity, members.value);
        result.on = count > 1;
        const char* key = result.on ? "Speakers" : "Ungrouped";
        const auto* caption = translate ? translate(key) : nullptr;
        if (result.on) {
          std::snprintf(result.text, sizeof(result.text), "%u%s %s",
                        static_cast<unsigned>(std::min(count, MEDIA_GROUP_COUNT_LIMIT)),
                        count > MEDIA_GROUP_COUNT_LIMIT ? "+" : "", caption ? caption : key);
          result.formatted_sublabel = true;
        } else {
          result.sublabel = caption ? caption : key;
        }
        return result;
      }
      result.on = card.media.kind == MediaActionKind::CONTROL_MODAL && playing;
      result.media_volume = read_media_volume(state, handle, card.entity, card.media.volume_max);
      if (card.media.volume_number) {
        result.numeric = true;
        if (result.media_volume.known)
          std::snprintf(result.number, sizeof(result.number), "%u",
                        static_cast<unsigned>(result.media_volume.display));
        else
          std::strcpy(result.number, "--");
      }
    }
    if(card.kind==BasicCardKind::MEDIA_POSITION) {
      PageMediaPlaybackSnapshot progress;
      if(media_owner)media_owner->playback(handle,card.entity,progress);
      media::format_playback_time(progress.seconds,result.number,sizeof(result.number));
      result.numeric=true;result.fill_percent=progress.percent;
    }
    const bool playback_sublabel = card.supporting_information == BasicSupportingInformation::STATE;
    if (card.supporting_information == BasicSupportingInformation::TRACK_TITLE) {
      const auto title = find(state, handle, card.entity, "media_title");
      result.sublabel = "--";
      if (available(playback) && playback.value != "off" && available(title) &&
          media_owner && media_owner->current(handle, card.entity, "media_title")) {
        auto decoded = decode_html_entities_bounded(result.text, sizeof(result.text), title.value);
        result.formatted_sublabel =
            !media::normalize_media_display_text_bounded(result.text, sizeof(result.text), decoded).empty();
      }
    } else if (card.media.show_state || playback_sublabel) {
      const char *key=nullptr;
      if (playback.status != PageEntityStatus::AVAILABLE || playback.value.empty() ||
          playback.value == "unknown")
        key = "Unknown";
      else if (playback.value == "unavailable")
        key = "Unavailable";
      else if(playback.value=="playing")key="Playing";
      else if(playback.value=="paused")key="Paused";
      else if(playback.value=="idle")key="Idle";
      else if(playback.value=="off")key="Off";
      if (key) {
        const auto* translated = translate ? translate(key) : nullptr;
        (playback_sublabel ? result.sublabel : result.label) = translated ? translated : key;
      } else {
        format_sensor_text(result.text, sizeof(result.text), playback.value, HA_SHORT_STATE_MAX_LEN);
        result.formatted_sublabel = playback_sublabel;
        result.formatted_label = !playback_sublabel;
      }
    }
    return result;
  }
  if (card.kind == BasicCardKind::POWER) {
    using namespace power;
    const auto summary = card.power.summary;
    const bool compact = card.power.compact;
    const auto frame = [&](const char *name) { return energy_frame(state, handle, card.sensor, name); };
    result.label = card.label.empty() ? basic_card_default_label(card, translate) : card.label;
    if (compact && summary == SELF && result.label == "Self-sufficiency")
      result.label = espcontrol_i18n("Self-supply");
    result.numeric = true;
    std::strcpy(result.number, "--");
    if (summary <= BATTERY) {
      Reading soc;
      const auto flow = !card.sensor.empty() ? decode_live(frame("energy_live"), soc) :
          read_power_flow(state, handle, {{card.text_input, card.entity, card.text_output, card.text_input_2},
              {card.power.invert_grid, card.power.invert_battery}, card.power.installed});
      const auto reading = flow.nodes[summary];
      result.unit = format_watts(reading, result.number, sizeof(result.number));
      if (summary == HOME) {
        if (compact && (flow.grid_status == Status::IMPORTING || flow.grid_status == Status::EXPORTING))
          std::snprintf(result.text,sizeof(result.text),"%s",status_text(flow.grid_status));
        else flow.format_secondary(result.text, sizeof(result.text));
      }
      if (summary == GRID || summary == BATTERY) {
        const char *status = status_text(summary == GRID ? flow.grid_status : flow.battery_status);
        std::snprintf(result.text, sizeof(result.text), "%s", status);
        if (summary == BATTERY) {
          if (card.sensor.empty()) soc = read_power_measurement(state, handle, card.text_output_2, Node::BATTERY, true);
          if (soc.valid()) {
            if (reading.valid() && compact && flow.battery_status != Status::IDLE)
              std::snprintf(result.text, sizeof(result.text), "%s %s %s", result.number, result.unit.data(),
                  espcontrol_i18n(flow.battery_status == Status::CHARGING ? "in" : "out"));
            else if (reading.valid() && !compact)
              std::snprintf(result.text, sizeof(result.text), "%s · %s %s", status, result.number, result.unit.data());
            std::snprintf(result.number, sizeof(result.number), "%.0f", soc.value);
            result.unit = "%";
          }
        }
      }
      if (!card.sensor.empty() && (summary == SOLAR || (compact && summary == HOME) || !reading.valid())) {
        // A configured energy counter need not have a matching power meter.
        // Keep daily fallback readings visibly distinct from instantaneous W.
        const auto day = fields<10>(frame("energy_today"));
        const auto today = metric(day[summary == SOLAR ? 1 : summary == HOME ? 0 : summary == GRID ? 2 : 4]);
        if (today.valid() && !reading.valid() && !(summary == BATTERY && soc.valid())) {
          std::snprintf(result.number, sizeof(result.number), "%.2f", today.value);
          result.unit = "kWh";
          std::snprintf(result.text, sizeof(result.text), "%s", espcontrol_i18n(
              summary == GRID ? "Imported today" : summary == BATTERY ? "Charged today" : "Today"));
        } else if (today.valid() && (summary == SOLAR || summary == HOME)) {
          std::snprintf(result.text, sizeof(result.text), "%s %.1f kWh", espcontrol_i18n("Today"), today.value);
        }
      }
    } else if (summary == COST) {
      const auto money = fields<5>(frame("energy_cost"));
      const auto net = net_cost(money), previous = metric(money[4],true);
      if (net.valid()) {
        std::snprintf(result.number, sizeof(result.number), "%.2f", net.value);
        result.unit = money[0];
        if (previous.valid()) std::snprintf(result.text, sizeof(result.text), compact ? "%s %.2f" : "%s · %.2f",
            espcontrol_i18n("Yesterday"), previous.value);
      }
    } else {
      const size_t i = summary - SELF + 6;
      const auto reading = daily_metric(i, fields<10>(frame("energy_today"))[i]);
      if (reading.valid()) {
        std::snprintf(result.number, sizeof(result.number), summary == SELF || summary == WATER ? "%.0f" : "%.2f", reading.value);
        result.unit = summary == SELF ? "%" : summary == WATER ? "L" : summary == GAS ? "m³" : "kWh";
        std::snprintf(result.text, sizeof(result.text), "%s", espcontrol_i18n("Today"));
      }
    }
    result.formatted_sublabel = result.text[0] != 0;
    return result;
  }
  if (card.kind == BasicCardKind::FLIGHTS) {
    const auto count = find(state, handle, card.entity);
    // Flights use the count as the title, with the area or sensor name below it.
    result.label = available(count) && !count.value.empty() ? count.value.substr(0, 8) : std::string_view("--");
    result.sublabel = card.label;
    if (result.sublabel.empty() && !card.default_label_is_key) {
      const auto name = find(state, handle, card.entity, "friendly_name");
      if (available(name)) result.sublabel = name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN);
    }
    if (result.sublabel.empty()) result.sublabel = basic_card_default_label(card, translate);
    return result;
  }
  if (card.kind == BasicCardKind::WEATHER) {
    const auto primary = find(state, handle, card.entity);
    const auto report = [&](std::string_view entity, std::string_view attribute = {}) {
      const auto reading = find(state, handle, entity, attribute);
      return available(reading) ? reading.value : std::string_view{};
    };
    const auto label = [&](const char* key) {
      const auto* translated = translate ? translate(key) : nullptr;
      result.label = translated ? translated : key;
    };
    const auto mode = card.weather.mode;
    if (mode == BasicWeatherMode::CURRENT) {
      const auto text = card.entity.empty() ? std::string_view("cloudy")
                        : primary.status == PageEntityStatus::AVAILABLE ? primary.value
                        : std::string_view("unavailable");
      const auto condition = weather::condition_text(text, result.text, sizeof(result.text));
      result.weather_condition = condition.index;
      result.formatted_label = condition.label == nullptr;
      if (condition.label) label(condition.label);
      using Detail = BasicSupportingInformation;
      const auto detail = card.supporting_information;
      const bool humidity = detail == Detail::HUMIDITY;
      if (!humidity && detail != Detail::TEMPERATURE && detail != Detail::APPARENT_TEMPERATURE)
        return result;
      const char* attribute = humidity ? "humidity" : detail == Detail::APPARENT_TEMPERATURE
                                                        ? "apparent_temperature" : "temperature";
      double reading = available(primary) ? weather_reading::value(report(card.entity, attribute)) : NAN;
      if (humidity && reading > 100) reading = NAN;
      char buffer[40];
      const auto amount = weather_reading::format_amount(buffer, reading, !humidity);
      const auto suffix = amount == "--" ? std::string_view{} : humidity ? std::string_view("%")
                            : report(card.entity, "temperature_unit").substr(0, 16);
      auto write_reading = [&](auto& output) {
        std::snprintf(output, sizeof(output), "%.*s%s%.*s", static_cast<int>(amount.size()), amount.data(),
                      suffix.empty() ? "" : " ", static_cast<int>(suffix.size()), suffix.empty() ? "" : suffix.data());
      };
      if (result.formatted_label) write_reading(result.number);
      else write_reading(result.text);
      result.formatted_sublabel = true;
      return result;
    }
    result.numeric = true;
    std::string reading = "--";
    if (mode == BasicWeatherMode::WIND) {
      const auto speed_entity = card.weather.provider ? card.entity : card.sensor;
      if (!card.weather.provider || available(primary)) {
        result.wind_direction = wind::direction(std::string(report(card.entity, card.weather.provider ? "wind_bearing" : "")));
        reading = wind::speed(std::string(report(speed_entity, card.weather.provider ? "wind_speed" : "")));
        result.unit = report(speed_entity, card.weather.provider ? "wind_speed_unit" : "unit_of_measurement");
      }
      label(wind::label(result.wind_direction));
    } else {
      const char* value_key = "", *unit_key = "", *label_key = "";
      switch (mode) {
        case BasicWeatherMode::RAINFALL: label_key = "Rainfall"; break;
        case BasicWeatherMode::PRESSURE: value_key = "pressure"; unit_key = "pressure_unit"; label_key = "Air Pressure"; break;
        case BasicWeatherMode::HUMIDITY: value_key = "humidity"; label_key = "Humidity"; break;
        case BasicWeatherMode::VISIBILITY: value_key = "visibility"; unit_key = "visibility_unit"; label_key = "Visibility"; break;
        case BasicWeatherMode::TEMPERATURE: value_key = "temperature"; unit_key = "temperature_unit"; label_key = "Currently"; break;
        default: break;
      }
      label(label_key);
      if (!card.weather.provider || available(primary)) {
        const auto text = report(card.entity, card.weather.provider ? value_key : "");
        double amount = weather_reading::value(text);
        if (mode == BasicWeatherMode::HUMIDITY && amount > 100) amount = NAN;
        reading = weather_reading::amount(amount, "", mode == BasicWeatherMode::TEMPERATURE);
        if (mode == BasicWeatherMode::HUMIDITY) {
          result.unit = card.weather.provider ? std::string_view("%") : report(card.entity, "unit_of_measurement");
          if (result.unit.empty()) result.unit = "%";
        } else if (mode == BasicWeatherMode::RAINFALL && !card.unit.empty()) {
          result.unit = card.unit;
        } else {
          result.unit = report(card.entity, card.weather.provider ? unit_key : "unit_of_measurement");
        }
      }
    }
    if (reading == "--") result.unit = {};
    std::snprintf(result.number, sizeof(result.number), "%s", reading.c_str());
    return result;
  }
  if(card.kind==BasicCardKind::CLIMATE) {
    auto options = card.climate;
    if (options.label == ClimateCardLabel::LABEL)
      options.label = options.number == ClimateCardNumber::ACTUAL ? ClimateCardLabel::TARGET
                                                                  : ClimateCardLabel::STATUS;
    if ((options.label == ClimateCardLabel::ACTUAL && options.number == ClimateCardNumber::ACTUAL) ||
        (options.label == ClimateCardLabel::TARGET && options.number == ClimateCardNumber::TARGET))
      options.label = ClimateCardLabel::STATUS;
    const auto climate = read_climate_card(card.entity, card.label, options, handle, state, temperature_unit, translate);
    result.on = climate.active;
    result.climate_icon_on = climate.icon_on;
    result.numeric = climate.number;
    result.unit = climate.unit;
    result.label = card.label;
    if (result.label.empty()) {
      const auto* caption = translate ? translate("Climate") : nullptr;
      result.label = caption ? caption : "Climate";
    }
    std::memcpy(result.number, climate.value, sizeof(result.number));
    if (options.label == ClimateCardLabel::OFF) return result;
    result.formatted_sublabel = true;
    if (options.label == ClimateCardLabel::ACTUAL || options.label == ClimateCardLabel::TARGET) {
      const auto* key = options.label == ClimateCardLabel::ACTUAL ? "Actual" : "Target";
      const auto* caption = translate ? translate(key) : nullptr;
      std::snprintf(result.text, sizeof(result.text), "%s %.*s", caption ? caption : key,
                    static_cast<int>(sizeof(climate.value) + temperature_unit.size()), climate.label);
    } else {
      std::memcpy(result.text, climate.label, sizeof(result.text));
    }
    return result;
  }
  result.label=card.label;result.unit=card.unit;
  const bool folder_number=card.folder_mode==BasicFolderMode::NUMBER,folder_text=card.folder_mode==BasicFolderMode::TEXT;
  const bool action=card.kind==BasicCardKind::ACTION;
  const bool action_number=action&&card.action_display==BasicActionDisplay::NUMBER;
  const bool sensor=action||card.kind==BasicCardKind::STATUS||folder_number||folder_text||card.kind==BasicCardKind::NUMBER||card.kind==BasicCardKind::ICON||card.kind==BasicCardKind::TEXT||card.kind==BasicCardKind::DURATION;
  const auto source=sensor?card.sensor:card.kind==BasicCardKind::FOLDER&&card.folder_mode==BasicFolderMode::NONE?std::string_view{}:card.entity;
  const auto primary=action?(card.active_color?state.dependency(handle,0):PageEntityValue{}):find(state,handle,source);
  result.on=available(primary)&&on(primary.value);
  if (!card.color_rules.empty()) {
    const auto source_state = card.color_source().empty() ? primary : find(state, handle, card.color_source());
    const SensorColorState color_state(source_state.value, !available(source_state));
    auto rules = card.color_rules;
    while (rules.size() >= sizeof(PreparedSensorColorRule)) {
      PreparedSensorColorRule record{};
      std::memcpy(&record, rules.data(), sizeof(record));
      rules.remove_prefix(sizeof(record));
      if (record.state_size > rules.size()) break;
      result.sensor_color = color_state.match(record.condition, record.color, record.value,
                                              record.upper, rules.substr(0, record.state_size));
      if (result.sensor_color) break;
      rules.remove_prefix(record.state_size);
    }
  }
  if ((card.kind == BasicCardKind::LIGHT || card.kind == BasicCardKind::FAN_CONTROL) &&
      card.supporting_information != BasicSupportingInformation::OFF) {
    if (!available(primary) || primary.value.empty() || !result.on) {
      const char* key = !available(primary) || primary.value.empty() ? "Unavailable" : "Off";
      const auto* caption = translate ? translate(key) : nullptr;
      result.sublabel = caption ? caption : key;
    } else if (card.supporting_information == BasicSupportingInformation::POWER) {
      const auto* caption = translate ? translate("On") : nullptr;
      result.sublabel = caption ? caption : "On";
    } else {
      const auto mode = card.supporting_information;
      const char* attribute = mode == BasicSupportingInformation::BRIGHTNESS ? "brightness"
                            : mode == BasicSupportingInformation::TEMPERATURE ? "color_temp_kelvin"
                            : mode == BasicSupportingInformation::SPEED ? "percentage" : "preset_mode";
      const auto reading = find(state, handle, card.entity, attribute);
      result.sublabel = "--";
      if (available(reading) && !reading.value.empty()) {
        if (mode == BasicSupportingInformation::PRESET) {
          format_fan_mode_text(result.text, sizeof(result.text), reading.value);
          result.formatted_sublabel = true;
        } else if (mode == BasicSupportingInformation::TEMPERATURE) {
          int kelvin;
          const auto color_mode = find(state, handle, card.entity, "color_mode");
          const bool reports_kelvin = !available(color_mode) || color_mode.value.empty() || color_mode.value == "color_temp";
          if (reports_kelvin && parse_light_temperature_state(reading.value, kelvin) && kelvin > 0) {
            std::snprintf(result.text, sizeof(result.text), "%d K", kelvin);
            result.formatted_sublabel = true;
          }
        } else {
          uint8_t percent;
          const auto kind = mode == BasicSupportingInformation::BRIGHTNESS ? PagePercentSliderKind::LIGHT
                                                                            : PagePercentSliderKind::FAN;
          if (parse_percent_slider_level(kind, reading.value, percent)) {
            std::snprintf(result.text, sizeof(result.text), "%u%%", static_cast<unsigned>(percent));
            result.formatted_sublabel = true;
          }
        }
      }
    }
  }
  if(card.kind==BasicCardKind::COVER) {
    std::optional<uint8_t> percent;
    for (size_t ordinal = 0; ordinal < state.dependency_count(handle); ++ordinal) {
      const auto value = state.dependency(handle, ordinal);
      if (value.entity == card.entity && value.attribute == "current_position") {
        percent = state.last_percent(handle, ordinal);
        break;
      }
    }
    if (!card.hide_sublabel) {
      if (percent && available(primary)) {
        format_cover_sublabel(result.text, sizeof(result.text), *percent, false, translate);
        result.formatted_sublabel = true;
      } else {
        result.sublabel = "--";
      }
    }
    if(percent) {result.on=*percent>0;result.fill_percent=100-*percent;}
    else {
      result.on=available(primary)&&(equal_state(primary.value,"open")||equal_state(primary.value,"opening"));
      result.fill_percent=available(primary)&&(equal_state(primary.value,"closed")||equal_state(primary.value,"closing"))?100:0;
    }
  }
  if (card.kind == BasicCardKind::STATUS) {
    const bool known = available(primary) && !equal_state(primary.value, {}) &&
        !equal_state(primary.value, "unknown") && !equal_state(primary.value, "unavailable");
    if (card.presence && known) result.on |= equal_state(primary.value, "detected");
    if (card.show_status) {
      const char* key = !known ? "Unavailable" : card.presence ? (result.on ? "Detected" : "Clear")
                                                              : (result.on ? "Open" : "Closed");
      const auto* caption = translate ? translate(key) : nullptr;
      result.sublabel = caption ? caption : key;
    }
  }
  if(action_number)result.on=false;
  if(card.kind==BasicCardKind::FOLDER) {
    result.on=card.folder_mode==BasicFolderMode::ENTITY||card.folder_mode==BasicFolderMode::CLIMATE||card.folder_mode==BasicFolderMode::MOWER?
      read_basic_indicator(handle,card.entity,state,card.folder_mode):false;
  }
  if(!action&&result.label.empty()&&!source.empty()) {
    const auto friendly=find(state,handle,source,"friendly_name");
    if(friendly.status==PageEntityStatus::AVAILABLE)result.label=friendly.value.substr(0,HA_FRIENDLY_NAME_MAX_LEN);
  }
  if(result.label.empty()&&card.default_label) {
    result.label=basic_card_default_label(card,translate);
  }
  const auto text_value=[&](const PageEntityValue &value,bool mapping) {
    result.unit={};
    if(value.status!=PageEntityStatus::AVAILABLE){result.label="--";return;}
    if(mapping) {
      const auto normalized=trim(value.value.substr(0,HA_TEXT_SENSOR_STATE_MAX_LEN));
      const auto equal=[normalized](std::string_view expected) {
        if(expected.empty()||expected.size()!=normalized.size())return false;
        for(size_t i=0;i<expected.size();++i)if(std::tolower(static_cast<unsigned char>(normalized[i]))!=expected[i])return false;
        return true;
      };
      if(equal(card.text_input)){result.label=card.text_output;return;}
      if(equal(card.text_input_2)){result.label=card.text_output_2;return;}
    }
    format_sensor_text(result.text, sizeof(result.text), value.value, HA_TEXT_SENSOR_STATE_MAX_LEN,
                       card.kind == BasicCardKind::TEXT && card.escaped_newlines);
    result.formatted_label = true;
  };
  if(action&&card.action_display==BasicActionDisplay::TEXT) {
    result.unit={};
    if(primary.status!=PageEntityStatus::AVAILABLE)result.label="--";
    else {format_sensor_text(result.text,sizeof(result.text),primary.value,HA_STATE_TEXT_MAX_LEN);result.formatted_label=true;}
    return result;
  }
  if (card.folder_mode == BasicFolderMode::ALARM || card.folder_mode == BasicFolderMode::STATUS ||
      card.folder_mode == BasicFolderMode::MOWER) {
    text_value(primary, false);
    result.on |= available(primary) && on(primary.value);
    if (card.folder_mode == BasicFolderMode::ALARM && primary.status == PageEntityStatus::AVAILABLE) {
      result.on |= alarm::active(primary.value) || primary.value == "triggered";
      if (const auto *caption = alarm::state_label(primary.value)) {
        const auto *localized = translate ? translate(caption) : nullptr;
        result.label = localized ? localized : caption;
        result.formatted_label = false;
      }
    }
    if (card.shows_alarm_subpage_icon()) {
      const auto mode = find(state, handle, card.entity, "arm_mode");
      result.alarm.dynamic_icon =
          primary.status == PageEntityStatus::AVAILABLE || mode.status == PageEntityStatus::AVAILABLE;
      result.alarm.glyph = alarm_card_glyph(primary.value, mode.value);
    }
    return result;
  }
  if(card.kind==BasicCardKind::TEXT||folder_text){text_value(primary,!folder_text);return result;}
  if(card.kind==BasicCardKind::TOGGLE&&card.text_overlay) {
    result.unit={};if(result.on)text_value(find(state,handle,card.sensor),false);return result;
  }
  if(card.kind==BasicCardKind::DURATION) {
    result.unit={};
    const auto unit=card.time_unit.empty()?find(state,handle,card.sensor,"unit_of_measurement"):PageEntityValue{};
    if(available(primary)&&primary.value.size()<=HA_TEXT_SENSOR_STATE_MAX_LEN&&(!card.time_unit.empty()||unit.status==PageEntityStatus::AVAILABLE)) {
      char input[HA_TEXT_SENSOR_STATE_MAX_LEN+1];std::memcpy(input,primary.value.data(),primary.value.size());input[primary.value.size()]='\0';
      char *end=nullptr;const auto value=std::strtod(input,&end);
      if(end==input)return result;
      while(end<input+primary.value.size()&&std::isspace(static_cast<unsigned char>(*end)))++end;
      if(end!=input&&end==input+primary.value.size())result.numeric=format_duration_value(result.number,sizeof(result.number),value,card.time_unit.empty()?unit.value:card.time_unit,duration_components);
    }
    return result;
  }
  if (card.folder_mode == BasicFolderMode::POSITION) {
    const auto position = card.entity.substr(0, 6) == "cover."
        ? find(state, handle, card.entity, "current_position") : primary;
    result.numeric = true;
    uint8_t percent;
    if (available(primary) && available(position) && parse_bounded_percent(position.value, percent))
      std::snprintf(result.number, sizeof(result.number), "%u", percent);
    else
      std::snprintf(result.number, sizeof(result.number), "--");
    return result;
  }
  const auto number=action_number||card.kind==BasicCardKind::NUMBER||folder_number?primary:find(state,handle,card.sensor);
  if((action_number||folder_number||card.kind==BasicCardKind::NUMBER || (card.kind==BasicCardKind::TOGGLE&&!card.sensor.empty()))&&available(number)) {
    // Packed cache views have no trailing NUL. Never pass their data() directly
    // to strtof, and reject oversized input instead of reading its neighbour.
    char text[HA_TEXT_SENSOR_STATE_MAX_LEN+1];
    if(number.value.size()<=sizeof(text)-1) {
      std::memcpy(text,number.value.data(),number.value.size());text[number.value.size()]='\0';
      char *end=nullptr;const float value=std::strtof(text,&end);
      if(end!=text&&std::isfinite(value)) {
        // Keep the existing formatter's fast integer path and rounding for
        // normal values. A bounded float fallback handles its former overflow.
        const int precision=std::min<int>(card.precision,3);
        int scale=1;for(uint8_t i=0;i<precision;++i)scale*=10;
        const float rounded=std::fabs(value)*scale+0.5f;
        if(static_cast<double>(rounded)<2147483648.0) {
          const int scaled=static_cast<int>(rounded),whole=scaled/scale,fraction=scaled%scale;
          const char *sign=value<0?"-":"";
          if(precision==0)std::snprintf(result.number,sizeof(result.number),"%s%d",sign,whole);
          else std::snprintf(result.number,sizeof(result.number),"%s%d.%0*d",sign,whole,precision,fraction);
        } else std::snprintf(result.number,sizeof(result.number),"%.*f",precision,static_cast<double>(value));
        result.numeric=true;
        if(action_number)result.on=value>0;
        if(card.kind==BasicCardKind::NUMBER&&card.active_color&&value>0)result.on=true;
      }
    }
  }
  if(!result.numeric)result.unit={};
  return result;
}

namespace {
const char* media_shortcut_source_label(std::string_view id) {
  id = media::playlist_trim(id);
  const auto scheme_end = id.find(':');
  if (scheme_end == std::string_view::npos) return nullptr;
  const auto scheme = id.substr(0, scheme_end);
  using media::playlist_equal;
  if (playlist_equal(scheme, "spotify")) return "Spotify";
  if (playlist_equal(scheme, "apple_music")) return "Apple Music";
  if (playlist_equal(scheme, "youtube_music")) return "YouTube Music";
  if (playlist_equal(scheme, "plex")) return "Plex";
  if (playlist_equal(scheme, "jellyfin")) return "Jellyfin";
  if (playlist_equal(scheme, "media-source")) return "Media Source";
  if ((playlist_equal(scheme, "http") || playlist_equal(scheme, "https")) &&
      id.substr(scheme_end, 3) == "://") {
    const auto url = id.substr(scheme_end + 3);
    const auto host = url.substr(0, url.find_first_of("/?#"));
    if (playlist_equal(host, "open.spotify.com")) return "Spotify";
    if (playlist_equal(host, "music.apple.com")) return "Apple Music";
    if (playlist_equal(host, "music.youtube.com")) return "YouTube Music";
    if (!host.empty()) return "Web URL";
  }
  return nullptr;
}

const char* media_shortcut_type_label(std::string_view type) {
  static constexpr std::pair<std::string_view, const char*> labels[]{
      {"playlist", "Playlist"}, {"music", "Music"}, {"album", "Album"},
      {"artist", "Artist"}, {"track", "Track"}, {"channel", "Channel"},
      {"episode", "Episode"}, {"podcast", "Podcast"}, {"tvshow", "TV Show"},
      {"video", "Video"}, {"movie", "Movie"}, {"app", "App"}, {"url", "URL"},
  };
  for (const auto& [id, caption] : labels)
    if (media::playlist_equal(id, type)) return caption;
  return nullptr;
}

std::string_view clean_media_shortcut_label(char* output, size_t capacity, std::string_view label) {
  const auto text = decode_html_entities_bounded(output, capacity, label);
  return media::normalize_media_display_text_bounded(output, capacity, text);
}

void apply_card_supporting_information(BasicCardState& result, const BasicCardDefinition& card,
                                       ConfigurationHandle handle, PageEntityStateRuntime& state,
                                       PageCardTranslate translate, bool screen_locked) {
  using Detail = BasicSupportingInformation;
  const auto detail = card.supporting_information;
  const auto kind = card.kind;
  const auto translated = [translate](const char* key) {
    const auto* caption = translate ? translate(key) : nullptr;
    return caption ? caption : key;
  };
  const auto format_reading = [&](std::string_view reading) {
    if (reading.empty()) {
      result.sublabel = "--";
      result.formatted_sublabel = false;
    } else {
      format_sensor_text(result.text, sizeof(result.text), reading, HA_SHORT_STATE_MAX_LEN);
      result.formatted_sublabel = true;
    }
  };
  const auto stable_title = [&](std::string_view entity, const char* fallback) {
    result.formatted_label = false;
    result.label = card.label;
    if (!result.label.empty()) return;
    const auto name = find(state, handle, entity, "friendly_name");
    result.label = available(name) && !name.value.empty()
                       ? name.value.substr(0, HA_FRIENDLY_NAME_MAX_LEN)
                       : card.default_label ? basic_card_default_label(card, translate) : translated(fallback);
  };
  if (detail == Detail::HIDE) {
    result.sublabel = {};
    result.formatted_sublabel = false;
  } else if (detail == Detail::MEDIA_PLAYER) {
    constexpr std::string_view domain = "media_player.";
    const auto object_id = card.entity.substr(card.entity.substr(0, domain.size()) == domain ? domain.size() : 0);
    auto label = media::normalize_media_display_text_bounded(result.text, sizeof(result.text),
                                                           card.media_shortcut_caption());
    if (label.empty()) {
      const auto friendly = find(state, handle, card.entity, "friendly_name");
      if (available(friendly))
        label = clean_media_shortcut_label(result.text, sizeof(result.text), friendly.value);
      if (label.empty() || label.substr(0, domain.size()) == domain ||
          media::playlist_equal(label, object_id) || media::playlist_equal(label, "unknown") ||
          media::playlist_equal(label, "unavailable") || media::playlist_equal(label, "none") ||
          media::playlist_equal(label, "null"))
        label = {result.text, format_sensor_text(result.text, sizeof(result.text), object_id)};
    }
    result.formatted_sublabel = !label.empty();
    if (!result.formatted_sublabel) result.sublabel = "—";
  } else if (detail == Detail::MEDIA_SOURCE) {
    if (const auto* caption = media_shortcut_source_label(card.media.playlist_id)) {
      result.sublabel = translated(caption);
    } else {
      result.formatted_sublabel = !media::normalize_media_display_text_bounded(
          result.text, sizeof(result.text), card.media_shortcut_caption()).empty();
      if (!result.formatted_sublabel)
        result.sublabel = card.media.playlist_id.empty() ? "—" : translated("Custom");
    }
  } else if (detail == Detail::MEDIA_TYPE) {
    const auto type = media::playlist_trim(card.media.playlist_type);
    if (const auto* caption = media_shortcut_type_label(type)) {
      result.sublabel = translated(caption);
    } else {
      result.formatted_sublabel = format_sensor_text(result.text, sizeof(result.text), type) > 0;
      if (!result.formatted_sublabel) result.sublabel = "—";
    }
  } else if (detail == Detail::READING) {
    if (kind == BasicCardKind::TOGGLE && !result.on) return;
    const bool raw_reading = kind == BasicCardKind::ICON ||
        (kind == BasicCardKind::ACTION && card.action_display == BasicActionDisplay::ICON);
    const bool numeric_reading = kind == BasicCardKind::NUMBER || kind == BasicCardKind::DURATION ||
        kind == BasicCardKind::LOCAL_NUMBER || card.folder_mode == BasicFolderMode::NUMBER ||
        card.action_display == BasicActionDisplay::NUMBER || (kind == BasicCardKind::TOGGLE && !card.text_overlay);
    if (raw_reading) {
      const auto value = kind == BasicCardKind::ACTION ? state.dependency(handle, 0) : find(state, handle, card.sensor);
      format_reading(available(value) ? value.value : std::string_view{});
    } else if (numeric_reading) {
      if (result.numeric && *result.number) {
        const auto unit = result.unit.substr(0, HA_SHORT_STATE_MAX_LEN);
        std::snprintf(result.text, sizeof(result.text), "%s%s%.*s", result.number, unit.empty() ? "" : " ",
                      static_cast<int>(unit.size()), unit.empty() ? "" : unit.data());
        result.formatted_sublabel = true;
      } else {
        result.sublabel = "--";
      }
      result.numeric = false;
      result.unit = {};
    } else if (result.formatted_label) {
      result.formatted_sublabel = true;
    } else {
      result.sublabel = result.label.empty() ? std::string_view("--") : result.label;
    }
    const auto source = kind == BasicCardKind::TOGGLE || kind == BasicCardKind::ACTION ? card.entity : card.sensor;
    stable_title(source, kind == BasicCardKind::FOLDER ? "Subpage" : kind == BasicCardKind::ACTION ? "Action" : "Sensor");
  } else if (detail == Detail::STATUS) {
    if (kind == BasicCardKind::TIMER || kind == BasicCardKind::FAN_SWITCH ||
        kind == BasicCardKind::FAN_OSCILLATE || kind == BasicCardKind::FAN_DIRECTION) return;
    if (kind == BasicCardKind::SCREEN_LOCK) {
      result.label = translated("Screen Lock");
      result.sublabel = translated(screen_locked ? "Locked" : "Unlocked");
      return;
    }
    if (kind == BasicCardKind::LOCAL_RELAY) {
      result.sublabel = translated(result.on ? "On" : "Off");
      return;
    }
    if (kind == BasicCardKind::ALARM) {
      const auto& history = result.alarm.history;
      result.sublabel = history.available && history.status_known
                            ? alarm_card_visible_caption(history.status) : translated("Unavailable");
      return;
    }
    if (kind == BasicCardKind::COVER && card.hide_sublabel) return;
    if (kind == BasicCardKind::ACCESS) {
      const auto& history = result.access.history;
      result.sublabel = history.available && !history.status.empty() ? history.status : translated("Unavailable");
      return;
    }
    if (kind == BasicCardKind::CLEANING && card.cleaning.mode == cleaning::Mode::STATUS) return;
    const bool cover_status = kind == BasicCardKind::COVER || kind == BasicCardKind::COVER_TOGGLE ||
                              kind == BasicCardKind::COVER_COMMAND;
    const auto primary = find(state, handle, card.entity);
    if (!available(primary) || primary.value.empty()) {
      result.sublabel = translated("Unavailable");
      result.formatted_sublabel = false;
    } else if (kind == BasicCardKind::TOGGLE) {
      result.sublabel = translated(result.on ? "On" : "Off");
    } else if (kind == BasicCardKind::CLEANING) {
      const auto* caption = cleaning::state_label(primary.value, card.cleaning.mower);
      result.sublabel = translated(caption ? caption : "Unknown");
    } else {
      const char* cover_caption = nullptr;
      if (cover_status) {
        for (const auto& [report, caption] : {
               std::pair{"open", "Open"}, {"opening", "Opening"}, {"closed", "Closed"}, {"closing", "Closing"}}) {
          if (equal_state(primary.value, report)) {
            cover_caption = caption;
            break;
          }
        }
      }
      if (cover_caption) {
        result.sublabel = translated(cover_caption);
        result.formatted_sublabel = false;
      } else {
        format_reading(primary.value);
      }
    }
    stable_title(card.entity, cover_status ? "Cover" : "Status");
  } else if (detail == Detail::POSITION || detail == Detail::TILT) {
    if (kind == BasicCardKind::COVER && card.hide_sublabel) return;
    const auto primary = find(state, handle, card.entity);
    const bool tilt = detail == Detail::TILT;
    const auto reading = find(state, handle, card.entity, tilt ? "current_tilt_position" : "current_position");
    uint8_t percent;
    result.formatted_sublabel = available(primary) && available(reading) &&
        parse_percent_slider_level(tilt ? PagePercentSliderKind::COVER_TILT : PagePercentSliderKind::COVER_POSITION,
                                   reading.value, percent);
    if (result.formatted_sublabel)
      format_cover_sublabel(result.text, sizeof(result.text), percent, tilt, translate);
    else
      result.sublabel = "--";
    stable_title(card.entity, "Cover");
  } else if (detail == Detail::BATTERY) {
    const auto battery = card.time_unit.empty() ? PageEntityValue{} : find(state, handle, card.time_unit);
    uint8_t percent;
    const auto reading = [&](const PageEntityValue& value) {
      return available(value) && parse_percent_slider_level(PagePercentSliderKind::FAN, value.value, percent);
    };
    if (reading(battery) || reading(find(state, handle, card.entity, "battery_level"))) {
      std::snprintf(result.text, sizeof(result.text), "%u%%", static_cast<unsigned>(percent));
      result.formatted_sublabel = true;
    } else {
      result.sublabel = "--";
      result.formatted_sublabel = false;
    }
  } else if (kind == BasicCardKind::CLIMATE &&
             (detail == Detail::FAN_MODE || detail == Detail::PRESET)) {
    const auto reading = find(state, handle, card.entity, detail == Detail::FAN_MODE ? "fan_mode" : "preset_mode");
    const auto primary = find(state, handle, card.entity);
    format_reading(available(primary) && available(reading) ? reading.value : std::string_view{});
    if (result.formatted_sublabel) {
      const char* caption = translated(result.text);
      if (caption != result.text) std::snprintf(result.text, sizeof(result.text), "%s", caption);
    }
  }
}
}  // namespace

BasicCardState read_basic_card(
    const BasicCardDefinition& card, ConfigurationHandle handle, PageEntityStateRuntime& state,
    int duration_components, std::string_view temperature_unit, PageCardTranslate translate,
    PageMediaStateRuntime* media_owner, PageLocalSensorRuntime* local, PageLocalRelayRuntime* relay,
    PageFanStatusRuntime* fan_status, PagePercentSliderRuntime* percent_slider,
    PageNumberSliderRuntime* number_slider, PageLightTemperatureRuntime* temperature, PageTimerRuntime* timer,
    PageCoverToggleRuntime* cover_toggle, PageAccessStateRuntime* access, PageCalendarRuntime* calendar,
    PageTimezoneRuntime* timezone, PageAlarmStateRuntime* alarm_owner, bool screen_locked) {
  auto result = read_basic_card_base(card, handle, state, duration_components, temperature_unit, translate,
                                     media_owner, local, relay, fan_status, percent_slider, number_slider,
                                     temperature, timer, cover_toggle, access, calendar, timezone,
                                     alarm_owner, screen_locked);
  if (card.supporting_information != BasicSupportingInformation::OFF)
    apply_card_supporting_information(result, card, handle, state, translate, screen_locked);
  return result;
}

}  // namespace espcontrol::pages
