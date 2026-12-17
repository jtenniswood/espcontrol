#!/usr/bin/env python3
"""Build latest main, update the enrolled OTA panels and observe each one."""

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from datetime import datetime, timedelta
import fcntl
import ipaddress
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import time
import uuid

DEVICES = (
    "guition-esp32-p4-jc1060p470-v2",
    "guition-esp32-p4-jc8012p4a1-v3",
    "esp32-p4-86",
    "guition-esp32-p4-jc4880p443",
    "guition-esp32-s3-4848s040",
)
ORIGIN = "https://github.com/jtenniswood/espcontrol.git"
PYTHON = sys.executable


def command(args, cwd, log, timeout, env=None):
    """Bound the whole command, including compiler descendants."""
    with log.open("ab") as stream, subprocess.Popen(
        args, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=stream,
        stderr=subprocess.STDOUT, start_new_session=True,
    ) as process:
        try:
            code = process.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()
            raise RuntimeError(f"{Path(args[0]).name} timed out after {timeout}s") from None
        if code:
            raise RuntimeError(f"{Path(args[0]).name} exited {code}")


def refresh(checkout, log):
    if not checkout.exists():
        command(["git", "clone", "--depth=1", "--no-checkout", "--single-branch", "--branch", "main",
                 ORIGIN, str(checkout)], checkout.parent, log, 600)
    command(["git", "fetch", "--depth=1", "--no-tags", ORIGIN, "refs/heads/main"], checkout, log, 300)
    command(["git", "checkout", "--force", "--detach", "FETCH_HEAD"], checkout, log, 300)
    return subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=checkout, text=True).strip()


def prepare(checkout, root, log):
    pin = (checkout / ".github/esphome.env").read_text()
    version = re.search(r"^ESPHOME_VERSION=([0-9]+\.[0-9]+\.[0-9]+)$", pin, re.M)
    if version is None:
        raise RuntimeError("Cannot read the ESPHome pin")
    version = version[1]
    environment = root / "venv"
    python = str(environment / "bin/python")
    esphome = environment / "bin/esphome"
    if not Path(python).exists():
        command([PYTHON, "-m", "venv", str(environment)], root, log, 180)
    installed = subprocess.run([str(esphome), "version"], capture_output=True, text=True,
                               timeout=30, check=False) if esphome.exists() else None
    if installed is None or installed.returncode or f"Version: {version}" not in installed.stdout.splitlines():
        command([python, "-m", "pip", "install", f"esphome=={version}", "tzdata"],
                root, log, 900)
    os.environ["ESPHOME_BIN"] = str(esphome)
    os.environ["PYTHONTZPATH"] = subprocess.check_output(
        [python, "-c", "from pathlib import Path; import tzdata; print(Path(tzdata.__file__).parent / 'zoneinfo')"],
        text=True, timeout=30).strip()
    command(["npm", "ci", "--prefer-offline"], checkout, log, 900)
    return python, version


def inventory(path):
    config = json.loads(path.read_text())
    secrets = Path(config["secrets"]).expanduser().resolve(strict=True)
    if not secrets.is_file():
        raise ValueError("The local ESPHome secrets file is missing")
    panels = config["panels"]
    if set(panels) != set(DEVICES):
        raise ValueError("The inventory must enroll all five supported test panels")
    hosts, suffixes = set(), set()
    for panel in panels.values():
        host = ipaddress.IPv4Address(panel["host"])
        if not host.is_private or host.is_loopback:
            raise ValueError("Use a private LAN IPv4 address for each panel")
        suffix = panel["mac_suffix"]
        if not re.fullmatch(r"(?:[a-f0-9]{4}|[a-f0-9]{6})", suffix):
            raise ValueError("Each panel needs its verified MAC suffix")
        if host in hosts or suffix in suffixes:
            raise ValueError("Duplicate panel address or MAC suffix")
        if panel.get("api_noise_psk_file"):
            key_file = Path(panel["api_noise_psk_file"]).expanduser()
            if not key_file.is_file() or key_file.stat().st_mode & 0o077:
                raise ValueError("Native API key files must be private and readable by the lab user")
        hosts.add(host)
        suffixes.add(suffix)
    return panels, secrets


