"""ESPHome external component stub for espcontrol.

Registers the early panel identity component, central EspControlApp component,
and include path for compatibility headers used by device YAML.
EspControlApp owns long-lived firmware services while YAML continues to supply
device-specific wiring.
"""
import esphome.codegen as cg
from esphome.components import ota, text
from esphome.components.esp32 import (
    CONF_SDKCONFIG_OPTIONS,
    VARIANT_ESP32P4,
    VARIANT_ESP32S3,
    add_idf_sdkconfig_option,
    get_esp32_variant,
)
import esphome.config_validation as cv
from esphome import pins
from esphome.const import CONF_FRAMEWORK, CONF_ID, CONF_NUMBER, __version__
from esphome.core import CORE, CoroPriority, Version, coroutine_with_priority
import os

CODEOWNERS = ["@jtenniswood"]
AUTO_LOAD = ["mdns", "json", "socket"]

CONF_ACTION_RESPONSES = "action_responses"
CONF_GPIO_RELAY_PINS = "gpio_relay_pins"

# Expansion pins verified against board pinouts and the device packages.
_GPIO_RELAY_PINS_BY_PROFILE = {
    "guition-esp32-p4-jc1060p470": (1, 2, 3),
    "guition-esp32-p4-jc1060p470-v2": (1, 2, 3),
    "guition-esp32-p4-jc1060p470-v3": (1, 2, 3),
    "guition-esp32-p4-jc4880p443": (28, 29, 30),
    "guition-esp32-p4-jc4880p443-v3": (28, 29, 30),
    "guition-esp32-p4-jc8012p4a1": (2, 3, 4),
    "guition-esp32-p4-jc8012p4a1-v2": (2, 3, 4),
    "guition-esp32-p4-jc8012p4a1-v3": (2, 3, 4),
    "esp32-p4-86": (2, 3, 4),
    "esp32-p4-86-v3": (2, 3, 4),
}
CONF_PANEL_CONFIG = "panel_config"
CONF_DEVICE_PROFILE = "device_profile"
CONF_BUTTON_ORDER = "button_order"
CONF_BUTTON_ON_COLOR = "button_on_color"
CONF_BUTTONS = "buttons"
CONF_CONFIG = "config"
CONF_SUBPAGE_CHUNKS = "subpage_chunks"
CONF_STORAGE = "storage"
CONF_WEB_AUTH_USERNAME = "web_auth_username"
CONF_WEB_AUTH_PASSWORD = "web_auth_password"

espcontrol_ns = cg.global_ns.namespace("espcontrol")
EspControlApp = espcontrol_ns.class_("EspControlApp", cg.Component)
PanelIdentity = espcontrol_ns.class_("PanelIdentity", cg.Component)
PanelConfigField = espcontrol_ns.namespace("configuration").class_("PanelConfigField", text.Text, cg.Component)
ResetBoot = espcontrol_ns.namespace("reset").class_("ResetBoot", cg.Component)

PANEL_CONFIG_BUTTON_SCHEMA = cv.Schema(
    {
        cv.Required(CONF_CONFIG): cv.use_id(PanelConfigField),
        cv.Required(CONF_SUBPAGE_CHUNKS): cv.All(
            cv.ensure_list(cv.use_id(PanelConfigField)), cv.Length(min=4, max=8)
        ),
    }
)

