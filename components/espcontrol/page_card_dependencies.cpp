#include "page_card_dependencies.h"

#include <initializer_list>
#include <string>

#include "button_grid_subpage_parser.h"
#include "guest_wifi_state.h"
#include "media_group_discovery.h"
#include "page_modal_admission.h"
#include "power_card_config.h"
#include "wifi_qr_codec.h"

namespace espcontrol::pages {
namespace {
using Driver = card_runtime::CardDriverId;
using Type = card_runtime::CardTypeId;
ParsedCfg configuration(const PageStore &store, const CardDefinition &card) {
  ParsedCfg result;
  result.entity = store.field(card, CardField::ENTITY);
  result.label = store.field(card, CardField::LABEL);
  result.icon = store.field(card, CardField::ICON);
  result.icon_on = store.field(card, CardField::ICON_ON);
  result.sensor = store.field(card, CardField::SENSOR);
  result.unit = store.field(card, CardField::UNIT);
  result.type = store.field(card, CardField::TYPE);
  result.precision = store.field(card, CardField::PRECISION);
  result.options = store.field(card, CardField::OPTIONS);
  return result;
}
bool starts(const std::string &value, const char *prefix) { return value.rfind(prefix, 0) == 0; }
class CardEmitter {
 public:
  CardEmitter(PageDependencySink &sink, CardId card, bool low_heap_media)
      : sink_(sink), card_(card), low_heap_media_(low_heap_media) {}
  bool pair(const std::string &entity, const char *attribute = "") {
    return entity.empty() || sink_.add(card_, entity, attribute);
  }
  bool attributes(const std::string &entity, std::initializer_list<const char *> names) {
    for (const char *name : names) if (!pair(entity, name)) return false;
    return true;
  }
  bool friendly(const ParsedCfg &config, const std::string &entity) {
    return !config.label.empty() || pair(entity, "friendly_name");
  }
  bool progress(const std::string &entity) {
    return attributes(entity, {"media_duration", "media_position", "media_position_updated_at", "media_content_id"});
  }
  bool content(const std::string &entity) {
    return attributes(entity, {"media_content_type", "media_content_id"});
  }
  bool metadata(const std::string &entity) {
    return attributes(entity, {"media_title", "media_artist", "source"});
  }
  bool artwork(const std::string &entity) {
    return attributes(entity, {"entity_picture", "entity_picture_local", "access_token"});
  }
  bool media_control(const ParsedCfg &config, const std::string &entity) {
    if (entity.empty()) return true;
    if (!pair(entity) || !content(entity) || !metadata(entity) ||
        !attributes(entity, {"volume_level", "supported_features", "shuffle", "repeat", "group_members"})) return false;
    const auto decoded = media::decode_config_v1(config);
    if (!pair(decoded.power_entity)) return false;
    const std::string discovery = media_group_discovery_entity(media_speaker_group_entity(config));
    if (!pair(discovery, media_group_discovery_attribute(discovery))) return false;
    return low_heap_media_ || (progress(entity) && pair(entity, "friendly_name"));
  }
  bool cover_art(const ParsedCfg &config) {
    if (!media_control(config,config.entity) || !content(config.entity) || !metadata(config.entity) ||
        !progress(config.entity) || !pair(config.entity,"source") || !artwork(config.entity)) return false;
    const std::string secondary=media_cover_art_secondary_entity(config);
    return secondary.empty() || secondary==config.entity ||
        (media_control(config,secondary) && content(secondary) && metadata(secondary) && progress(secondary) &&
         pair(secondary,"source") && artwork(secondary));
  }
  bool slider(const ParsedCfg &config, bool tilt) {
    if (!pair(config.entity) || !friendly(config, config.entity)) return false;
    if (starts(config.entity,"number.") || starts(config.entity,"input_number."))
      return attributes(config.entity,{"min","max","step","unit_of_measurement"});
    if (starts(config.entity,"cover.")) return pair(config.entity,tilt ? "current_tilt_position" : "current_position");
    if (starts(config.entity,"fan.")) return pair(config.entity,"percentage");
    if (starts(config.entity,"light.")) return pair(config.entity,"brightness");
    return true;
  }
  bool fan(const ParsedCfg &config) {
    if (config.entity.empty()) return true;
    if (!pair(config.entity) || !attributes(config.entity, {"friendly_name", "supported_features", "percentage",
          "percentage_step", "oscillating", "direction", "preset_mode", "preset_modes"})) return false;
    return pair(cfg_option_value(config.options, FAN_LIGHT_ENTITY_OPTION));
  }
  bool emit(const ParsedCfg &config, bool in_subpage, bool aggregate_parent) {
    const auto context = cards::context_for(config.type, config.sensor,
        in_subpage ? cards::Surface::SUBPAGE : cards::Surface::MAIN_GRID);
    // The renderer shows unknown cards as inert placeholders.
    if (!context.known) return true;
    if (in_subpage && !context.allow_in_subpage) return false;
    if (context.family == cards::Family::MEDIA && config.entity.empty()) return true;
    const auto detail = additional_card_supporting_information(config.type, config.sensor, config.precision, config.options);
    if (action_card_option_select(config) || context.runtime.driver == Driver::OPTION_SELECT)
      return pair(config.entity) && pair(config.entity,"options") && friendly(config,config.entity);
    switch (context.runtime.driver) {
      case Driver::TOGGLE:
        return config.entity.empty() || (pair(config.entity) && friendly(config,config.entity) && pair(config.sensor));
      case Driver::ACTION: {
        const auto state = action_card_state_entity(config);
        const auto colors = action_card_color_rules(config, state);
        return pair(state) && (colors.entity == state || pair(colors.entity));
      }
      case Driver::ALARM:
        return pair(config.entity) && attributes(config.entity, {"arm_mode", "delay", "code_arm_required", "code_format"}) &&
               friendly(config, config.entity);
      case Driver::ALARM_ACTION:
        return pair(config.entity) && attributes(config.entity, {"arm_mode", "delay", "code_arm_required", "code_format"});
      case Driver::DATE_TIME:
        return context.runtime.type != Type::CALENDAR || pair(config.entity.empty() ? "sensor.date" : config.entity);
      case Driver::CLIMATE:
        // Reserve every optional field which capability changes can expose.
        // This prevents a later tab/menu selection from allocating channels.
        return pair(config.entity) && attributes(config.entity, {"friendly_name", "hvac_action", "supported_features",
            "current_temperature", "temperature", "target_temp_low", "target_temp_high", "min_temp", "max_temp",
            "target_temp_step", "hvac_modes", "fan_modes", "swing_modes", "swing_horizontal_modes", "preset_modes",
            "preset_mode", "fan_mode", "swing_mode", "swing_horizontal_mode"});
      case Driver::COVER_MODAL:
        return pair(config.entity) && attributes(config.entity,
            {"current_position","current_tilt_position","supported_features"}) && friendly(config,config.entity);
      case Driver::COVER_POSITION:
      case Driver::COVER_TILT:
      case Driver::COVER:
        return slider(config,context.runtime.driver == Driver::COVER_TILT);
      case Driver::COVER_TOGGLE:
        return pair(config.entity) && friendly(config,config.entity) &&
               (detail != "position" || pair(config.entity, "current_position"));
      case Driver::COVER_COMMAND:
        return pair(config.entity,"supported_features") && friendly(config,config.entity) &&
               (detail.empty() || pair(config.entity)) &&
               (detail != "position" || pair(config.entity, "current_position"));
      case Driver::STATUS_ENTITY:
        return pair(config.sensor) && friendly(config,config.sensor);
      case Driver::FAN:
        return context.runtime.type == Type::FAN_SPEED ? slider(config, false) : fan(config);
      case Driver::FAN_CONTROL:
        return fan(config);
      case Driver::ACCESS: {
        if (context.runtime.type == Type::GARAGE) {
          const bool status = normalize_garage_label_display(cfg_option_value(config.options,"label_display")) == "status";
          if (card_runtime_garage_command_mode(config.sensor) && !status) return true;
          return pair(config.entity) && (card_runtime_garage_command_mode(config.sensor) || friendly(config,config.entity));
        }
        if (context.runtime.type == Type::GATE) {
          const bool command = card_runtime_gate_command_mode(config.sensor);
          return pair(config.entity) && (command || friendly(config,config.entity));
        }
        if (card_runtime_lock_command_mode(config.sensor)) return detail.empty() || pair(config.entity);
        return pair(config.entity) && friendly(config,config.entity);
      }
      case Driver::NUMERIC:
        return slider(config,false);
      case Driver::LIGHT_TEMPERATURE:
        return pair(config.entity) && pair(config.entity,"color_temp_kelvin") && friendly(config,config.entity);
      case Driver::LIGHT_CONTROL:
        return pair(config.entity) && attributes(config.entity,
            {"brightness","color_temp_kelvin","supported_color_modes","friendly_name"}) &&
               (card_supporting_information(config.type, config.options) != "temperature" || pair(config.entity, "color_mode"));
      case Driver::POWER: {
        const auto power = espcontrol::power::decode_config_v1(config);
        if (!power.energy_entity.empty())
          return attributes(power.energy_entity, {"energy_live", "energy_today", "energy_week", "energy_cost"});
        const std::string *entities[] = {
            &power.solar_entity, &power.home_entity, &power.grid_entity,
            &power.battery_entity, &power.battery_soc_entity};
        for (size_t i = 0; i < 5; ++i) {
          const size_t component = i < 4 ? i : 3;
          if ((power.installed_components & (1u << component)) &&
              (!pair(*entities[i]) || !pair(*entities[i], "unit_of_measurement")))
            return false;
        }
        return true;
      }
      case Driver::FLIGHTS:
        return !starts(config.entity, "sensor.") ||
               (pair(config.entity) && pair(config.entity, "friendly_name"));
      case Driver::SENSOR: {
        if (sensor_card_local_sensor(config) || context.runtime.type == Type::LOCAL_SENSOR) return true;
        if (config.sensor.empty()) return true;
        const auto colors = sensor_color_rules(config.options);
        if (!colors.rules.empty() && !pair(colors.entity)) return false;
        if (!pair(config.sensor)) return false;
        if (config.precision == "text" && detail != "reading") return true;
        if (config.precision == "time" && cfg_option_value(config.options,SENSOR_TIME_UNIT_OPTION).empty() &&
            !pair(config.sensor,"unit_of_measurement")) return false;
        return friendly(config,config.sensor);
      }
      case Driver::VACUUM:
      case Driver::LAWN_MOWER: {
        const bool needs_state = context.runtime.driver == Driver::VACUUM
                                     ? card_runtime_vacuum_state_mode(config.sensor)
                                     : card_runtime_lawn_mower_state_mode(config.sensor);
        if ((needs_state || !detail.empty() || (in_subpage && aggregate_parent)) && !pair(config.entity)) return false;
        return (config.sensor != "status" || friendly(config, config.entity)) &&
               (detail != "battery" || (pair(config.entity, "battery_level") && pair(robot_battery_entity(config.options))));
      }
      case Driver::WEATHER:
        if (card_runtime_weather_forecast_supported() &&
            admission::daily_forecast(config.type, config.precision, config.options)) return true;
        if (!pair(config.entity)) return false;
        if (config.precision == "wind") {
          if (weather_wind_uses_sensors(config))
            return pair(config.sensor) && pair(config.sensor, "unit_of_measurement");
          return attributes(config.entity, {"wind_bearing", "wind_speed", "wind_speed_unit"});
        }
        if (weather_metric_uses_forecast(config)) {
          const auto unit = config.precision + "_unit";
          return pair(config.entity, config.precision.c_str()) &&
                 (config.precision == "humidity" || pair(config.entity, unit.c_str()));
        }
        if (weather_metric_mode(config.precision) || config.precision == "rainfall")
          return (config.precision == "rainfall" && !config.unit.empty()) ||
                 pair(config.entity, "unit_of_measurement");
        if (detail == "temperature" || detail == "apparent_temperature")
          return pair(config.entity, detail.c_str()) && pair(config.entity, "temperature_unit");
        if (detail == "humidity") return pair(config.entity, "humidity");
        return true;
      case Driver::IMAGE: {
        if (!starts(config.entity,"camera.") && !starts(config.entity,"image.")) return true;
        if (!pair(config.entity) || !attributes(config.entity,{"entity_picture","access_token"}) ||
            !friendly(config,config.entity)) return false;
        const std::string trigger=cfg_option_value(config.options,"image_modal_refresh_trigger");
        return !starts(config.entity,"camera.") ||
            camera::refresh_mode(cfg_option_value(config.options,"image_modal_refresh_mode")) != camera::RefreshMode::ACTIVITY ||
            !camera::valid_trigger(trigger) || pair(trigger);
      }
      case Driver::WIFI_QR: {
        const auto tabs=wifi_qr_tabs(cfg_option_value(config.options,"wifi_tabs"));
        return !guest_wifi_valid_entity(config.entity) || std::find(tabs.begin(),tabs.end(),"guest")==tabs.end() || pair(config.entity);
      }
      case Driver::TIMER:
        return !starts(config.entity,"timer.") || (pair(config.entity) &&
            attributes(config.entity,{"duration","remaining","finishes_at"}) && friendly(config,config.entity));
      case Driver::SUBPAGE:
        if (!config.sensor.empty() && config.sensor != "indicator")
          return pair(config.sensor) && ((config.precision == "text" && detail != "reading") || friendly(config, config.sensor));
        if (config.sensor == "indicator" && !config.entity.empty()) {
          const auto kind = cfg_option_value(config.options, "subpage_kind");
          if (kind == "climate" && !subpage_card_preview_type(config.type, config.entity, config.sensor, config.options).empty())
            return pair(config.entity) && attributes(config.entity, {"friendly_name", "hvac_action",
                "current_temperature", "temperature", "target_temp_low", "target_temp_high", "fan_mode", "preset_mode"});
          if (!friendly(config, config.entity) || !pair(config.entity)) return false;
          if (kind == "climate") return pair(config.entity, "hvac_action");
          if (kind == "alarm" && starts(config.entity, "alarm_control_panel."))
            return pair(config.entity, "arm_mode");
          if (kind == "cover" && config.precision == "position" && starts(config.entity, "cover."))
            return pair(config.entity, "current_position");
          if (kind == "image" && (starts(config.entity, "camera.") || starts(config.entity, "image.")))
            return attributes(config.entity, {"entity_picture", "access_token"});
        }
        return true;
      case Driver::MEDIA_PLAY_PAUSE:
        return pair(config.entity);
      case Driver::MEDIA_TRANSPORT:
        return !(in_subpage && aggregate_parent) || pair(config.entity);
      case Driver::MEDIA_VOLUME:
        return pair(config.entity) && attributes(config.entity,{"volume_level","supported_features"}) && friendly(config,config.entity);
      case Driver::MEDIA_POSITION:
        return pair(config.entity) && progress(config.entity) &&
               (detail != "track_title" || pair(config.entity, "media_title"));
      case Driver::MEDIA_PLAYLIST:
        return pair(config.entity) && content(config.entity) &&
               (detail != "player" || pair(config.entity, "friendly_name"));
      case Driver::MEDIA_NOW_PLAYING:
        if (cfg_option_token_present(config.options, MEDIA_COVER_ART_OPTION)) return cover_art(config);
        return content(config.entity) && pair(config.entity,"source") && metadata(config.entity) &&
            pair(config.entity, "friendly_name") &&
            (config.precision != "progress" || (pair(config.entity) && progress(config.entity))) &&
            ((config.precision != "play_pause" && !(in_subpage && aggregate_parent)) || pair(config.entity));
      case Driver::MEDIA_COVER_ART:
        return cover_art(config);
      case Driver::MEDIA_CONTROL:
      case Driver::MEDIA_GROUP:
      case Driver::MEDIA:
        return media_control(config,config.entity);
      case Driver::INTERNAL:
      case Driver::PUSH:
      case Driver::SCREEN_LOCK:
      case Driver::SCREENSAVER:
      case Driver::WEBHOOK:
        return true;
      case Driver::OPTION_SELECT:
      case Driver::UNKNOWN:
        return false;
    }
    return false;
  }
 private:
  PageDependencySink &sink_;
  CardId card_;
  bool low_heap_media_;
};
}  // namespace

uint16_t PageCardDependencies::observer_mask(const PageStore &store, CardId id) const {
  using namespace page_observers;
  const auto &card = *store.card(id);
  const auto type = store.field(card, CardField::TYPE);
  const auto mode = store.field(card, CardField::SENSOR);
  if (type == "media") return MEDIA | ARTWORK;
  if (type == "image" || (type == "subpage" && mode == "indicator")) return IMAGE;
  if (type == "fan_switch" || type == "fan_oscillate") return FAN;
  if (type == "cover" && mode == "toggle") return COVER;
  if (type == "slider" || type == "light_brightness" || type == "fan_speed" || type == "cover") {
    const auto entity = store.field(card, CardField::ENTITY);
    return entity.find("number.") == 0 || entity.find("input_number.") == 0 ? NUMBER : PERCENT;
  }
  if (type == "light_temperature") return TEMPERATURE;
  if (type == "timer") return TIMER;
  if (type == "lock" || type == "gate" || type == "garage") return ACCESS;
  if (type == "calendar") return CALENDAR;
  if (type == "alarm" || type == "alarm_action") return ALARM;
  return 0;
}

bool PageCardDependencies::enumerate(const PageStore &store, PageDependencySink &sink) const {
  for (PageId page_id=0;page_id<store.page_count();++page_id) {
    const auto *page=store.page(page_id);
    if (page==nullptr || !page->navigable) continue;
    ParsedCfg parent;
    if (page_id!=0) {
      const auto *owner=store.card(page->owner);
      if (owner==nullptr) return false;
      parent=configuration(store,*owner);
    }
    bool aggregate=false;
    for(PageId ancestor=page_id;ancestor!=0;) {
      const auto *definition=store.page(ancestor);
      const auto *owner=definition?store.card(definition->owner):nullptr;
      if(!owner)return false;
      aggregate|=store.field(*owner,CardField::SENSOR)=="indicator" &&
                 store.field(*owner,CardField::ENTITY).empty();
      ancestor=definition->parent;
    }
    for (const auto card_id : page->runtime_cards()) {
      const auto *card=store.card(card_id);
      if (card==nullptr) return false;
      auto config=configuration(store,*card);
      if (page_id != 0 && config.type == "subpage" && card->target == NO_PAGE) return false;
      // Alarm children can inherit their target/options from the parent.
      if (page_id!=0 && (config.type=="alarm" || config.type=="alarm_action")) {
        if (config.entity.empty()) config.entity=parent.entity;
        if (config.options.empty()) config.options=parent.options;
      }
      if (subpage_card_preview_type(config.type, config.entity, config.sensor, config.options) == "sensor")
        config.type = "sensor";
      if (!CardEmitter(sink,card_id,policy_.low_heap_media_control).emit(config,page_id!=0,aggregate)) return false;
    }
  }
  // A metadata-only media card can learn playback state from another card
  // displaying the same player. Declaration order must not affect freshness.
  for (PageId id = 0; id < store.page_count(); ++id) {
    const auto *page = store.page(id);
    if (!page->navigable) continue;
    for (const auto card_id : page->runtime_cards()) {
      const auto &card = *store.card(card_id);
      if (store.field(card, CardField::TYPE) == "media")
        sink.observe_existing_state(store.field(card, CardField::ENTITY), page_observers::MEDIA);
    }
  }
  return true;
}
}  // namespace espcontrol::pages