def verify_panel(probe, panel, wait=0, build_id=None):
    deadline = time.monotonic() + wait
    while True:
        try:
            identity = probe.sample() if build_id else probe.json("/api/v1/identity")
        except (OSError, ValueError):
            if time.monotonic() >= deadline:
                raise RuntimeError("Panel HTTP identity is unavailable") from None
            time.sleep(5)
            continue
        if identity.get("mac_suffix") != panel["mac_suffix"]:
            raise RuntimeError("Panel MAC suffix does not match the inventory")
        if build_id:
            try:
                verify_build(probe, build_id)
            except RuntimeError:
                if time.monotonic() >= deadline:
                    raise
                time.sleep(5)
                continue
            if identity["clock_ms"] > 150_000:
                raise RuntimeError("Panel has not recently rebooted after OTA")
        elif identity.get("restart_required") is not False:
            raise RuntimeError("Panel reports a pending restart")
        return


def verify_build(probe, expected):
    try:
        actual = probe.json("/text_sensor/Nightly%20Build%20ID").get("value")
    except (OSError, ValueError):
        raise RuntimeError("Nightly build ID is unavailable on the panel") from None
    if actual != expected:
        raise RuntimeError("Panel is running a different firmware image")


def panel_yaml(config, preserve_encryption, build_id):
    overlay = config / ".nightly.yaml"
    encryption = (
        "  api_encryption: !include ../../common/addon/api_encryption_dynamic.yaml\n"
        if preserve_encryption else ""
    )
    overlay.write_text(
        "packages:\n"
        "  device: !include dev.yaml\n"
        f"{encryption}"
        "esphome:\n"
        "  on_boot:\n"
        "    priority: -100\n"
        "    then:\n"
        "      - text_sensor.template.publish:\n"
        "          id: nightly_build_id\n"
        f"          state: {json.dumps(build_id)}\n"
        "text_sensor:\n"
        "  - platform: template\n"
        "    name: Nightly Build ID\n"
        "    id: nightly_build_id\n"
        "    disabled_by_default: true\n"
        "    update_interval: never\n"
    )
    return overlay


