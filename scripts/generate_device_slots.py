#!/usr/bin/env python3
"""Generate repeated ESPHome device YAML from devices/manifest.json."""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

from device_profiles import image_card_package_name
from product_schema import slot_devices
from device_ui_limits import profile_flag, render_header

ROOT = Path(__file__).resolve().parents[1]


PACKAGE_HEADER = """# =============================================================================
# PACKAGES - ESPHome include manifest
# =============================================================================
# Load order follows dependencies: device and assets first, then config,
# addons, and screens. Loading screen must be the first page so LVGL shows
# it at startup. Main page (lvgl.yaml) is included after setup screens.
# =============================================================================

"""


def package_data(device: dict) -> dict:
    package = device.get("package")
    if not package:
        raise ValueError(f"Missing firmware.package data for {device['slug']}")
    return package


def package_substitution_lines(device: dict) -> list[str]:
    package = package_data(device)
    lines = [
        '  cover_art_placeholder_file: "https://raw.githubusercontent.com/jtenniswood/espcontrol/main/common/assets/cover_art_placeholder.svg"',
        f'  device_slug: "{device["slug"]}"',
        f'  firmware_manifest_slug: "{device["slug"]}"',
    ]
    if package.get("firmwareVersion"):
        lines.append(f'  firmware_version: "{package["firmwareVersion"]}"')
    camera_screensaver_supported = bool(device.get("camera_screensaver_supported"))
    lines.append(
        f'  screensaver_camera_supported: "{str(camera_screensaver_supported).lower()}"'
    )
    for key, value in package["substitutions"].items():
        lines.append(f"  {key}: {value}")
    if package.get("ethernetSelectable"):
        frequency = package["backlightPwmFrequency"]
        lines.extend(
            [
                '  network_transport: "wifi"',
                '  disable_updates: "false"',
                '  network_package_suffix: ${ "_ethernet" if network_transport == "ethernet" else "" }',
                '  firmware_update_package_suffix: ${ "_disabled" if disable_updates == "true" else "" }',
                '  esp32_c6_firmware_update_package_suffix: ${ "_disabled" if network_transport == "ethernet" else "" }',
                f'  backlight_pwm_frequency: ${{ "{frequency["ethernet"]}" if network_transport == "ethernet" else "{frequency["wifi"]}" }}',
            ]
        )
    lines.extend(cover_art_substitution_lines(device))
    lines.extend(battery_substitution_lines(device))
    return lines


def clock_bar_icon_offset_lines(name: str, button: str, label: str) -> list[str]:
    """C++ lines declaring `name` as the x-offset of an optional clock-bar icon.
    Icons pack leftwards from the network status icon by glyph edges, so battery
    and night mode never overlap or leave an empty slot behind."""
    box = f"{name}_box"
    return [
        f"      const int {box} = lv_obj_get_width(id({button}));",
        f"      const int {name} = clock_bar_right_icons_next_x(",
        f"          clock_bar_right_icons, {box},",
        f"          clock_bar_glyph_width(id({label}), {box}));",
    ]


def battery_substitution_lines(device: dict) -> list[str]:
    if device["slug"] != "guition-esp32-p4-jc8012p4a1":
        return [
            '  battery_status_apply_code: ""',
            '  clock_bar_battery_label: "nullptr"',
            '  battery_status_hide_code: ""',
        ]
    return [
        "  battery_status_apply_code: |-",
        "    if (id(battery_status_enabled).state) {",
        *clock_bar_icon_offset_lines("battery_status_icon_x", "battery_status_button",
                                     "battery_status_icon_label"),
        "      lv_obj_align(id(battery_status_button), LV_ALIGN_TOP_RIGHT,",
        "                   battery_status_icon_x, clock_bar_icon_y);",
        "      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(id(battery_status_button), false);",
        "    } else {",
        "      espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(id(battery_status_button), true);",
        "    }",
        '  clock_bar_battery_label: "id(battery_status_icon_label)"',
        "  battery_status_hide_code: |-",
        "    espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(id(battery_status_button), true);",
    ]


def cover_art_substitution_lines(device: dict) -> list[str]:
    layout = device.get("cover_art") or {}
    return [f'  {key}: "{value}"' for key, value in layout.items()]


