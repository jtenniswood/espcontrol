"""Run with the repository's ESPHome image. Only Git transport is stubbed."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

from esphome.components import packages, substitutions
from esphome.core import CORE
from esphome.yaml_util import load_yaml

from device_profiles import load_device_profiles

ROOT = Path(__file__).resolve().parents[1]


def check(slug, version=None, *, release=False, ethernet=False, override=False, copied=False):
    CORE.reset()
    wrapper = f"devices/{slug}/esphome.yaml"
    with TemporaryDirectory() as directory:
        root = Path(directory)
        CORE.config_path = root / "test.yaml"
        if not ethernet:
            (root / "secrets.yaml").write_text("wifi_ssid: test\nwifi_password: testpassword\n")
        if copied:
            body = (ROOT / wrapper).read_text()
        else:
            if version:
                body = (
                    "packages:\n  panel:\n"
                    "    url: https://github.com/jtenniswood/espcontrol\n"
                    "    ref: ${espcontrol_version}\n"
                    f"    file: {wrapper}\n"
                )
            else:
                body = f"packages:\n  panel: github://jtenniswood/espcontrol/{wrapper}@main\n"
            body += "substitutions:\n  name: test-panel\n  friendly_name: Test\n"
            if version:
                body += f"  espcontrol_version: {version}\n"
            if ethernet:
                body += "  network_transport: ethernet\n"
            if override:
                body += "  firmware_version: custom\n  espcontrol_component_ref: custom-ref\n"
        CORE.config_path.write_text(body)
        with patch.object(packages.git, "clone_or_update", return_value=(ROOT, None)) as git:
            config = packages.do_packages_pass(load_yaml(CORE.config_path))
            config = packages.merge_packages(substitutions.do_substitution_pass(config, {}))
    ref = version or "main"
    assert [call.kwargs["ref"] for call in git.call_args_list] == [ref] * (1 if copied else 2)
    expected_version = "custom" if override else (ref if release else "dev")
    assert config["esphome"]["project"]["version"] == expected_version, slug
    editor_version = expected_version.split("-pinning.")[0]
    assert f"&v={editor_version}&" in config["web_server"]["js_url"], slug
    assert config["api"]["encryption"] == {}
    component = "custom-ref" if override else ref
    assert {item["source"]["ref"] for item in config["external_components"]} == {component}
    assert any(f"/{component}/common/assets/fonts/" in str(f["file"]) for f in config["font"])
    assert any(f"/{ref}/common/assets/cover_art_placeholder.svg" in str(i["file"])
               for i in config["image"])
    modes = [s["restore_mode"] for s in config["switch"] if s.get("id") == "auto_update_switch"]
    if ethernet:
        assert "ethernet" in config and "wifi" not in config and not modes
    else:
        assert "wifi" in config
        assert modes == ["RESTORE_DEFAULT_OFF" if release else "RESTORE_DEFAULT_ON"]


if __name__ == "__main__":
    for profile in load_device_profiles():
        check(profile)
        check(profile, "v2.20.0", release=True)
        if "jc1060p470" in profile or profile.startswith("esp32-p4-86"):
            check(profile, "v2.20.0", release=True, ethernet=True)
        print(profile, "OK")
    panel = "guition-esp32-p4-jc8012p4a1-v3"
    check(panel, copied=True)
    check(panel, "main")
    check(panel, "version-test")
    check(panel, "v2.20.0-beta.1", release=True)
    check(panel, "v2.19.1-pinning.1", release=True)
    check(panel, "v2.20.0", release=True, override=True)
    print("Device Builder package checks passed.")