PANEL_CONFIG_SCHEMA = cv.Schema(
    {
        cv.Required(CONF_DEVICE_PROFILE): cv.string_strict,
        cv.Required(CONF_BUTTON_ORDER): cv.use_id(PanelConfigField),
        cv.Optional(CONF_BUTTON_ON_COLOR): cv.use_id(PanelConfigField),
        cv.Required(CONF_BUTTONS): cv.All(
            cv.ensure_list(PANEL_CONFIG_BUTTON_SCHEMA), cv.Length(min=1, max=32)
        ),
        cv.Optional(CONF_STORAGE, default="nvs"): cv.one_of(
            "nvs", "card_images", lower=True
        ),
    }
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_ID): cv.declare_id(EspControlApp),
        cv.GenerateID("identity_id"): cv.declare_id(PanelIdentity),
        cv.GenerateID("reset_boot_id"): cv.declare_id(ResetBoot),
        cv.Optional(CONF_ACTION_RESPONSES, default=True): cv.boolean,
        cv.Optional(CONF_PANEL_CONFIG): PANEL_CONFIG_SCHEMA,
        cv.Optional(CONF_GPIO_RELAY_PINS): cv.All(
            cv.ensure_list(cv.All(cv.string_strict, pins.internal_gpio_output_pin_schema)),
            cv.Length(min=1, max=3),
        ),
        cv.Optional(CONF_WEB_AUTH_USERNAME, default=""): cv.string_strict,
        cv.Optional(CONF_WEB_AUTH_PASSWORD, default=""): cv.sensitive(cv.string_strict),
    }
).extend(cv.COMPONENT_SCHEMA)


def _consume_endpoint_socket(config):
    from esphome.components import socket

    consume = getattr(socket, "consume_sockets", None)
    if consume is not None:
        consume(1, "ha_endpoint_probe")(config)
    return config


def _validate_gpio_relay_pins(config):
    selected = config.get(CONF_GPIO_RELAY_PINS)
    if selected is None:
        return config
    profile = config.get(CONF_PANEL_CONFIG, {}).get(CONF_DEVICE_PROFILE)
    allowed = _GPIO_RELAY_PINS_BY_PROFILE.get(profile)
    if get_esp32_variant() != VARIANT_ESP32P4 or not allowed:
        raise cv.Invalid("GPIO Relay cards are unsupported on this device", path=[CONF_GPIO_RELAY_PINS])
    for index, pin in enumerate(selected):
        if pin[CONF_NUMBER] not in allowed:
            choices = ", ".join(f"GPIO{number}" for number in allowed)
            raise cv.Invalid(f"Choose a GPIO relay pin from {choices}", path=[CONF_GPIO_RELAY_PINS, index])
    return config


def _validate_sdk_version(config):
    from .sdk_compatibility import check_sdk_version

    try:
        check_sdk_version(Version.parse(__version__))
    except ValueError as error:
        raise cv.Invalid(str(error)) from error
    return config


CONFIG_SCHEMA = cv.All(CONFIG_SCHEMA, _validate_sdk_version, _validate_gpio_relay_pins, _consume_endpoint_socket)


@coroutine_with_priority(CoroPriority.FINAL)
async def _apply_psram_allocator_choice():
    # ESPHome's PSRAM codegen enables capability-only allocation after it
    # reads the framework options. Reapply the panel's explicit malloc choice.
    options = CORE.config["esp32"][CONF_FRAMEWORK][CONF_SDKCONFIG_OPTIONS]
    if options.get("CONFIG_SPIRAM_USE_MALLOC") == "y" and options.get("CONFIG_SPIRAM_USE_CAPS_ALLOC") == "n":
        add_idf_sdkconfig_option("CONFIG_SPIRAM_USE_CAPS_ALLOC", False)