def include_line(key: str, include: str) -> str:
    key_text = f"  {key}:"
    return key_text.ljust(19) + include if len(key_text) < 19 else f"{key_text} {include}"


def package_file_text(device: dict) -> str:
    package = package_data(device)
    image_card_package = image_card_package_name(int(device["image_slot_capacity"]))
    network_suffix = "${network_package_suffix}" if package.get("ethernetSelectable") else ""
    network_screen_key = "screen_network" if package.get("ethernetSelectable") else "screen_wifi"
    network_screen_path = (
        "../../common/device/screen_${network_transport}_setup.yaml"
        if package.get("ethernetSelectable")
        else "../../common/device/screen_wifi_setup.yaml"
    )
    firmware_update_suffix = (
        "${firmware_update_package_suffix}" if package.get("ethernetSelectable") else ""
    )
    esp32_c6_firmware_update_suffix = (
        "${esp32_c6_firmware_update_package_suffix}"
        if package.get("ethernetSelectable")
        else ""
    )
    provisioning_suffix = (
        "${provisioning_package_suffix}" if package.get("provisioningSelectable") else ""
    )
    lines = [
        PACKAGE_HEADER.rstrip(),
        "",
    ]
    if package.get("provisioningSelectable"):
        lines.extend(
            [
                "defaults:",
                '  provisioning_package_suffix: "_deployed"',
                "",
            ]
        )
    lines.extend(
        [
            "substitutions:",
            *package_substitution_lines(device),
            f'  image_card_slot_capacity: "{int(device["image_slot_capacity"])}"',
            "",
            "esphome:",
            "  build_flags:",
            f'    - "-D{profile_flag(device["slug"])}"',
            '    - "-DESPCONTROL_IMAGE_CARD_MAX_CONTEXTS=${image_card_slot_capacity}"',
            "",
            "packages:",
            "  # ---------------------------------------------------------------------------",
            "  # Device, assets, and LVGL base",
            "  # ---------------------------------------------------------------------------",
            include_line("entity_names", "!include ../../common/config/entity_names.yaml"),
            include_line("device", "!include device/device.yaml"),
        ]
    )
    if package.get("touchscreenPackage"):
        lines.append(
            include_line("touchscreen", f"!include device/touchscreen{network_suffix}.yaml")
        )
    if package.get("networkCoprocessor"):
        lines.append(
            include_line(
                "network_coprocessor",
                f"!include device/network_coprocessor{network_suffix}.yaml",
            )
        )
    if package.get("esp32C6FirmwareUpdate"):
        lines.append(
            include_line(
                "esp32_c6_firmware_update",
                f"!include ../../common/device/esp32_c6_firmware_update{esp32_c6_firmware_update_suffix}.yaml",
            )
        )
    lines.extend(
        [
            include_line("icons", "!include ../../common/assets/icons.yaml"),
            include_line(
                package.get("deviceFontPackageKey", "fonts_device"),
                "!include device/fonts.yaml",
            ),
            include_line("theme_colors", "!include ../../common/theme/colors.yaml"),
            include_line("button_theme", "!include ../../common/theme/button.yaml"),
            "  # ---------------------------------------------------------------------------",
            "  # Configuration (text/select/number components for web UI)",
            "  # ---------------------------------------------------------------------------",
            include_line("colors", "!include ../../common/config/colors.yaml"),
            include_line("button_order", "!include ../../common/config/button_order.yaml"),
            include_line("display_config", "!include ../../common/config/display.yaml"),
            button_package_block(device).rstrip(),
            "  # ---------------------------------------------------------------------------",
            "  # Addons",
            "  # ---------------------------------------------------------------------------",
            include_line(
                "connectivity",
                f"!include ../../common/addon/connectivity{network_suffix}{provisioning_suffix}.yaml",
            ),
        ]
    )
    if package.get("apiOpenModalAction", True) or package.get("apiNavigateAction", True):
        lines.append(include_line("api_remote_actions", "!include ../../common/device/api_remote_actions.yaml"))
    if package.get("apiOpenModalAction", True):
        lines.append(include_line("api_open_modal", "!include ../../common/device/api_open_modal.yaml"))
    if package.get("apiNavigateAction", True):
        lines.append(include_line("api_navigate", "!include ../../common/device/api_navigate.yaml"))
    lines.extend(
        [
            include_line("time_sync", "!include ../../common/addon/time.yaml"),
            include_line("backlight", "!include ../../common/addon/backlight.yaml"),
            include_line("bl_schedule", "!include ../../common/addon/backlight_schedule.yaml"),
            include_line("network", f"!include ../../common/addon/network{network_suffix}.yaml"),
            include_line("memory_diag", "!include ../../common/addon/memory_diagnostics.yaml"),
            include_line(
                "fw_update",
                f"!include ../../common/addon/firmware_update{firmware_update_suffix}.yaml",
            ),
            *[
                include_line(key, include)
                for key, include in (package.get("extraPackages") or {}).items()
            ],
            "",
            "  # ---------------------------------------------------------------------------",
            "  # Screens (loading must be first page for LVGL startup)",
            "  # ---------------------------------------------------------------------------",
            include_line(
                "screen_loading",
                f"!include ../../common/device/screen_loading{network_suffix}.yaml",
            ),
            include_line(network_screen_key, f"!include {network_screen_path}"),
            include_line("screen_ha", "!include ../../common/device/screen_ha_setup.yaml"),
            include_line("screen_ha_act", "!include ../../common/device/screen_ha_actions.yaml"),
            include_line("screen_setup", "!include ../../common/device/screen_button_setup.yaml"),
            include_line("screen_clock", "!include ../../common/device/screen_clock.yaml"),
            include_line("screen_art", "!include ../../common/device/screen_cover_art.yaml"),
            include_line(
                "screen_camera",
                "!include ../../common/device/screen_camera_screensaver.yaml"
                if device.get("camera_screensaver_supported")
                else "!include ../../common/device/screen_camera_screensaver_disabled.yaml",
            ),
            *(
                [
                    include_line(
                        "image_cards",
                        f"!include ../../common/device/{image_card_package}",
                    )
                ]
                if image_card_package is not None
                else []
            ),
            include_line(
                "screen_notification",
                "!include ../../common/device/screen_notification_popup.yaml",
            ),
            include_line(
                "screen_image_notification",
                "!include ../../common/device/screen_image_notification.yaml",
            ),
            "  # ---------------------------------------------------------------------------",
            "  # Main page and dynamic sensor subscriptions (after setup screens)",
            "  # ---------------------------------------------------------------------------",
            include_line("lvgl", "!include device/lvgl.yaml"),
            include_line("sensors", "!include device/sensors.yaml"),
            "",
        ]
    )
    if device["slug"] in {"guition-esp32-p4-jc8012p4a1-v3", "guition-esp32-p4-jc1060p470-v3"}:
        lines.extend(
            [
                "# V3 production-silicon settings. Keep these outside the generated",
                "# button package section so device-slot regeneration retains them.",
                "external_components:",
                "  - source:",
                "      type: git",
                "      url: ${espcontrol_component_url}",
                "      ref: ${espcontrol_component_ref}",
                "      path: components",
                "    components: [mipi_dsi]",
                "    refresh: 1s",
                "",
                "web_server:",
                "  ota: false",
                "",
            ]
        )
    return "\n".join(lines)


