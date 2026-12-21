#!/usr/bin/env python3
"""Run production schedule, sleep and touch-wake YAML against a virtual clock.

The controller, schedule predicates, lambdas and action ordering are production
code. Hardware, rendering and unrelated scripts are doubles. The small script
runner models restart, delay and wait so both periodic callback orders execute.
"""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import yaml

ROOT = Path(__file__).resolve().parents[2]

class Loader(yaml.SafeLoader):
    pass

Loader.add_constructor("!lambda", lambda loader, node: loader.construct_scalar(node))

def generate(root, device_slug):
    scripts = {}
    for filename in ("addon/backlight.yaml", "addon/backlight_schedule.yaml",
                     "device/screen_cover_art.yaml"):
        text = (root / "common" / filename).read_text()
        scripts.update({s["id"]: s for s in yaml.load(text[text.index("script:\n"):], Loader)["script"]})
    board = root / "devices" / device_slug
    device = yaml.load((board / "device/device.yaml").read_text(), yaml.BaseLoader)
    profile = yaml.load((board / "packages.yaml").read_text(), yaml.BaseLoader)
    profile_flags = [
        flag for flag in profile["esphome"]["build_flags"]
        if flag.startswith("-DESPCONTROL_UI_PROFILE_")
    ]
    if device["esp32"].get("variant") == "esp32p4":
        profile_flags.append("-DUSE_ESP32_VARIANT_ESP32P4")
    profile_flags.extend(
        flag for flag in device["esphome"]["build_flags"]
        if flag.startswith("-DESPCONTROL_KEEP_LVGL_ACTIVE_ON_DISPLAY_OFF")
    )
    scripts["touchscreen_press"] = {"then": device["touchscreen"][0]["on_touch"]}
    light = next(light for light in device["light"] if light["id"] == "display_backlight")
    scripts["backlight_on"] = {"then": light["on_turn_on"]["then"]}
    scripts["backlight_off"] = {"then": light["on_turn_off"]["then"]}
    selected = {"display_mode_reconcile", "screen_schedule_check", "screen_schedule_wake",
                "display_mode_apply_transition", "display_mode_effect_active", "display_mode_effect_off",
                "display_active_finalize", "screensaver_idle_check",
                "backlight_pause_display_off", "display_mode_clear_cover_art",
                "touchscreen_press", "cover_art_handle_touch", "screensaver_wake", "screensaver_wake_from",
                "backlight_on", "backlight_off",
                "display_backlight_handle_off", "screen_schedule_manual_sleep",
                "screen_schedule_wake_timeout_check", "screen_schedule_observe_timed_window"}
    # Exercise the entire ACTIVE branch, including the guarded completion and
    # finalizer call. Other presentation modes are hardware doubles below.
    adapter = scripts["display_mode_apply_transition"]["then"][0]["if"]["then"]
    active = next(a for a in adapter if "if" in a and
                  "target_mode == static_cast<int>(espcontrol::DisplayMode::ACTIVE)" in
                  str(a["if"]["condition"]))
    active["if"].pop("else", None)
    scripts["display_mode_apply_transition"]["then"] = [active]
    scripts["prepare_display_presentation"] = {
        "parameters": {"target_mode": "int"},
        "then": [adapter[0]],
    }
    selected.add("prepare_display_presentation")
    declarations = set(selected)

    def actions(items, owner):
        result = []
        context = "".join(
            f"const auto &{param} = std::get<{('std::string' if kind == 'string' else 'int')}>"
            f"({owner}.args[{i}]); (void){param}; "
            for i, (param, kind) in enumerate(scripts[owner].get("parameters", {}).items())
        )
        for item in items:
            kind, value = next(iter(item.items()))
            if kind == "lambda":
                result.append(f"call([&] {{ {context}\n{value}\n}})")
            elif kind == "if":
                yes = actions(value.get("then", []), owner)
                no = actions(value.get("else", []), owner)
                result.append(f"branch({owner}, [&] {{ {context}\n{value['condition']['lambda']}\n}}, {yes}, {no})")
            elif kind == "delay":
                if isinstance(value, str) and value.endswith("ms"):
                    duration = value[:-2]
                else:
                    duration = f"([] {{ {value} }})()"
                result.append(f"pause([&] {{ return {duration}; }})")
            elif kind in ("script.execute", "script.wait", "script.stop"):
                target = value["id"] if isinstance(value, dict) else value
                declarations.add(target)
                if kind == "script.wait":
                    result.append(f"wait_for({target})")
                else:
                    args = []
                    if isinstance(value, dict):
                        parameters = scripts.get(target, {}).get("parameters", {})
                        for key, expr in value.items():
                            if key == "id":
                                continue
                            if parameters.get(key) == "string":
                                args.append(f"std::string({json.dumps(expr)})")
                            else:
                                args.append(f"([&] {{ {expr} }})()")
                    method = "execute" if kind == "script.execute" else "stop"
                    result.append(f"call([&] {{ {context}{target}.{method}({', '.join(args)}); }})")
            elif kind == "globals.set":
                result.append(f"call([&] {{ {value['id']} = {value['value']}; }})")
            elif kind == "lvgl.pause":
                snow = "true" if value and value.get("show_snow") else "false"
                result.append(f"call([] {{ pause_lvgl({snow}); }})")
            elif kind == "lvgl.resume":
                result.append("call([] { resume_lvgl(); })")
            elif kind == "lvgl.page.show":
                result.append(f"call([] {{ active_page = {value}->obj; }})")
            elif kind.startswith("lvgl."):
                result.append("call([] {})")  # Render I/O only.
            else:
                raise ValueError(f"Unsupported action {owner}: {kind}")
        return "Steps{" + ",\n".join(result) + "}"

    setups = [f"{name}.steps = {actions(scripts[name]['then'], name)};" for name in sorted(selected)]
    helpers = (root / "components/espcontrol/backlight.h").read_text()
    clear_manual_sleep = helpers[helpers.index("inline void backlight_clear_manual_sleep"):
                                 helpers.index("using BacklightDisplayTakeoverCallback")]
    helpers = clear_manual_sleep + helpers[helpers.index("inline bool screen_schedule_in_window"):
                                           helpers.index("inline bool screen_schedule_blocks_cover_art")]
    display_config = (root / "common/config/display.yaml").read_text().split("  - id: clock_bar_apply\n", 1)[1]
    clock_bar_mode = display_config[display_config.index("          const auto &display ="):
                                    display_config.index("          ClockBarVisibility visibility")]
    clock_bar = (root / "components/espcontrol/clock_bar.h").read_text()
    visibility = clock_bar[clock_bar.index("inline ClockBarVisibility clock_bar_resolve_visibility("):
                          clock_bar.index("inline bool clock_bar_should_reserve_space(")]
    return ("\n".join(f"Script {s};" for s in sorted(declarations)), "\n".join(setups),
            helpers, visibility, clock_bar_mode, profile_flags)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--compiler", default="c++")
    args = parser.parse_args()
    template = (ROOT / "tests/firmware/display_schedule_test.cpp.in").read_text()
    for device in ("guition-esp32-s3-4848s040", "guition-esp32-p4-jc1060p470-v2", "guition-esp32-p4-jc8012p4a1-v3"):
        declarations, setup, helpers, visibility, clock_bar_mode, profile_flags = generate(args.root, device)
        source = (template.replace("// SCRIPT_DECLARATIONS", declarations)
                  .replace("// SCRIPT_SETUP", setup)
                  .replace("// SCHEDULE_HELPERS", helpers)
                  .replace("// CLOCK_BAR_VISIBILITY", visibility)
                  .replace("// CLOCK_BAR_MODE", clock_bar_mode))
        with tempfile.TemporaryDirectory() as tmp:
            cpp, binary = Path(tmp) / "test.cpp", Path(tmp) / "test"
            cpp.write_text(source)
            subprocess.run([args.compiler, "-std=c++17", *profile_flags, "-include",
                            str(Path(__file__).with_name("lvgl_flag_stubs.h")), "-Wall",
                            "-Wextra", "-Werror", "-I", str(args.root / "components/espcontrol"),
                            str(cpp), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

if __name__ == "__main__":
    main()
