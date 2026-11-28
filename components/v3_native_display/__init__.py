"""Provide the V3 pilot's patched LVGL component to ESPHome's IDF build."""

import hashlib
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

import esphome.config_validation as cv
from esphome import git
from esphome.components.esp32 import add_idf_component, get_esp32_variant
from esphome.components.esp32.const import VARIANT_ESP32P4
from esphome.components.lvgl import LVGL_VERSION
from esphome.core import CORE
from esphome.coroutine import CoroPriority, coroutine_with_priority

DEPENDENCIES = ["esp32", "lvgl"]
CONFIG_SCHEMA = cv.Schema({})

LVGL_RELEASE = "9.6.0"
LVGL_COMMIT = "80ca777e37a2b176770726a02e07a6fb79ef0b39"
PATCH_NAMES = ("lvgl_modal_cover_9_6_0.patch", "lvgl_masked_layer_9_6_0.patch")


def validate_platform(config):
    if get_esp32_variant() != VARIANT_ESP32P4 or not CORE.using_toolchain_esp_idf:
        raise cv.Invalid("The V3 native display requires ESP32-P4 and the ESP-IDF toolchain")
    if LVGL_VERSION != LVGL_RELEASE:
        raise cv.Invalid(f"The V3 native display currently supports LVGL {LVGL_RELEASE}")
    return config


FINAL_VALIDATE_SCHEMA = validate_platform


def prepare_lvgl():
    patch_directory = Path(__file__).resolve().parents[2] / "builds" / "support"
    patches = [patch_directory / name for name in PATCH_NAMES]
    digest = hashlib.sha256(LVGL_COMMIT.encode())
    for patch in patches:
        digest.update(patch.read_bytes())
    fingerprint = digest.hexdigest()

    destination = CORE.relative_build_path("espcontrol-native", "lvgl__lvgl")
    marker = destination / ".espcontrol-patch-sha256"
    if (
        marker.is_file()
        and marker.read_text(encoding="utf-8") == fingerprint
        and (destination / "CMakeLists.txt").is_file()
    ):
        return destination

    source, _ = git.clone_or_update(
        url="https://github.com/lvgl/lvgl.git",
        ref=LVGL_COMMIT,
        refresh=git.NEVER_REFRESH,
        domain="espcontrol-lvgl",
    )
    if git.run_git_command(["git", "rev-parse", "HEAD"], git_dir=source).strip() != LVGL_COMMIT:
        raise cv.Invalid("The cached LVGL source does not match the V3 pilot's pinned commit")
    destination.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix="espcontrol-lvgl-", dir=destination.parent) as temporary:
        prepared = Path(temporary) / "source"
        shutil.copytree(source, prepared, ignore=shutil.ignore_patterns(".git"))
        for patch in patches:
            git.run_git_command(["git", "apply", str(patch)], cwd=prepared)
        manifest = prepared / "idf_component.yml"
        manifest.write_text(
            f"{manifest.read_text(encoding='utf-8').rstrip()}\nversion: {LVGL_RELEASE}\n",
            encoding="utf-8",
        )
        (prepared / marker.name).write_text(fingerprint, encoding="utf-8")
        if destination.exists():
            shutil.rmtree(destination)
        prepared.replace(destination)
    return destination


@coroutine_with_priority(CoroPriority.FINAL)
async def to_code(config):
    add_idf_component(name="lvgl/lvgl", ref=LVGL_RELEASE, path=str(prepare_lvgl()))