def button_package_block(device: dict) -> str:
    package = device.get("package") or {}
    subpage_chunks = int(package.get("subpageConfigChunks") or 8)
    template = "button_template_4chunk.yaml" if subpage_chunks == 4 else "button_template.yaml"
    lines = [
        "  # BEGIN GENERATED BUTTON PACKAGES",
        "  # Generated by scripts/generate_device_slots.py from devices/manifest.json.",
        f"  # Per-button entity/label/icon ({device['slots']} slots - {device['grid']} grid)",
    ]
    for num in range(1, device["slots"] + 1):
        key = f"  btn_{num}:".ljust(19)
        lines.append(
            f'{key}!include {{ file: ../../common/config/{template}, vars: {{ num: "{num}" }} }}'
        )
    lines.append("  # END GENERATED BUTTON PACKAGES")
    return "\n".join(lines) + "\n"


def replace_package_block(text: str, device: dict) -> str:
    block = button_package_block(device)
    marker = re.compile(
        r"(?ms)^  # BEGIN GENERATED BUTTON PACKAGES\n.*?^  # END GENERATED BUTTON PACKAGES\n"
    )
    if marker.search(text):
        return marker.sub(block, text, count=1)

    legacy = re.compile(
        r"(?ms)^  # Per-button entity/label/icon .*\n"
        r"(?:^  btn_\d+:\s+!include \{ file: ../../common/config/button_template.yaml, vars: \{ num: \"\d+\" \} \}\n)+"
    )
    next_text, count = legacy.subn(block, text, count=1)
    if count != 1:
        raise ValueError(f"Could not find button package block for {device['slug']}")
    return next_text


