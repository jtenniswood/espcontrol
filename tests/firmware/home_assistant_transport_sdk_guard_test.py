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
    ):
        major, minor, patch = version.split(".")
        include = directory / version
        header = include / "esphome/core/version.h"
        header.parent.mkdir(parents=True)
        header.write_text(template.replace("@ESPCONTROL_SDK_MAJOR@", major)
                          .replace("@ESPCONTROL_SDK_MINOR@", minor)
                          .replace("@ESPCONTROL_SDK_PATCH@", patch))
        binary = directory / f"transport-{version}"
        command = [compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                   "-fno-rtti", "-UNDEBUG", "-DUSE_API_HOMEASSISTANT_STATES",
                   "-I", str(include), "-I", str(HERE / "owned_ha_stubs"),
                   "-I", str(HERE / "stubs"),
                   "-I", str(ROOT / "components/espcontrol"),
                   str(HERE / "home_assistant_transport_runtime_test.cpp"),
                   str(ROOT / "components/espcontrol/home_assistant_transport_runtime.cpp"),
                   "-o", str(binary)]
        result = subprocess.run(command, capture_output=True, text=True)
        source_position = command.index(str(HERE / "home_assistant_transport_runtime_test.cpp"))
        dispatch_command = command[:source_position] + [
            "-fsyntax-only", str(ROOT / "components/espcontrol/native_ha_state_dispatch.cpp")]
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

print("PASS transport checks for audited SDKs and rejection of unaudited patches")