def observe_web(probe, panel, duration, output):
    from test_device_runtime import CRASH, Evidence

    output.mkdir()
    evidence = Evidence(output)
    diagnostics = probe.json("/api/v1/diagnostics")
    log_export = diagnostics.get("log_export") is True and diagnostics.get("enabled") is True
    started = time.monotonic()
    while True:
        try:
            sample = probe.sample()
            if sample["mac_suffix"] != panel["mac_suffix"]:
                evidence.event("unexpected_panel", failure=True)
                break
            evidence.sample(sample)
            if log_export:
                with probe.open("/api/v1/diagnostics/logs") as response:
                    logs = response.read(131073)
                if len(logs) > 131072:
                    raise ValueError("Diagnostic log export exceeded the observation limit")
                if not evidence.failures["crash_signature"] and CRASH.search(logs.decode(errors="replace")):
                    evidence.event("crash_signature", failure=True)
        except (OSError, ValueError) as error:
            evidence.event("http_error", failure=True, error=type(error).__name__)
        remaining = duration - (time.monotonic() - started)
        if remaining <= 0:
            break
        time.sleep(min(10, remaining))
    if evidence.counts["http_sample"] < 2:
        evidence.event("incomplete_http_coverage", failure=True)
    report = {
        "status": "failed" if evidence.failures else "passed",
        "coverage": "HTTP identity, event-stream boot clock, and enabled diagnostic log export",
        "web_log_export": log_export,
        "samples": evidence.counts["http_sample"],
        "failures": dict(evidence.failures),
        "duration_seconds": round(time.monotonic() - started, 2),
    }
    (output / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    if evidence.failures:
        raise RuntimeError("HTTP runtime observation failed; see report.json")


def test_panel(python, checkout, slug, panel, probe, version, build_id, duration, run):
    key_path = panel.get("api_noise_psk_file")
    if panel.get("preserve_api_encryption") and not key_path:
        observe_web(probe, panel, duration, run / slug)
        verify_build(probe, build_id)
        return "passed (HTTP)"
    env = os.environ.copy()
    if key_path:
        env["ESPCONTROL_API_NOISE_PSK"] = Path(key_path).expanduser().read_text().strip()
    command([python, "scripts/test_device_runtime.py", "--host", panel["host"], "--duration",
             str(duration), "--expect-version", version, "--output", str(run / slug)],
            checkout, run / f"{slug}.test.log", duration + 120, env=env)
    verify_build(probe, build_id)
    return "passed"


def run_night(args, run, status, update):
    root = args.config.parent
    checkout = root / "source"
    log = run / "setup.log"
    panels, secrets = inventory(args.config)
    status["commit"] = refresh(checkout, log)
    build_id = f"{status['commit']}-{uuid.uuid4().hex[:12]}"
    if not args.check:
        status["build_id"] = build_id
    update()
    python, version = prepare(checkout, root, log)

    sys.path.insert(0, str(checkout / "scripts"))
    from test_device_runtime import HttpProbe

    tests = {}
    with ThreadPoolExecutor(max_workers=len(DEVICES)) as pool:
        for slug in DEVICES:
            panel = panels[slug]
            probe = HttpProbe(panel["host"], 80, 5)
            config = checkout / "devices" / slug
            link = config / "secrets.yaml"
            try:
                status["panels"][slug] = "preflight"
                update()
                if not link.exists() and not link.is_symlink():
                    link.symlink_to(secrets)
                if link.resolve(strict=True) != secrets:
                    raise RuntimeError("Device secrets link points to another file")
                verify_panel(probe, panel)
                if args.check:
                    status["panels"][slug] = "ready"
                    update()
                    continue

                yaml = panel_yaml(config, panel.get("preserve_api_encryption", False), build_id)
                wrapper = [python, "scripts/local_esphome.py", str(yaml)]
                status["panels"][slug] = "compile"
                update()
                command(wrapper + ["compile"], checkout, run / f"{slug}.build.log", 3600)
                status["panels"][slug] = "upload"
                update()
                verify_panel(probe, panel)
                command(wrapper + ["upload", "--device", panel["host"]],
                        checkout, run / f"{slug}.upload.log", 300)
                status["panels"][slug] = "waiting for reboot"
                update()
                time.sleep(15)
                verify_panel(probe, panel, wait=90, build_id=build_id)
                tests[pool.submit(test_panel, python, checkout, slug, panel, probe,
                                  version, build_id, args.duration, run)] = slug
                status["panels"][slug] = "testing"
            except (OSError, RuntimeError) as error:
                status["panels"][slug] = f"{status['panels'][slug]} failed: {error}"
            update()

        for test in as_completed(tests):
            slug = tests[test]
            try:
                status["panels"][slug] = test.result()
            except (OSError, RuntimeError, ValueError) as error:
                status["panels"][slug] = f"runtime test failed: {error}"
            update()

    expected = {"ready"} if args.check else {"passed", "passed (HTTP)"}
    return all(status["panels"].get(slug) in expected for slug in DEVICES)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config", required=True, type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="Prepare tools and verify identity without OTA")
    mode.add_argument("--scheduled", action="store_true", help="Skip missed runs outside the overnight window")
    parser.add_argument("--duration", type=int, default=21600, help="Observation seconds per panel")
    args = parser.parse_args()
    if args.duration < 120:
        parser.error("the runtime suite needs at least 120 seconds")
    os.umask(0o077)
    args.config = args.config.expanduser().resolve()
    root = args.config.parent
    now = datetime.now().astimezone()
    day = (now - timedelta(hours=2)).date().isoformat()
    if args.scheduled and 2 <= now.hour < 21:
        print("Missed the overnight window. Check the host's sleep and login state.", flush=True)
        return 1

    with (root / "run.lock").open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            print("A nightly panel job is already running.", flush=True)
            return 1
        name = "preflight" if args.check else "nightly"
        run = root / "runs" / f"{name}-{day}-{now:%H%M%S}"
        run.mkdir(parents=True)
        status = {"night": day, "mode": name, "started_at": now.isoformat(),
                  "status": "running", "panels": {}}
        print(run, flush=True)

        def update():
            status["updated_at"] = datetime.now().astimezone().isoformat()
            temporary = run / "status.tmp"
            temporary.write_text(json.dumps(status, indent=2) + "\n")
            temporary.replace(run / "status.json")

        update()
        passed = False
        try:
            passed = run_night(args, run, status, update)
        except (OSError, RuntimeError, ValueError, KeyError, subprocess.SubprocessError) as error:
            status["error"] = str(error)
        finally:
            status["status"] = "passed" if passed else "failed"
            update()
        return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