def button_slot_macro() -> str:
    return (
        "#define BTN_SLOT(n) { button_##n##_config, button_##n, button_##n##_icon_label, "
        "button_##n##_text_label, button_##n##_sensor_container, button_##n##_sensor_label, "
        "button_##n##_unit_label, button_##n##_subpage_label }"
    )


def cfg_lines(device: dict) -> list[str]:
    image_card_count = int(device["image_slot_capacity"])
    lines = [
        "            GridConfig cfg = {};",
    ]
    if "portrait_slots" not in device:
        lines.append(f"            cfg.num_slots = {device['slots']};")
    if "portrait_cols" in device:
        lines.append('            bool portrait = id(screen_rotation_select).current_option() == "90" || id(screen_rotation_select).current_option() == "270";')
        lines.append(f"            cfg.cols = portrait ? {device['portrait_cols']} : {device['cols']};")
        if "portrait_slots" in device:
            lines.append(f"            cfg.num_slots = portrait ? {device['portrait_slots']} : {device['slots']};")
        if device.get("rotate_width_compensation", False):
            lines.append("            cfg.width_compensation_vertical = portrait;")
    else:
        lines.append(f"            cfg.cols = {device['cols']};")
    lines.append("            cfg.subpage_chevrons_enabled = id(subpage_chevrons_enabled).state;")
    base_radius = int(device["package"]["substitutions"]["radius"].removesuffix("px"))
    substitutions = device["package"]["substitutions"]
    curve_keys = ("card_curve_small_radius", "card_curve_medium_radius", "card_curve_large_radius")
    curve_radii = [int(substitutions.get(key, "-1px").removesuffix("px")) for key in curve_keys]
    while curve_radii and curve_radii[-1] == -1:
        curve_radii.pop()
    radius_overrides = "".join(f", {radius}" for radius in curve_radii)
    lines.append(f"            cfg.card_corner_radius = card_curve_radius({base_radius}, id(card_curve_select).current_option(){radius_overrides});")
    if device.get("continuous_card_corners"):
        lines.append("            cfg.continuous_card_corners = true;")
    if device.get("info_only"):
        lines.append("            cfg.info_only = true;")
    if device.get("subpage_chevron_x", 0) != 0:
        lines.append(f"            cfg.subpage_chevron_x = {device['subpage_chevron_x']};")
    if device.get("subpage_chevron_y", 2) != 2:
        lines.append(f"            cfg.subpage_chevron_y = {device['subpage_chevron_y']};")
    if device.get("subpage_chevron_text_width_percent", 94) != 94:
        lines.append(
            f"            cfg.subpage_chevron_text_width_percent = {device['subpage_chevron_text_width_percent']};"
        )
    if device["wrap_tall_labels"]:
        lines.append("            cfg.wrap_tall_labels = true;")
    lines.append(f"            cfg.label_lines = {device['label_lines']};")
    lines.append(f"            cfg.label_lines_tall = {device['label_lines_tall']};")
    if device.get("width_compensation_percent", 100) != 100:
        lines.append(f"            cfg.width_compensation_percent = {device['width_compensation_percent']};")
    if device.get("text_width_compensation_percent", 100) != 100:
        lines.append(f"            cfg.text_width_compensation_percent = {device['text_width_compensation_percent']};")
    if device.get("volume_width_compensation_percent", 100) != 100:
        lines.append(
            f"            cfg.volume_width_compensation_percent = {device['volume_width_compensation_percent']};"
        )
    if device.get("media_artwork_width_compensation_percent", 100) != 100:
        lines.append(
            f"            cfg.media_artwork_width_compensation_percent = {device['media_artwork_width_compensation_percent']};"
        )
    modal = device["modal"]
    modal_family = {
        "compact-square": "COMPACT_SQUARE",
        "large-square": "LARGE_SQUARE",
        "compact-portrait": "COMPACT_PORTRAIT",
        "wide-landscape": "WIDE_LANDSCAPE",
        "large-landscape": "LARGE_LANDSCAPE",
    }[modal["layoutFamily"]]
    modal_density = {
        "compact": "COMPACT",
        "comfortable": "COMFORTABLE",
        "spacious": "SPACIOUS",
    }[modal["density"]]
    modal_memory_tier = {
        "standard": "STANDARD",
        "constrained": "CONSTRAINED",
    }[modal["memoryTier"]]
    lines.append(
        "            cfg.modal_profile.layout_family = "
        f"DisplayModalLayoutFamily::{modal_family};"
    )
    lines.append(
        "            cfg.modal_profile.density = "
        f"DisplayModalDensity::{modal_density};"
    )
    lines.append(
        "            cfg.modal_profile.memory_tier = "
        f"DisplayModalMemoryTier::{modal_memory_tier};"
    )
    lines.append(
        "            cfg.modal_profile.base_touch_target = "
        f"{modal['baseTouchTarget']};"
    )
    if device.get("color_correction"):
        correction = device["color_correction"]
        lines.append(f"            cfg.color_correction_red_percent = {correction['red']};")
        lines.append(f"            cfg.color_correction_green_percent = {correction['green']};")
        lines.append(f"            cfg.color_correction_blue_percent = {correction['blue']};")
    lines.append(f"            cfg.icon_font = id({device['icon_font']})->get_lv_font();")
    lines.append(f"            cfg.sp_sensor_font = id({device['sensor_font']})->get_lv_font();")
    lines.append(f"            cfg.sp_large_sensor_font = id({device['large_sensor_font']})->get_lv_font();")
    lines.append(f"            cfg.large_sensor_unit_offset_percent = {device['large_sensor_unit_offset_percent']};")
    lines.append(f"            cfg.media_title_font = id({device['media_title_font']})->get_lv_font();")
    if device.get("media_control_title_font"):
        lines.append(
            f"            cfg.media_control_title_font = id({device['media_control_title_font']})->get_lv_font();"
        )
    if device.get("media_cover_art_title_font"):
        lines.append(
            f"            cfg.media_cover_art_title_font = id({device['media_cover_art_title_font']})->get_lv_font();"
        )
    if device.get("media_cover_art_artist_font"):
        lines.append(
            f"            cfg.media_cover_art_artist_font = id({device['media_cover_art_artist_font']})->get_lv_font();"
        )
    lines.append(f"            cfg.volume_number_font = id({device['volume_number_font']})->get_lv_font();")
    if device.get("volume_number_compact_font"):
        lines.append(
            f"            cfg.volume_number_compact_font = id({device['volume_number_compact_font']})->get_lv_font();"
        )
    lines.append(f"            cfg.volume_label_font = id({device['volume_label_font']})->get_lv_font();")
    if device.get("small_text_font"):
        lines.append(f"            cfg.small_text_font = id({device['small_text_font']})->get_lv_font();")
    if device.get("climate_card_icon_font"):
        lines.append(
            f"            cfg.climate_card_icon_font = id({device['climate_card_icon_font']})->get_lv_font();"
        )
    if device.get("subpage_chevron_font"):
        lines.append(
            f"            cfg.subpage_chevron_font = id({device['subpage_chevron_font']})->get_lv_font();"
        )
    if device.get("climate_option_title_font"):
        lines.append(
            f"            cfg.climate_option_title_font = id({device['climate_option_title_font']})->get_lv_font();"
        )
    if device.get("climate_option_value_font"):
        lines.append(
            f"            cfg.climate_option_value_font = id({device['climate_option_value_font']})->get_lv_font();"
        )
    lines.append("            cfg.temperature_unit = id(temperature_unit_select).current_option();")
    lines.append("            cfg.timezone = id(timezone_select).current_option();")
    lines.append("            cfg.begin_display_takeover = [](espcontrol::DisplayTakeoverKind kind) {")
    lines.append("              id(display_takeover_begin).execute(static_cast<int>(kind));")
    lines.append("            };")
    lines.append("            cfg.end_display_takeover = [](espcontrol::DisplayTakeoverKind kind) {")
    lines.append("              id(display_takeover_end).execute(static_cast<int>(kind));")
    lines.append("            };")
    if image_card_count > 0:
        lines.append("            static esphome::artwork_image::ArtworkImage *image_card_downloaders[] = {")
        for num in range(1, image_card_count + 1):
            lines.append(f"              id(image_card_download_{num}),")
        lines.append("            };")
        lines.append("            cfg.image_card_images = image_card_downloaders;")
        lines.append("            cfg.image_card_modal_image = id(image_card_modal_download_1);")
        lines.append(f"            cfg.image_card_image_count = {image_card_count};")
    if device.get("image_card_diagnostics"):
        lines.append("            cfg.image_card_diagnostics = true;")
    lines.append("            register_webhook_sender([](const std::string &url, const std::string &method, const std::string &body, const std::vector<esphome::http_request::Header> &headers) {")
    lines.append("              auto response = id(http_req).start(url, method, body, headers);")
    lines.append("              if (response == nullptr) {")
    lines.append("                ESP_LOGW(\"webhook\", \"Webhook %s request failed to start\", method.c_str());")
    lines.append("                return false;")
    lines.append("              }")
    lines.append("              int status = response->status_code;")
    lines.append("              response->end();")
    lines.append("              if (!esphome::http_request::is_success(status)) {")
    lines.append("                ESP_LOGW(\"webhook\", \"Webhook %s returned HTTP %d\", method.c_str(), status);")
    lines.append("                return false;")
    lines.append("              }")
    lines.append("              ESP_LOGI(\"webhook\", \"Webhook %s returned HTTP %d\", method.c_str(), status);")
    lines.append("              return true;")
    lines.append("            });")
    lines.append("            set_width_compensation_vertical_axis(cfg.width_compensation_vertical);")
    lines.append("            set_text_width_compensation_percent(cfg.text_width_compensation_percent);")
    lines.append("            apply_text_width_compensation(id(display_time));")
    lines.append("            apply_text_width_compensation(id(temperatures));")
    lines.append("            apply_text_width_compensation(id(clock_label));")
    return lines


