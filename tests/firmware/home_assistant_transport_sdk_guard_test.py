"""Exercise each audited SDK version and reject the next unaudited patch."""

from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
compiler = sys.argv[1] if len(sys.argv) > 1 else "c++"
template = (HERE / "owned_ha_stubs/esphome/core/version.h.in").read_text()

with tempfile.TemporaryDirectory(prefix="owned-ha-sdk-guard-") as temporary:
    directory = Path(temporary)
    for version, audited in (
        ("2026.10.1", True),
        ("2026.10.2", True),
        ("2026.10.3", False),
        ("2026.11.1", True),
        ("2026.11.2", True),
        ("2026.11.3", True),
        ("2026.11.4", False),
        ("2026.12.0", True),
        ("2026.12.1", True),
        ("2026.12.2", True),
        ("2026.12.3", False),
    ):
        major, minor, patch = version.split(".")
        include = directory / version
        header = include / "esphome/core/version.h"
        header.parent.mkdir(parents=True)
        header.write_text(template.replace("@ESPCONTROL_SDK_MAJOR@", major)
                          .replace("@ESPCONTROL_SDK_MINOR@", minor)
                          .replace("@ESPCONTROL_SDK_PATCH@", patch))
        binary = directory / f"transport-{version}"
        if int(minor) >= 12:
            standard = "-std=c++20"
            test_source = HERE / "home_assistant_transport_2026_12_test.cpp"
        else:
            standard = "-std=c++17"
            test_source = HERE / "home_assistant_transport_runtime_test.cpp"
        command = [compiler, standard, "-Wall", "-Wextra", "-Werror",
                   "-fno-rtti", "-UNDEBUG", "-DUSE_API_HOMEASSISTANT_STATES",
                   "-I", str(include), "-I", str(HERE / "owned_ha_stubs"),
                   "-I", str(HERE / "stubs"),
                   "-I", str(ROOT / "components/espcontrol"),
                   str(test_source),
                   str(ROOT / "components/espcontrol/home_assistant_transport_runtime.cpp"),
                   "-o", str(binary)]
        source_position = command.index(str(test_source))
        dispatch_source = str(ROOT / "components/espcontrol/native_ha_state_dispatch.cpp")
        if int(minor) >= 12:
            command.insert(source_position + 2, dispatch_source)
        result = subprocess.run(command, capture_output=True, text=True)
        dispatch_command = command[:source_position] + ["-fsyntax-only", dispatch_source]
        dispatch_result = subprocess.run(dispatch_command, capture_output=True, text=True)
        if not audited:
            assert result.returncode != 0, "Unaudited SDK version must fail compilation"
            assert "Audit owned HA subscription removal" in result.stderr, result.stderr
            assert dispatch_result.returncode != 0, "Unaudited native dispatch must fail compilation"
            assert "Audit native HA state dispatch" in dispatch_result.stderr, dispatch_result.stderr
        else:
            assert result.returncode == 0, f"Audited SDK {version}:\n{result.stderr}"
            assert dispatch_result.returncode == 0, dispatch_result.stderr
            subprocess.run([str(binary)], check=True)

    for version, audited in (("2026.12.2", True), ("2026.12.3", False)):
        binary = directory / f"panel-identity-{version}"
        command = [compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror", "-UNDEBUG",
                   "-I", str(directory / version), "-I", str(HERE / "panel_identity_stubs"),
                   "-I", str(ROOT / "components/espcontrol"),
                   str(HERE / "panel_identity_runtime_test.cpp"),
                   str(ROOT / "components/espcontrol/panel_identity.cpp"),
                   "-o", str(binary)]
        result = subprocess.run(command, capture_output=True, text=True)
        if audited:
            assert result.returncode == 0, result.stderr
            subprocess.run([str(binary)], check=True)
        else:
            assert result.returncode != 0, "Unaudited panel identity SDK must fail compilation"
            assert "Review panel identity startup adapter" in result.stderr, result.stderr

print("PASS transport and panel identity checks for audited SDKs and rejection of unaudited patches")