@coroutine_with_priority(CoroPriority.DIAGNOSTICS)
async def to_code(config):
    # Run before safe_mode's early return and before any preference consumers.
    if CORE.config.get("preferences", {}).get("rtc_storage", False):
        raise cv.Invalid("EspControl reset requires flash preferences; remove preferences.rtc_storage")
    CORE.add_job(_apply_psram_allocator_choice)
    version = Version.parse(__version__)
    if (version.major, version.minor) >= (2027, 1):
        from .panel_identity_codegen import use_mutable_app_names

        use_mutable_app_names()
    if (version.major, version.minor) >= (2026, 12):
        cg.add_define("ESPCONTROL_SDK_HA_ACTION_IDS")
        const_qualifier = "" if (version.major, version.minor) >= (2027, 1) else "K"
        cg.add_build_flag(f"-Wl,--wrap=_ZN{const_qualifier}7esphome3api9APIServer13get_state_subEj")
    if request_ota_listener := getattr(ota, "request_ota_state_listeners", None):
        request_ota_listener()
    else:
        cg.add_define("USE_OTA_STATE_LISTENER")
    if (get_esp32_variant() == VARIANT_ESP32P4 and
            config.get(CONF_PANEL_CONFIG, {}).get(CONF_DEVICE_PROFILE) in ("esp32-p4-86", "esp32-p4-86-v3")):
        cg.add_define("ESPCONTROL_RESTART_ON_PRIMARY_CORE")
        cg.add_build_flag("-Wl,--wrap=esp_restart")
    if get_esp32_variant() == VARIANT_ESP32P4:
        cg.add_define("ESPCONTROL_P4_RESTART_WORKAROUND")
        cg.add_build_flag("-Wl,--wrap=esp_restart_noos")
    # Pooled labels can retain the pinned LVGL refresh descriptors. With no
    # selected bank these wrappers forward every call unchanged.
    for operation in ("lv_display_add_event_cb", "lv_display_remove_event_cb_with_user_data"):
        cg.add_build_flag(f"-Wl,--wrap={operation}")
    for operation in ("begin", "end", "abort"):
        cg.add_build_flag(f"-Wl,--wrap=esp_ota_{operation}")
    if "esp32_hosted" in CORE.config:
        # ESP-Hosted 3.x redirects the legacy API to the new linker symbol.
        if (version.major, version.minor) >= (2026, 11):
            cg.add_define("ESPCONTROL_HOSTED_OTA_V3")
            cg.add_build_flag("-Wl,--wrap=eh_host_cp_ota_begin")
        else:
            cg.add_build_flag("-Wl,--wrap=esp_hosted_slave_ota_begin")
    cg.add_global(cg.RawStatement('#include "esphome/components/espcontrol/device_reset.h"'), prepend=True)
    if "captive_portal" in CORE.config and "web_server" in CORE.config:
        from esphome.components import wifi

        wifi.request_wifi_scan_results()
        if (version.major, version.minor) >= (2027, 1):
            wifi.request_scan_results_listener()
        else:
            wifi.request_wifi_scan_results_listener()
    compiled_networks = bool(CORE.config.get("wifi", {}).get("networks", []))
    # Directly configured ESPHome web authentication must protect our native
    # endpoints too, even when the convenience auth add-on was not included.
    web_auth = CORE.config.get("web_server", {}).get("auth", {})
    username = web_auth.get("username", config[CONF_WEB_AUTH_USERNAME])
    password = web_auth.get("password", config[CONF_WEB_AUTH_PASSWORD])
    cg.add(espcontrol_ns.namespace("reset").early_startup(
        compiled_networks, username, password))
    reset_boot = cg.new_Pvariable(config["reset_boot_id"])
    await cg.register_component(reset_boot, {})
    identity = cg.new_Pvariable(config["identity_id"])
    await cg.register_component(identity, config)
    cg.add(identity.set_web_auth_credentials(username, password))
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_web_auth_credentials(username, password))
    from .custom_icons import custom_icon_codepoints
    custom_icons = custom_icon_codepoints(CORE.config.get("font", []))
    if custom_icons:
        cg.add(var.set_custom_icons(custom_icons))

    panel_config = config.get(CONF_PANEL_CONFIG)
    if panel_config is not None:
        # Every translation unit includes these generated defines through the
        # component header, so the application's field layout stays consistent.
        cg.add_define(
            "ESPCONTROL_PANEL_CONFIG_TEXT_SLOT_COUNT", len(panel_config[CONF_BUTTONS])
        )
        cg.add_define(
            "ESPCONTROL_PANEL_CONFIG_TEXT_CHUNK_COUNT",
            max(
                len(button[CONF_SUBPAGE_CHUNKS])
                for button in panel_config[CONF_BUTTONS]
            ),
        )
        if panel_config[CONF_STORAGE] == "card_images":
            cg.add(var.set_panel_config_card_images_storage(True))
        cg.add(var.set_panel_config_device_profile(panel_config[CONF_DEVICE_PROFILE]))
        button_order = await cg.get_variable(panel_config[CONF_BUTTON_ORDER])
        cg.add(var.set_panel_config_button_order(button_order))
        if CONF_BUTTON_ON_COLOR in panel_config:
            button_on_color = await cg.get_variable(panel_config[CONF_BUTTON_ON_COLOR])
            cg.add(var.set_panel_config_button_on_color(button_on_color))
        for slot, button_sources in enumerate(panel_config[CONF_BUTTONS], start=1):
            button = await cg.get_variable(button_sources[CONF_CONFIG])
            subpages = [
                await cg.get_variable(source)
                for source in button_sources[CONF_SUBPAGE_CHUNKS]
            ]
            cg.add(var.set_panel_config_button(slot, button, *subpages))

    if CONF_GPIO_RELAY_PINS in config:
        cg.add_define("USE_ESPCONTROL_GPIO_RELAYS")
        pin_mask = 0
        for pin in config[CONF_GPIO_RELAY_PINS]:
            pin_mask |= 1 << pin[CONF_NUMBER]
        cg.add(var.set_gpio_relay_pin_mask(pin_mask))

    if panel_config is not None and "web_server" in CORE.config:
        from .backup import configured_backup_fields, register_backup
        await register_backup(panel_config, cg, CORE.config)
        for section, field, domain, entity_id in configured_backup_fields(CORE.config):
            if (section, field, domain) == ("settings", "screen_rotation", "select"):
                cg.add_global(cg.RawStatement(
                    '#include "esphome/components/espcontrol/mcp_screen_rotation.h"'
                ), prepend=True)
                rotation = await cg.get_variable(entity_id)
                cg.add(espcontrol_ns.namespace("mcp").track_screen_rotation(rotation))
                break

    for update_config in CORE.config.get("update", []):
        update_entity = await cg.get_variable(update_config[CONF_ID])
        cg.add(espcontrol_ns.namespace("reset").watch_update(update_entity))

    # ESPHome's native ESP-IDF generator only forwards -D and -W entries from
    # esphome.build_flags. Use the C++ flag channel for the S3 so Xtensa can
    # reach the literals in the generated display and modal code.
    if get_esp32_variant() == VARIANT_ESP32S3:
        if CORE.using_toolchain_platformio:
            cg.add_build_flag("-mtext-section-literals")
        else:
            cg.add_cxx_build_flag("-mtext-section-literals")

    comp_dir = os.path.dirname(os.path.abspath(__file__))
    if CORE.using_toolchain_platformio:
        cg.add_build_flag(f"-I{comp_dir}")
    comp_include_dir = comp_dir.replace("\\", "/")
    cg.add_global(
        cg.RawStatement('#include "esphome/components/espcontrol/espcontrol_app.h"'),
        prepend=True,
    )
    cg.add_global(
        cg.RawStatement('#include "esphome/components/espcontrol/lvgl_object_flags.h"'),
        prepend=True,
    )
    # The audited nonvirtual state handler is called across SDK object files.
    # Preserve its decoder/authentication gate; the version-pinned wrapper uses
    # the original handler whenever a prepared native lookup is unavailable.
    cg.add_build_flag(
        "-Wl,--wrap=_ZN7esphome3api13APIConnection32on_home_assistant_state_responseERKNS0_26HomeAssistantStateResponseE"
    )
    cg.add_global(cg.RawStatement(f'#include "{comp_include_dir}/clock_bar.h"'), prepend=True)
    cg.add_global(cg.RawStatement(f'#include "{comp_include_dir}/backlight.h"'), prepend=True)
    cg.add_global(
        cg.RawStatement('#include "esphome/components/espcontrol/photo_slideshow_progress.h"'),
        prepend=True,
    )
    cg.add_global(
        cg.RawStatement('#include "esphome/components/espcontrol/theme_settings.h"'),
        prepend=True,
    )
    cg.add_global(cg.RawStatement(f'#include "{comp_include_dir}/cover_art.h"'), prepend=True)
    if config[CONF_ACTION_RESPONSES]:
        cg.add_define("USE_API_HOMEASSISTANT_ACTION_RESPONSES")
        cg.add_define("USE_API_HOMEASSISTANT_ACTION_RESPONSES_JSON")