def native_scene_block(device: dict) -> str:
    lines = [
        "            // BEGIN GENERATED NATIVE GRID WIRING",
        "            // Generated by scripts/generate_device_slots.py from devices/manifest.json.",
        f"            {button_slot_macro()}",
        "            BtnSlot slots[] = {",
    ]
    for num in range(1, device["slots"] + 1):
        lines.append(f"              BTN_SLOT({num}),")
    lines.extend(
        [
            "            };",
            "            #undef BTN_SLOT",
            *cfg_lines(device),
            "            const bool native_started = espcontrol::pages::page_native_device_start(",
            "                *id(espcontrol_app), slots, cfg, id(main_page)->obj, id(button_on_color).state,",
            "                {[]() { return !id(connectivity_setup_display_active) && id(screen_rotation_ready); },",
            "                 []() { return !id(screensaver_wake_touch_guard_active); },",
            "                 cfg.begin_display_takeover, cfg.end_display_takeover, id(screen_off_page)->obj},",
            '                esphome::App.get_friendly_name().c_str(), "${firmware_version}");',
            '            if (!native_started) ESP_LOGE("pooled_scene", "Native display startup failed; configuration writes are blocked");',
            "            // END GENERATED NATIVE GRID WIRING",
        ]
    )
    return "\n".join(lines)


