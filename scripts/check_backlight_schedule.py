#!/usr/bin/env python3
"""Check backlight startup persistence and interrupted-fade recovery."""

from pathlib import Path
import subprocess
import tempfile
import textwrap
import yaml


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "common" / "addon" / "backlight_schedule.yaml"
FADE_SOURCE = ROOT / "common" / "addon" / "backlight.yaml"


def check_entity_wiring(source: str) -> None:
    """Keep HA and web writes on the same restored ESPHome entities."""
    class Loader(yaml.SafeLoader):
        pass

    Loader.add_constructor("!lambda", lambda loader, node: loader.construct_scalar(node))
    package = yaml.load(source, Loader)

    def entity(section: str, entity_id: str) -> dict:
        return next(item for item in package[section] if item.get("id") == entity_id)

    wake = entity("number", "schedule_wake_brightness")
    assert (wake["min_value"], wake["max_value"], wake["step"]) == (1, 100, 1)
    assert wake["initial_value"] == 10 and wake["restore_value"] is True

    for entity_id in ("screen_theme_mode", "screen_theme_auto_method"):
        item = entity("select", entity_id)
        assert not item.get("internal", False), f"{entity_id} must be visible in HA"
        assert item["restore_value"] is True
        assert {"script.execute": "theme_settings_refresh"} in item["on_value"]["then"]

    assert entity("select", "screen_theme_mode")["options"] == ["Dark", "Light", "Auto"]
    assert entity("select", "screen_theme_auto_method")["options"] == [
        "Time", "Sunrise / Sunset"
    ]
    for entity_id in ("screen_theme_light_start", "screen_theme_dark_start"):
        item = entity("text", entity_id)
        assert not item.get("internal", False) and item["restore_value"] is True
        actions = item["set_action"]
        assert "parse_theme_time" in actions[0]["lambda"]
        assert f"id({entity_id}).publish_state(x);" in actions[0]["lambda"]
        assert "id(theme_settings_refresh).execute();" in actions[0]["lambda"]

    for entity_id in ("screen_theme_sunrise_offset", "screen_theme_sunset_offset"):
        item = entity("number", entity_id)
        assert not item.get("internal", False) and item["restore_value"] is True
        assert (item["min_value"], item["max_value"], item["step"]) == (-180, 180, 1)
        actions = item["set_action"]
        assert "parse_theme_sun_offset" in actions[0]["lambda"]
        assert f"id({entity_id}).publish_state(x);" in actions[0]["lambda"]
        assert "id(theme_settings_refresh).execute();" in actions[0]["lambda"]

    active = entity("text_sensor", "screen_active_theme")
    assert not active.get("internal", False)
    refresh = entity("script", "theme_settings_refresh")["then"][0]["lambda"]
    assert "apply_theme_resolution" in refresh
    assert "id(screen_active_theme).publish_state(active);" in refresh
    assert "parse_theme_sun_offset" in refresh and "&& offsets_valid" in refresh
    migration = package["esphome"]["on_boot"][0]["then"][0]["lambda"]
    assert "make_entity_preference<size_t>()" in migration
    assert "preference.load(&old_index)" in migration and "migrate_legacy_theme_index" in migration
    print("theme HA entity persistence and refresh wiring: ok")


def force_off_adapter(source: str) -> str:
    """Exercise the production off guard and actions, including legacy guards."""
    class Loader(yaml.SafeLoader):
        pass

    Loader.add_constructor("!lambda", lambda loader, node: loader.construct_scalar(node))
    scripts = yaml.load(source[source.index("script:\n"):], Loader)["script"]
    script = next(item for item in scripts if item["id"] == "backlight_force_display_off")

    def actions(items):
        result = []
        for item in items:
            kind, value = next(iter(item.items()))
            if kind == "if":
                condition = value["condition"]
                if "light.is_on" in condition:
                    predicate = f"return id({condition['light.is_on']}).current_values.is_on();"
                else:
                    predicate = condition["lambda"]
                result.append(f"if (([&] {{ {predicate} }})()) {{ {actions(value['then'])} }}")
            elif kind == "light.turn_off":
                assert value["transition_length"] == "0s"
                result.append(f"{{ auto call = id({value['id']}).turn_off(); "
                              "call.set_transition_length(0); call.perform(); }")
            elif kind == "output.turn_off":
                result.append(f"id({value}).turn_off();")
            elif kind == "lambda":
                result.append(value)
            else:
                raise ValueError(f"Unsupported off action: {kind}")
        return "\n".join(result)

    return actions(script["then"])


