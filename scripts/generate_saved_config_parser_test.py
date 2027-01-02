#!/usr/bin/env python3
"""Generate the host C++ saved-configuration parser fixture test."""

from __future__ import annotations

import argparse
import json
from urllib.parse import quote
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
CONFIG_DIR = ROOT / "common" / "config"
FIELDS = ("entity", "label", "icon", "icon_on", "sensor", "unit", "type", "precision", "options")
FIXTURE_SUFFIX = "_card_normalization_fixtures.json"


def cpp_string(value: str) -> str:
    return json.dumps(value)


def fixture_groups() -> list[tuple[str, list[dict]]]:
    shared = json.loads((CONFIG_DIR / "card_normalization_fixtures.json").read_text(encoding="utf-8"))
    groups = [(label, fixtures) for label, fixtures in sorted(shared.items())]
    for path in sorted(CONFIG_DIR.glob(f"*{FIXTURE_SUFFIX}")):
        label = path.name[:-len(FIXTURE_SUFFIX)].replace("_", " ")
        groups.append((label, json.loads(path.read_text(encoding="utf-8"))))
    return groups


def identifier(value: str) -> str:
    return "".join(char if char.isalnum() else "_" for char in value.lower())


def generate() -> str:
    lines = [
        "// Generated from common/config/*_card_normalization_fixtures.json.",
        "#include <cassert>",
        "#include <cstdint>",
        "#include <string>",
        "#include <vector>",
        '#include "esphome/core/string_ref.h"',
        "",
        "struct lv_obj_t {};",
        "inline void lv_label_set_text(lv_obj_t *, const char *) {}",
        '#include "i18n_generated.h"',
        '#include "button_grid_config_parser.h"',
        "#define ESPCONTROL_SUBPAGE_PARSER_ONLY",
        '#include "button_grid_subpages.h"',
        "",
        "int main() {",
    ]
    for group, fixtures in fixture_groups():
        lines.append(f"  // {group}")
        for fixture in fixtures:
            base = f"fixture_{identifier(group)}_{identifier(fixture['name'])}"
            cases = [("input", fixture["input"])]
            if "canonical" in fixture:
                cases.append(("canonical", fixture["canonical"]))
            for case_name, encoded in cases:
                variable = base if case_name == "input" else f"{base}_{case_name}"
                lines.append(f"  const auto {variable} = parse_cfg({cpp_string(encoded)});")
                # Compare the two subpage encodings against the home parser.
                # Missing icons in a child are stored as Auto.
                fields = encoded[1:].split(",") if encoded.startswith("~") else encoded.split(";")
                fields += [""] * (9 - len(fields))
                if len(fields) == 9 and fixture["expected"]["type"] != "subpage":
                    if not encoded.startswith("~"):
                        fields = [quote(value, safe="") for value in fields]
                    fields[2] = fields[2] or "Auto"
                    fields[3] = fields[3] or "Auto"
                    home = "~" + ",".join(fields)
                    compact = "~B,1|" + ",".join([fields[6], *fields[:6], *fields[7:]])
                    lines.append(f"  assert(subpage_btn_same_definition(parse_cfg({cpp_string(home)}), parse_subpage_config({cpp_string(compact)}).at(0)));")
                    if not encoded.startswith("~") and not any(ch in encoded for ch in "|:"):
                        child = "B,1|" + encoded.replace(";", ":")
                        lines.append(f"  assert(subpage_btn_same_definition(parse_cfg({cpp_string(home)}), parse_subpage_config({cpp_string(child)}).at(0)));")
                for field in FIELDS:
                    lines.append(
                        f"  assert({variable}.{field} == {cpp_string(fixture['expected'][field])});"
                    )
    lines.extend(
        (
            "  // Time sensor duration formatting can limit narrow cards to one component.",
            "  char duration[48];",
            '  assert(format_duration_value(duration, sizeof(duration), 0.0, "seconds") && std::string(duration) == "0s");',
            '  assert(format_duration_value(duration, sizeof(duration), 59.0, "s") && std::string(duration) == "59s");',
            '  assert(format_duration_value(duration, sizeof(duration), 60.0, "seconds") && std::string(duration) == "1m");',
            '  assert(format_duration_value(duration, sizeof(duration), 90.0, "seconds") && std::string(duration) == "1m 30s");',
            '  assert(format_duration_value(duration, sizeof(duration), 90.0, "seconds", 1) && std::string(duration) == "1m");',
            '  assert(format_duration_value(duration, sizeof(duration), 3599.0, "seconds") && std::string(duration) == "59m 59s");',
            '  assert(format_duration_value(duration, sizeof(duration), 60.0, "minutes") && std::string(duration) == "1h");',
            '  assert(format_duration_value(duration, sizeof(duration), 86340.0, "seconds") && std::string(duration) == "23h 59m");',
            '  assert(format_duration_value(duration, sizeof(duration), 24.0, "hours") && std::string(duration) == "1d");',
            '  assert(format_duration_value(duration, sizeof(duration), 28.0, "hours") && std::string(duration) == "1d 4h");',
            '  assert(format_duration_value(duration, sizeof(duration), 28.0, "hours", 1) && std::string(duration) == "1d");',
            '  assert(format_duration_value(duration, sizeof(duration), 0.554444444, "hours", 1) && std::string(duration) == "33m");',
            '  assert(format_duration_value(duration, sizeof(duration), 0.554444444, "hours") && std::string(duration) == "33m 15s");',
            '  assert(format_duration_value(duration, sizeof(duration), 0.6, "hours") && std::string(duration) == "36m");',
            '  assert(format_duration_value(duration, sizeof(duration), 1.999, "seconds") && std::string(duration) == "1s");',
            '  assert(format_duration_value(duration, sizeof(duration), 1500.0, "ms") && std::string(duration) == "1s");',
            '  assert(format_duration_value(duration, sizeof(duration), 1500000.0, "µs") && std::string(duration) == "1s");',
            '  assert(format_duration_value(duration, sizeof(duration), 12345.0, "days") && std::string(duration) == "12345d");',
            '  assert(!format_duration_value(duration, sizeof(duration), -1.0, "seconds"));',
            '  assert(!format_duration_value(duration, sizeof(duration), std::numeric_limits<double>::quiet_NaN(), "seconds"));',
            '  assert(!format_duration_value(duration, sizeof(duration), std::numeric_limits<double>::infinity(), "seconds"));',
            '  assert(!format_duration_value(duration, sizeof(duration), 1.0, "weeks"));',
            '  assert(!format_duration_value(duration, sizeof(duration), 1.0, "seconds", 0));',
            '  assert(!format_duration_sensor_state(duration, sizeof(duration), "0.6", true, "", false));',
            '  assert(format_duration_sensor_state(duration, sizeof(duration), "0.6", true, "h", true) && std::string(duration) == "36m");',
            '  assert(format_duration_sensor_state(duration, sizeof(duration), "0.554444444", true, "h", true) && std::string(duration) == "33m 15s");',
            '  assert(format_duration_sensor_state(duration, sizeof(duration), "0.554444444", true, "ignored", true, "hours") && std::string(duration) == "33m 15s");',
            '  assert(!format_duration_sensor_state(duration, sizeof(duration), "", false, "h", true));',
            '  assert(format_duration_sensor_state(duration, sizeof(duration), "90", true, "s", true) && std::string(duration) == "1m 30s");',
            '  assert(format_duration_sensor_state(duration, sizeof(duration), "90", true, "s", true, "", 1) && std::string(duration) == "1m");',
            '  assert(format_duration_sensor_state(duration, sizeof(duration), "90", true, "min", true) && std::string(duration) == "1h 30m");',
            '  assert(format_duration_sensor_state(duration, sizeof(duration), "90", true, "unsupported", true, "seconds") && std::string(duration) == "1m 30s");',
            '  assert(!format_duration_sensor_state(duration, sizeof(duration), "unavailable", true, "s", true));',
            '  assert(!format_duration_sensor_state(duration, sizeof(duration), "unknown", true, "s", true));',
            '  assert(!format_duration_sensor_state(duration, sizeof(duration), "12 seconds", true, "s", true));',
            '  assert(!format_duration_sensor_state(duration, sizeof(duration), "-1", true, "s", true));',
            '  assert(!format_duration_sensor_state(duration, sizeof(duration), "nan", true, "s", true));',
            '  assert(!format_duration_sensor_state(duration, sizeof(duration), "inf", true, "s", true));',
            "  // Media behaviour consumes a typed versioned view, not raw option strings.",
            '  ParsedCfg typed_media{"media_player.kitchen", "Kitchen", "Auto", "Auto", "playlist", "", "media", "",',
            '                        "volume_max=150,playlist_content_id=morning,playlist_player_source=Kitchen%2C Main,large_numbers"};',
            "  const auto media_config = espcontrol::media::decode_config_v1(typed_media);",
            "  assert(media_config.version == 1);",
            "  assert(media_config.mode == espcontrol::media::Mode::PLAYLIST);",
            "  assert(media_config.max_volume_percent == 100);",
            '  assert(media_config.playlist_content_id == "morning");',
            '  assert(media_config.playlist_content_type == "playlist");',
            '  assert(media_config.playlist_player_source == "Kitchen, Main");',
            "  assert(media_config.large_numbers);",
            '  ParsedCfg legacy_media{"", "", "", "", "controls", "", "media", "state", "volume_max=0"};',
            "  const auto legacy_media_config = espcontrol::media::decode_config_v1(legacy_media);",
            "  assert(legacy_media_config.mode == espcontrol::media::Mode::PLAY_PAUSE);",
            "  assert(legacy_media_config.state_display == espcontrol::media::StateDisplay::STATE);",
            "  assert(legacy_media_config.max_volume_percent == 1);",
            "  // Camera overlays retain their configured label, icon, and flags on subpages.",
            '  const auto subpage_image = normalize_subpage_btn({"camera.beach", "Beach", "Camera", "Auto", "stale", "unit", "image", "2", "image_label,image_icon,unknown=1"});',
            '  assert(subpage_image.label == "Beach");',
            '  assert(subpage_image.icon == "Camera");',
            '  assert(subpage_image.icon_on == "Auto");',
            "  assert(subpage_image.sensor.empty());",
            "  assert(subpage_image.unit.empty());",
            "  assert(subpage_image.precision.empty());",
            '  assert(subpage_image.options == "image_label,image_icon");',
            '  const auto subpage_image_hidden = normalize_subpage_btn({"camera.beach", "Beach", "Custom", "Custom On", "", "", "image", "", ""});',
            '  assert(subpage_image_hidden.label == "Beach");',
            '  assert(subpage_image_hidden.icon == "Auto");',
            '  assert(subpage_image_hidden.icon_on == "Auto");',
            "  assert(subpage_image_hidden.options.empty());",
        )
    )
    lines.extend((
        '  assert(parse_cfg("sensor.date;;Auto;Auto;;;calendar;;weekday").options == "weekday");',
        '  assert(parse_cfg("sensor.date;;Auto;Auto;;;calendar;datetime;weekday,large_numbers").options == "large_numbers,weekday");',
        '  assert(parse_cfg(";;Auto;Auto;;;clock;;weekday").options.empty());',
        '  assert(parse_cfg("UTC;;Auto;Auto;;;timezone;;weekday").options.empty());',
        '  assert(parse_subpage_config("1,B|sensor.date::Auto:Auto:::calendar:datetime:weekday").at(0).options == "weekday");',
    ))
    # Custom modal tabs must survive both legacy and compact subpage decoding.
    for domain, tab in (("light", "brightness"), ("fan", "speed")):
        card_type = domain + "_control"
        options = domain + "_tabs=" + tab
        for encoded in (
            f"1,B|{domain}.room:Room:Auto:Auto:::{card_type}::{options}",
            f"~1,B|{card_type},{domain}.room,Room,,,,,,{quote(options, safe='')}",
        ):
            lines.extend((
                "  {",
                f"    const auto buttons = parse_subpage_config({cpp_string(encoded)});",
                "    assert(buttons.size() == 1);",
                f"    assert(buttons[0].type == {cpp_string(card_type)});",
                f"    assert(buttons[0].options == {cpp_string(options)});",
                "  }",
            ))
    # Custom colours must survive subpage normalization before becoming ParsedCfg.
    colour_cases = (
        ("card_off_color=#ff8c00,card_on_color=3F51B5", "FF8C00", "", ""),
        ("card_on_color=#6633b9", "6633B9", "", ""),
        ("card_off_color=000000", "000000", "", ""),
        ("card_off_color=invalid,card_on_color=00BBD5", "00BBD5", "", ""),
        ("card_off_color=invalid,card_on_color=bad", "", "", ""),
        ("card_off_color=6633B9,card_active_color=theme", "6633B9", "theme", ""),
        ("card_off_color=6633B9,card_active_color=custom,card_on_color=#00bcd4", "6633B9", "custom", "00BCD4"),
        ("card_active_color=custom,card_on_color=000000", "", "custom", "000000"),
        ("card_active_color=custom,card_on_color=bad", "", "custom", ""),
        ("card_active_color=theme", "", "theme", ""),
    )
    for card_type in ("", "light_switch", "light_control", "fan_switch", "fan_control",
                      "sensor", "media", "climate", "cover", "alarm", "weather",
                      "calendar", "action", "presence"):
        for colour_options, expected_colour, expected_mode, expected_on in colour_cases:
            options = ("large_numbers=off," if card_type == "sensor" else "") + colour_options
            encodings = (
                "1,B|light.kitchen:Kitchen:Auto:Auto:::" + card_type + "::" + options,
                "~1,B|" + card_type + ",light.kitchen,Kitchen,,,,,," + quote(options, safe=""),
            )
            for encoded in encodings:
                lines.extend((
                    "  { // Subpage custom colours: " + (card_type or "toggle"),
                    f"    const auto buttons = parse_subpage_config({cpp_string(encoded)});",
                    "    assert(buttons.size() == 1);",
                    f'    assert(cfg_option_value(buttons[0].options, "card_off_color") == {cpp_string(expected_colour)});',
                    f'    assert(cfg_option_value(buttons[0].options, "card_on_color") == {cpp_string(expected_on)});',
                    f'    assert(cfg_option_value(buttons[0].options, "card_active_color") == {cpp_string(expected_mode)});',
                    "    const auto config = parsed_cfg_from_subpage_btn(buttons[0]);",
                    f'    assert(cfg_option_value(config.options, "card_off_color") == {cpp_string(expected_colour)});',
                    f'    assert(cfg_option_value(config.options, "card_on_color") == {cpp_string(expected_on)});',
                    f'    assert(cfg_option_value(config.options, "card_active_color") == {cpp_string(expected_mode)});',
                ))
                if card_type == "sensor":
                    lines.extend((
                        '    assert(cfg_option_value(buttons[0].options, "large_numbers") == "off");',
                        '    assert(cfg_option_value(config.options, "large_numbers") == "off");',
                    ))
                lines.append("  }")
    # Issue 1946: both Wi-Fi card styles must retain options on subpages.
    for card_type in ("wifi_qr", "wifi_qr_card"):
        for security in ("wpa", "open"):
            options = (
                "ssid64=R3Vlc3QgV2lmaQ,security=" + security
                + (",pass64=UGFzczt3b3JkOjEyMw" if security == "wpa" else ",portal_pass64=MTIzNA")
                + ",hidden,wifi_tabs=credentials%7Cqr"
            )
            encodings = (
                "1|:Connect:Wifi:Auto:::" + card_type + "::" + options,
                "~1|" + card_type + ",,Connect,Wifi,Auto,,,," + quote(options, safe=""),
            )
            for encoded in encodings:
                lines.extend((
                    "  { // Issue 1946: " + card_type + " " + security,
                    f"    const auto buttons = parse_subpage_config({cpp_string(encoded)});",
                    "    assert(buttons.size() == 1);",
                    f"    assert(buttons[0].options == {cpp_string(options)});",
                    "    const auto config = parsed_cfg_from_subpage_btn(buttons[0]);",
                    f"    assert(config.type == {cpp_string(card_type)});",
                    f"    assert(config.options == {cpp_string(options)});",
                    '    assert(cfg_option_value(config.options, "ssid64") == "R3Vlc3QgV2lmaQ");',
                    '    assert(cfg_option_value(config.options, "wifi_tabs") == "credentials|qr");',
                    "  }",
                ))
    # Guest Wi-Fi: preserve the switch and ordered tabs on both subpage encodings.
    for card_type in ("wifi_qr", "wifi_qr_card"):
        for security in ("wpa", "open"):
            options = (
                "ssid64=R3Vlc3QgV2lmaQ,security=" + security
                + (",pass64=UGFzczt3b3JkOjEyMw" if security == "wpa" else "")
                + ",hidden,wifi_tabs=guest%7Ccredentials%7Cqr"
            )
            encodings = (
                "1|switch.guest_wifi:Connect:Wifi:Auto:::" + card_type + "::" + options,
                "~1|" + card_type + ",switch.guest_wifi,Connect,Wifi,Auto,,,," + quote(options, safe=""),
            )
            for encoded in encodings:
                lines.extend((
                    "  { // Guest Wi-Fi: " + card_type + " " + security,
                    f"    const auto buttons = parse_subpage_config({cpp_string(encoded)});",
                    "    assert(buttons.size() == 1);",
                    f"    assert(buttons[0].options == {cpp_string(options)});",
                    "    const auto config = parsed_cfg_from_subpage_btn(buttons[0]);",
                    '    assert(config.entity == "switch.guest_wifi");',
                    f"    assert(config.type == {cpp_string(card_type)});",
                    f"    assert(config.options == {cpp_string(options)});",
                    '    assert(cfg_option_value(config.options, "ssid64") == "R3Vlc3QgV2lmaQ");',
                    '    assert(cfg_option_value(config.options, "wifi_tabs") == "guest|credentials|qr");',
                    "  }",
                ))
    issue_248 = (
        "~B,,4,2,3,,,,8,9,,,1,6,5|X,,Office,Window Closed,Window Open,binary_sensor.office_window_sensor_opening,,window,active_color"
        "|X,,Linnea 1,Window Closed,Window Open,binary_sensor.linnea_br_window_sensor_opening,,window,active_color"
        "|X,,Linnea 2,Window Closed,Window Open,binary_sensor.linnea_br_window_2_sensor_opening,,window,active_color"
        "|X,,Maxime,Window Closed,Window Open,binary_sensor.maxime_br_window_sensor_opening,,window,active_color"
        "|X,,Study 2,Window Closed,Window Open,binary_sensor.study_window_2_sensor_opening,,window,active_color"
        "|X,,Study 1,Window Closed,Window Open,binary_sensor.study_window_2_sensor_opening,,window,active_color"
        "||X,,Master 1,Window Closed,Window Open,binary_sensor.master_bedroom_window_1_sensor,,window,active_color"
        "|X,,Master 2,Window Closed,Window Open,binary_sensor.master_bedroom_window_2_sensor,,window,active_color"
        "|X,,Kitchen,Window Closed,Window Open,binary_sensor.kitchen_window_sensor_opening,,window,active_color"
    )
    lines.extend(
        (
            "  // Issue 248: fixed-size storage chunks can split inside compact card data.",
            f"  const std::string issue_248_config = {cpp_string(issue_248)};",
            "  std::string issue_248_joined;",
            "  for (size_t offset = 0; offset < issue_248_config.size(); offset += 255) {",
            "    issue_248_joined += issue_248_config.substr(offset, 255);",
            "  }",
            "  assert(issue_248_joined == issue_248_config);",
            "  const auto issue_248_buttons = parse_subpage_config(issue_248_joined);",
            "  const auto issue_248_expected = parse_subpage_config(issue_248_config);",
            "  assert(issue_248_buttons.size() == issue_248_expected.size());",
            "  assert(issue_248_buttons.size() == 10);",
            "  for (size_t i = 0; i < issue_248_buttons.size(); ++i) {",
            "    assert(issue_248_buttons[i].entity == issue_248_expected[i].entity);",
            "    assert(issue_248_buttons[i].label == issue_248_expected[i].label);",
            "    assert(issue_248_buttons[i].type == issue_248_expected[i].type);",
            "  }",
            '  assert(issue_248_buttons.front().label == "Office");',
            '  assert(issue_248_buttons.front().sensor == "binary_sensor.office_window_sensor_opening");',
            '  assert(issue_248_buttons.back().label == "Kitchen");',
            '  assert(issue_248_buttons.back().sensor == "binary_sensor.kitchen_window_sensor_opening");',
        )
    )
    # Exercise the real catalogue and parser under a non-English language.
    # Recognize serialized editor defaults; preserve distinct custom labels.
    lines.extend((
        '  set_espcontrol_language("de");',
        '  assert(parse_cfg(";;;;;;wifi_qr").label == "Verbinden");',
        '  assert(parse_cfg(";;;;;;wifi_qr_card").label == "Verbinden");',
        '  assert(parse_cfg(";Connect;;;;;wifi_qr").label == "Verbinden");',
        '  assert(parse_cfg(";Guest Wi-Fi;;;;;wifi_qr").label == "Guest Wi-Fi");',
        '  assert(parse_cfg(";;;;;;subpage;;subpage_kind=lights").label == "Beleuchtung");',
        '  assert(parse_cfg(";Lighting;;;;;subpage;;subpage_kind=lights").label == "Beleuchtung");',
        '  assert(parse_cfg(";;;;volume;;media").label == "Lautstärke");',
        '  assert(parse_cfg(";Media;;;volume;;media").label == "Lautstärke");',
        '  assert(parse_cfg(";Kitchen;;;volume;;media").label == "Kitchen");',
        '  assert(parse_cfg(";Skip Next;;;next;;media").label == "Weiter");',
        '  assert(parse_cfg(";Track;;;position;;media").label == "Position");',
        '  auto translated_media = parse_subpage_config("1|media_player.room::::volume::media");',
        '  assert(translated_media.size() == 1 && translated_media[0].label == "Lautstärke");',
        '  auto translated_alarm = parse_subpage_config("1|alarm_control_panel.home::::disarm::alarm_action");',
        '  assert(translated_alarm.size() == 1 && translated_alarm[0].label == "Entschärfen");',
        '  assert(std::string(espcontrol_i18n_key("label_local_action")) == "Lokale Aktion");',
    ))
    # Both compact and legacy encodings must handle the editor's saved labels.
    for card_type in ("wifi_qr", "wifi_qr_card"):
        for label, expected in (("Connect", "Verbinden"), ("Visitor network", "Visitor network")):
            for config in (f"1|:{label}:Wifi:Auto:::{card_type}",
                           f"~1|{card_type},,{quote(label, safe='')},Wifi,Auto"):
                lines.extend((
                    "  {",
                    f"    const auto buttons = parse_subpage_config({cpp_string(config)});",
                    "    assert(buttons.size() == 1);",
                    f"    assert(parsed_cfg_from_subpage_btn(buttons[0]).label == {cpp_string(expected)});",
                    "  }",
                ))
    for kind, label, expected in (
        ("switch", "Switch", "Schalter"), ("lights", "Lighting", "Beleuchtung"),
        ("garage", "Garage", "Garage"), ("sensor", "Sensor", "Sensor"),
        ("image", "Camera", "Kamera"),
    ):
        for name, translated in ((label, expected), ("My " + label, "My " + label)):
            lines.append(f'  assert(parse_cfg({cpp_string(";" + name + ";;;;;subpage;;subpage_kind=" + kind)}).label == {cpp_string(translated)});')
            for config in (f"1|:{name}:Auto:Auto:::subpage::subpage_kind={kind}",
                           f"~1|subpage,,{quote(name, safe='')},Auto,Auto,,,,subpage_kind%3D{kind}"):
                lines.extend((
                    "  {",
                    f"    const auto buttons = parse_subpage_config({cpp_string(config)});",
                    "    assert(buttons.size() == 1);",
                    f"    assert(parsed_cfg_from_subpage_btn(buttons[0]).label == {cpp_string(translated)});",
                    "  }",
                ))
    for mode, label, expected in (("home", "Arm Home", "Zuhause scharfschalten"),
                                  ("away", "Arm Away", "Abwesend scharfschalten"),
                                  ("disarm", "Disarm", "Entschärfen")):
        for name, translated in ((label, expected), ("Custom action", "Custom action")):
            for config in (f"1|alarm_control_panel.home:{name}:Security:Auto:{mode}::alarm_action",
                           f"~1|alarm_action,alarm_control_panel.home,{quote(name, safe='')},Security,Auto,{mode}"):
                lines.extend((
                    "  {",
                    f"    const auto buttons = parse_subpage_config({cpp_string(config)});",
                    "    assert(buttons.size() == 1);",
                    f"    assert(buttons[0].label == {cpp_string(translated)});",
                    f"    assert(parsed_cfg_from_subpage_btn(buttons[0]).label == {cpp_string(translated)});",
                    "  }",
                ))
    lines.append('  set_espcontrol_language("en");')
    lines.extend(("  return 0;", "}", ""))
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(generate(), encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