def refresh_block(device: dict, marker: str = "REFRESH GRID") -> str:
    lines = [
        f"          // BEGIN GENERATED {marker} WIRING",
        "          // Generated by scripts/generate_device_slots.py from devices/manifest.json.",
        "          // Setup pages own the display until connectivity is configured.",
        "          // There is no visible grid to refresh during that flow.",
        "          if (id(connectivity_setup_display_active)) {",
        f'            ESP_LOGI("sensors", "Skipping {marker.lower()} during connectivity onboarding");',
        "            return;",
        "          }",
        f"          {button_slot_macro()}",
        "          BtnSlot slots[] = {",
    ]
    for num in range(1, device["slots"] + 1):
        lines.append(f"            BTN_SLOT({num}),")
    lines.extend(
        [
            "          };",
            "          #undef BTN_SLOT",
            "          if (!id(screen_rotation_ready)) return;",
            *["          " + line[12:] if line.startswith("            ") else line for line in cfg_lines(device)],
            "          id(espcontrol_app).request_configuration_text_refresh();",
        "          auto* native = espcontrol::pages::page_native_device();",
            "          if (!native || !native->refresh(cfg, id(button_on_color).state))",
            '            ESP_LOGW("pooled_scene", "Display view refresh could not be prepared");',
            f"          // END GENERATED {marker} WIRING",
        ]
    )
    return "\n".join(lines)


