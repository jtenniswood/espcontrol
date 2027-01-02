"""Exercise reviewed versions, later patches, and unsupported SDK boundaries."""

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from types import SimpleNamespace
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
COMPONENT = ROOT / "components/espcontrol"
sys.path.insert(0, str(COMPONENT))
from sdk_compatibility import check_sdk_version

compiler = sys.argv[1] if len(sys.argv) > 1 else "c++"
template = (HERE / "owned_ha_stubs/esphome/core/version.h.in").read_text()


def check_validation(sdk, expected):
    with patch("logging.Logger.warning") as warning:
        try:
            check_sdk_version(sdk)
        except ValueError as error:
            assert expected == "blocked", error
        else:
            assert expected != "blocked", sdk
        assert warning.call_count == int(expected == "warning"), sdk


def check_build(command, binary, rejection=None):
    result = subprocess.run(command, capture_output=True, text=True)
    if rejection:
        assert result.returncode != 0 and rejection in result.stderr, (command, result.stderr)
    else:
        assert result.returncode == 0, (command, result.stderr)
        if binary:
            subprocess.run([str(binary)], check=True)


with tempfile.TemporaryDirectory(prefix="owned-ha-sdk-guard-") as temporary:
    directory = Path(temporary)
    for version, expected in (
        ("2026.9.1", "blocked"),
        ("2026.10.0", "blocked"),
        ("2026.10.1", "reviewed"),
        ("2026.10.2", "reviewed"),
        ("2026.10.3", "warning"),
        ("2026.11.0", "blocked"),
        ("2026.11.1", "reviewed"),
        ("2026.11.2", "reviewed"),
        ("2026.11.3", "reviewed"),
        ("2026.11.4", "warning"),
        ("2026.12.0", "reviewed"),
        ("2026.12.1", "reviewed"),
        ("2026.12.2", "reviewed"),
        ("2026.12.3", "warning"),
        ("2026.12.10", "warning"),
        ("2027.1.0", "reviewed"),
        ("2027.1.1", "warning"),
        ("2027.2.0", "blocked"),
    ):
        major, minor, patch_number = version.split(".")
        sdk = SimpleNamespace(major=int(major), minor=int(minor), patch=int(patch_number), extra="")
        check_validation(sdk, expected)
        include = directory / version
        header = include / "esphome/core/version.h"
        header.parent.mkdir(parents=True)
        header.write_text(template.replace("@ESPCONTROL_SDK_MAJOR@", major)
                          .replace("@ESPCONTROL_SDK_MINOR@", minor)
                          .replace("@ESPCONTROL_SDK_PATCH@", patch_number))
        binary = directory / f"transport-{version}"
        modern = (sdk.major, sdk.minor) >= (2026, 12)
        source = "home_assistant_transport_2026_12_test.cpp" if modern else "home_assistant_transport_runtime_test.cpp"
        flags = [compiler, "-std=c++20" if modern else "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 "-fno-rtti", "-UNDEBUG", "-DUSE_API_HOMEASSISTANT_STATES",
                 "-I", str(include), "-I", str(HERE / "owned_ha_stubs"),
                 "-I", str(HERE / "stubs"), "-I", str(COMPONENT)]
        dispatch = str(COMPONENT / "native_ha_state_dispatch.cpp")
        transport = str(COMPONENT / "home_assistant_transport_runtime.cpp")
        if expected == "blocked":
            for adapter in (transport, dispatch):
                check_build(flags + ["-fsyntax-only", adapter], None, "Review native HA subscriptions and dispatch")
        else:
            sources = [str(HERE / source), transport]
            if modern:
                sources.append(dispatch)
            else:
                check_build(flags + ["-fsyntax-only", dispatch], None)
            check_build(flags + sources + ["-o", str(binary)], binary)

    # A later patch can still fail if the API no longer matches the linker wrapper.
    api = directory / "2026.12.3/esphome/components/api"
    shutil.copytree(HERE / "owned_ha_stubs/esphome/components/api", api)
    server = api / "api_server.h"
    server.write_text(server.read_text().replace("get_state_sub(size_t index)", "get_state_sub(int index)"))
    check_build([compiler, "-std=c++20", "-DUSE_API_HOMEASSISTANT_STATES",
                 "-I", str(directory / "2026.12.3"), "-I", str(HERE / "owned_ha_stubs"),
                 "-I", str(HERE / "stubs"), "-I", str(COMPONENT),
                 "-fsyntax-only", dispatch], None, "Native HA subscription enumerator signature changed")

    for version, supported in (("2026.12.2", True), ("2026.12.3", True), ("2027.1.0", True), ("2027.2.0", False)):
        binary = directory / f"panel-identity-{version}"
        command = [compiler, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-UNDEBUG",
                   "-I", str(directory / version), "-I", str(HERE / "panel_identity_stubs"),
                   "-I", str(COMPONENT), str(HERE / "panel_identity_runtime_test.cpp"),
                   str(COMPONENT / "panel_identity.cpp"), "-o", str(binary)]
        check_build(command, binary, None if supported else "Review panel identity startup adapter")

check_validation(SimpleNamespace(major=2026, minor=12, patch=3, extra="dev"), "blocked")
check_validation(SimpleNamespace(major=2027, minor=1, patch=0, extra="dev"), "reviewed")
check_validation(SimpleNamespace(major=2027, minor=2, patch=0, extra="dev"), "blocked")
print("PASS reviewed SDKs, patch warnings and unsupported month checks")