def check_recovery(source: str) -> None:
    # Exercise the actual YAML write/skip logic with the real display controller
    # and fade sampler, while replacing ESPHome's light with a host test double.
    script = source.index("  - id: backlight_apply_brightness")
    wake_start = source.index("pct = id(schedule_wake_brightness).state;", script)
    wake_end = source.index("} else if", wake_start)
    start = source.index("          float target = pct / 100.0f;", script)
    end = source.index("\n\n", start)
    fade_source = FADE_SOURCE.read_text(encoding="utf-8")
    fade_script = fade_source.index("  - id: backlight_fade_current_ui_to_black")
    fade_start = fade_source.index("          float brightness =", fade_script)
    fade_end = fade_source.index("      - while:", fade_start)
    with tempfile.TemporaryDirectory(prefix="backlight-recovery-") as directory:
        output = Path(directory)
        (output / "backlight_wake_brightness.inc").write_text(
            source[wake_start:wake_end], encoding="utf-8"
        )
        (output / "backlight_force_off.inc").write_text(
            force_off_adapter(fade_source), encoding="utf-8"
        )
        (output / "backlight_brightness_adapter.inc").write_text(
            textwrap.dedent(source[start:end]).replace(
                "->write_state(id(display_backlight))", "->write_state(&id(display_backlight))"
            ), encoding="utf-8"
        )
        (output / "backlight_fade_start.inc").write_text(
            textwrap.dedent(fade_source[fade_start:fade_end]), encoding="utf-8"
        )
        binary = output / "backlight_recovery_test"
        command = [
            "c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
            "-I", str(ROOT / "components" / "espcontrol"), "-I", str(output),
            str(ROOT / "tests" / "firmware" / "backlight_recovery_test.cpp"),
            "-o", str(binary),
        ]
        for flags in ([], ["-DESPCONTROL_UI_PROFILE_GUITION_ESP32_S3_4848S040"], ["-DUSE_ESP32_VARIANT_ESP32P4"]):
            subprocess.run(command + flags, check=True)
            subprocess.run([str(binary)], check=True)
    print("backlight interrupted-fade recovery and reported off state: ok")


def check_clock_switches_without_fade() -> None:
    source = FADE_SOURCE.read_text(encoding="utf-8")
    start = source.index("  - id: clock_screensaver_refresh_brightness")
    end = source.index("\n  # Hide the clock screensaver overlay", start)
    clock_view = source[start:end]
    assert "backlight_fade_current_ui_to_black" not in clock_view, (
        "clock screensaver must not fade the active UI to black"
    )
    assert "screensaver_fade" not in clock_view, (
        "clock screensaver must not run a brightness fade"
    )
    assert "transition_length: 400ms" not in clock_view, (
        "clock screensaver brightness refresh must not fade"
    )
    assert clock_view.count("transition_length: 0s") == 2, (
        "all clock screensaver brightness writes must be immediate"
    )
    reveal_overlay = clock_view.index(
        "espcontrol::lvgl_flags::set<LV_OBJ_FLAG_HIDDEN>(id(clock_screensaver), false);"
    )
    cover_dashboard = clock_view.index("clock_screen_cover().cover(id(main_page)->obj);")
    refresh_overlay = clock_view.index("lv_refr_now(nullptr);", reveal_overlay)
    assert reveal_overlay < cover_dashboard < refresh_overlay, (
        "the S3 must skip drawing the dashboard behind the opaque clock"
    )
    hide_view = source[end:source.index("  - id: clock_overlay_hide", end)]
    assert hide_view.index("lvgl.widget.hide: clock_screensaver") < hide_view.index(
        "clock_screen_cover().restore();"
    ), "all clock exits must restore the covered dashboard"
    direct_brightness = clock_view.index(
        "espcontrol::apply_backlight_fade_level(", refresh_overlay
    )
    start_partial = clock_view.index("id(my_display).prepare_clock_frame()")
    redraw_content = clock_view.index("clock_screen_cover().invalidate_content(id(clock_screensaver))")
    yield_to_loop = clock_view.index("delay: 0ms", redraw_content)
    guard = clock_view.index("transition_is_current(", yield_to_loop)
    assert cover_dashboard < start_partial < redraw_content < yield_to_loop < guard < refresh_overlay
    assert hide_view.index("id(my_display).cancel_clock_frame();") < hide_view.index(
        "clock_screen_cover().restore();"
    )
    scanout = clock_view.index("id(my_display).frame_ready()", refresh_overlay)
    recheck = clock_view.index("transition_is_current(", scanout)
    assert refresh_overlay < scanout < recheck < direct_brightness, (
        "wait for the clock frame and recheck ownership before changing brightness"
    )
    print("clock screensaver direct transition: ok")


def main() -> None:
    text = SOURCE.read_text(encoding="utf-8")
    handler = text.index("  - id: display_backlight_handle_state")
    handler_end = text.index("\n  # ---------------------------------------------------------------------------", handler)
    handler_text = text[handler:handler_end]

    guard = "if (!App.is_setup_complete() || !id(brightness_mode_runtime_ready)) {"
    assert guard in handler_text, "backlight state handler lacks the startup guard"
    assert "id(backlight_expected_internal_level_valid) = false;" in handler_text, (
        "startup guard must clear pending internal brightness state"
    )
    assert handler_text.index(guard) < handler_text.index(
        "if (!id(display_backlight).remote_values.is_on()) return;"
    ), "startup guard must run before restored light-state handling"

    assert "on_boot:\n" in text and "    - priority: -190" in text, (
        "schedule boot handler must be a list item so later packages preserve the brightness service"
    )
    boot = text.index("priority: -190")
    boot_end = text.index("\n        - lambda: |-", text.index("id(brightness_mode_runtime_ready) = true;", boot)) + 1
    boot_text = text[boot:boot_end]
    assert "id(brightness_mode_runtime_ready) = true;" in boot_text, (
        "brightness mode must become runtime-ready during boot initialization"
    )

    assert "mode_call.set_option(\"Manual\");" in handler_text, (
        "runtime external brightness changes must still select Manual mode"
    )

    print("backlight schedule startup guard: ok")
    check_entity_wiring(text)
    check_recovery(text)
    check_clock_switches_without_fade()


if __name__ == "__main__":
    main()