def display_sensor_subscription_script() -> str:
    """Use the current sensor settings at boot and after live configuration changes."""
    return """  - id: refresh_display_sensor_subscriptions
    mode: single
    then:
      - lambda: |-
          lv_obj_t *temperature_labels[] = {
            id(temperatures),
          };
          grid_phase3(
            id(indoor_temp_enable).state,
            id(outdoor_temp_enable).state,
            id(indoor_temp_entity).state,
            id(outdoor_temp_entity).state,
            id(clock_bar_temperature_entities).state,
            &id(indoor_temp), &id(outdoor_temp),
            temperature_labels,
            1,
            id(main_page)->obj,
            id(presence_sensor_entity).state,
            &id(presence_detected),
            id(screen_schedule_sensor_entity).state,
            &id(schedule_presence_detected),
            id(media_player_sleep_prevention_entity).state,
            &id(media_player_playing),
            []() {
              return clock_bar_should_show(
                  id(clock_bar_enabled).state,
                  id(main_page)->obj,
                  id(espcontrol_app).display().current_mode(),
                  id(espcontrol_app).display().target_schedule_inactive());
            },
            []() {
              id(screensaver_presence_wake).execute();
            },
            []() {
              id(screensaver_presence_sleep).execute();
            },
            []() {
              id(screen_schedule_check).execute();
            },
            []() {
              return id(outdoor_temp_enable).state;
            });
          ha_reannounce_state_subscriptions();
"""


def script_block(device: dict) -> str:
    return "\n".join(
        [
            "script:",
            "  - id: refresh_button_grid",
            "    mode: restart",
            "    then:",
            "      - delay: 3s",
            "      - script.execute: apply_button_grid",
            "  - id: apply_button_grid",
            "    mode: single",
            "    then:",
            "      - lambda: |-",
            refresh_block(device),
            "      - script.execute: clock_bar_apply",
            "  - id: refresh_subpage_grid",
            "    mode: restart",
            "    then:",
            "      - delay: 3s",
            "      - script.execute: apply_button_grid",
            "",
            display_sensor_subscription_script(),
            "",
        ]
    )


def replace_native_startup(text: str, device: dict) -> str:
    # Replace the complete YAML C++ action, including old calls outside the
    # generated markers. Stop at the next action so clock/time setup survives.
    native = re.compile(
        r"(?m)^        # (?:Phase 1:[^\n]*|Native scene startup)\n"
        r"        - lambda: \|-\n(?:^            [^\n]*\n|^\n)*"
    )
    block = "        # Native scene startup\n        - lambda: |-\n" + native_scene_block(device) + "\n"
    text, count = native.subn(lambda _: block, text, count=1)
    if count != 1:
        raise ValueError(f"Could not find native startup wiring for {device['slug']}")
    phase2 = re.compile(
        r"(?m)^        # Phase 2:[^\n]*\n"
        r"        - lambda: \|-\n(?:^            [^\n]*\n|^\n)*"
    )
    return phase2.sub("", text, count=1)


def replace_script_block(text: str, device: dict) -> str:
    block = script_block(device)
    marker = re.compile(r"(?ms)^script:\n.*?(?=^esphome:)")
    if marker.search(text):
        return marker.sub(block + "\n", text, count=1)
    insert_at = text.find("\nesphome:")
    if insert_at < 0:
        raise ValueError(f"Could not find esphome block for {device['slug']}")
    return text[: insert_at + 1] + block + text[insert_at + 1 :]


def replace_sensor_blocks(text: str, device: dict) -> str:
    text = replace_script_block(text, device)
    text = re.sub(
        r"(?ms)^        # Phase 3: Temperature \+ presence subscriptions\n"
        r"        - lambda: \|-\n.*?(?=^        - delay: 500ms)",
        "        # Bind display sensors after the initial grid is ready.\n"
        "        - script.execute: refresh_display_sensor_subscriptions\n",
        text,
    )
    text = replace_native_startup(text, device)
    text = re.sub(
        r"(?m)^              id\(button_on_color\)\.state,\n"
        r"              id\(button_off_color\)\.state,\n"
        r"              id\(sensor_card_color\)\.state,\n"
        r"              id\(main_page\)->obj\);$",
        "              id(button_on_color).state,\n              id(main_page)->obj);",
        text,
    )
    text = re.sub(
        r"(?m)^            id\(button_on_color\)\.state,\n"
        r"            id\(button_off_color\)\.state,\n"
        r"            id\(sensor_card_color\)\.state,\n"
        r"            id\(main_page\)->obj\);$",
        "            id(button_on_color).state,\n            id(main_page)->obj);",
        text,
    )
    text = re.sub(
        r"(?m)^(              temperature_labels,\n)              6,",
        r"\1              1,",
        text,
    )
    return text


def update(path: Path, new_text: str, check: bool, changed: list[Path]) -> None:
    old_text = path.read_text(encoding="utf-8") if path.exists() else None
    if old_text == new_text:
        return
    changed.append(path)
    if not check:
        path.write_text(new_text, encoding="utf-8")


def assert_marker_pair(text: str, path: Path, start: str, end: str) -> None:
    start_count = text.count(start)
    end_count = text.count(end)
    if start_count != 1 or end_count != 1 or text.find(start) > text.find(end):
        rel = path.relative_to(ROOT)
        raise ValueError(f"{rel} must contain one ordered generated block: {start} / {end}")


def assert_optional_marker_pair(text: str, path: Path, start: str, end: str) -> None:
    if start not in text and end not in text:
        return
    assert_marker_pair(text, path, start, end)


def assert_generated_block_markers(package_path: Path, sensor_path: Path) -> None:
    package_text = package_path.read_text(encoding="utf-8")
    sensor_text = sensor_path.read_text(encoding="utf-8")
    assert_marker_pair(package_text, package_path, "BEGIN GENERATED BUTTON PACKAGES", "END GENERATED BUTTON PACKAGES")
    assert_optional_marker_pair(sensor_text, sensor_path, "BEGIN GENERATED REFRESH GRID WIRING", "END GENERATED REFRESH GRID WIRING")
    assert_optional_marker_pair(sensor_text, sensor_path, "BEGIN GENERATED SUBPAGE REFRESH WIRING", "END GENERATED SUBPAGE REFRESH WIRING")
    if "BEGIN GENERATED NATIVE GRID WIRING" in sensor_text:
        assert_marker_pair(sensor_text, sensor_path, "BEGIN GENERATED NATIVE GRID WIRING", "END GENERATED NATIVE GRID WIRING")
    else:
        # Accept the previous generated format only as migration input.
        assert_marker_pair(sensor_text, sensor_path, "BEGIN GENERATED PHASE 1 GRID WIRING", "END GENERATED PHASE 1 GRID WIRING")
        assert_marker_pair(sensor_text, sensor_path, "BEGIN GENERATED PHASE 2 GRID WIRING", "END GENERATED PHASE 2 GRID WIRING")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="fail if generated YAML is stale")
    args = parser.parse_args()

    changed: list[Path] = []
    update(ROOT / "components/espcontrol/device_ui_limits_generated.h",
           render_header(), args.check, changed)
    for device in slot_devices():
        slug = device["slug"]
        package_path = ROOT / "devices" / slug / "packages.yaml"
        sensor_path = ROOT / "devices" / slug / "device" / "sensors.yaml"
        try:
            assert_generated_block_markers(package_path, sensor_path)
        except ValueError as exc:
            print(f"ERROR: {exc}", file=sys.stderr)
            return 1

        update(package_path, package_file_text(device), args.check, changed)

        sensor_text = sensor_path.read_text(encoding="utf-8")
        update(sensor_path, replace_sensor_blocks(sensor_text, device), args.check, changed)

    if args.check and changed:
        for path in changed:
            print(f"Generated YAML is stale: {path.relative_to(ROOT)}", file=sys.stderr)
        return 1

    if changed:
        for path in changed:
            print(f"updated {path.relative_to(ROOT)}")
    else:
        print("Device YAML is up to date.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
