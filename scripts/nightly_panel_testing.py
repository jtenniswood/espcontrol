#!/usr/bin/env python3
"""Build latest main, update enrolled OTA panels and check firmware health and performance."""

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
from threading import Lock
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
        # A single mapping replaces the device's merged on_boot list.
        # Append a distinct late hook so display startup still runs.
        "    - priority: -125\n"
        "      then:\n"
        "        - text_sensor.template.publish:\n"
        "            id: nightly_build_id\n"
        f"            state: {json.dumps(build_id)}\n"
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


def performance_plan(root, slug, panel, checkout):
    """An enrolled fixture explicitly opts a dedicated panel in to timed gestures."""
    raw = panel.get("performance_fixture")
    if not raw:
        return None, "not configured"
    if panel.get("preserve_api_encryption") and not panel.get("api_noise_psk_file"):
        return None, "native API key required"
    if not (checkout / "scripts/test_device_performance.py").is_file():
        return None, "waiting for benchmark on main"
    mode = panel.get("performance_mode", "standard")
    if mode not in {"quick", "standard", "extended"}:
        raise ValueError("Invalid performance mode")
    fixture = root / Path(raw).expanduser()
    if not fixture.is_file():
        raise ValueError("Configured performance fixture is missing")
    explicit = panel.get("performance_baseline")
    baseline = (root / Path(explicit).expanduser() if explicit else
                root / "performance" / "baselines" / f"{slug}-{mode}.json")
    if explicit and not baseline.is_file():
        raise ValueError("Configured performance baseline is missing")
    return (fixture, baseline, mode), "ready"


def bench_report(python, checkout, panel, fixture, baseline, mode, directory, env):
    args = [python, "scripts/test_device_performance.py", "--host", panel["host"], "run",
            str(fixture), "--test-layout", "--mode", mode, "--output", str(directory)]
    if baseline:
        args.extend(["--baseline", str(baseline)])
    timeout = {"quick": 900, "standard": 3600, "extended": 10800}[mode]
    try:
        command(args, checkout, directory.with_suffix(".log"), timeout, env=env)
    except RuntimeError:
        # The runner returns nonzero for regressions and writes the finding to JSON.
        pass
    path = directory / "report.json"
    if not path.is_file():
        raise RuntimeError("Benchmark stopped before it wrote a report")
    return json.loads(path.read_text())


def regression_rows(report):
    result = {}
    for comparison in report.get("comparisons", []):
        for step, metric, statistic, old, new, finding in comparison["rows"]:
            if finding == "regression":
                result[step, metric, statistic] = (old, new)
    return result


def github_issue(slug, commit, findings, cwd, log):
    """Publish only bounded, structured findings; keep the raw evidence local."""
    env = dict(os.environ, GH_PROMPT_DISABLED="1")
    title = f"Nightly panel performance regression on {slug}"
    list_args = ["gh", "issue", "list", "--repo", "jtenniswood/espcontrol",
                 "--state", "open", "--limit", "50", "--search", f'"{title}" in:title',
                 "--json", "title,url"]
    try:
        matches = subprocess.run(list_args, cwd=cwd, capture_output=True, text=True,
                                 check=True, timeout=45, env=env)
        for issue in json.loads(matches.stdout):
            if issue["title"] == title:
                return {"status": "existing", "url": issue["url"]}

        body = "The nightly hardware test detected an interaction regression.\n\n"
        body += f"- Panel model `{slug}`\n- Candidate firmware commit `{commit}`\n\n"
        for finding in findings[:12]:
            body += f"- {finding}\n"
        body += "\nThe lab host has the complete reports and screenshots. Check those before reproducing the issue.\n"
        bodyfile = log.with_suffix(".issue.md")
        bodyfile.write_text(body, encoding="utf-8")
        opened = subprocess.run(["gh", "issue", "create", "--repo", "jtenniswood/espcontrol",
                                 "--title", title, "--body-file", str(bodyfile)],
                                cwd=cwd, capture_output=True, text=True,
                                check=True, timeout=45, env=env)
        return {"status": "opened", "url": opened.stdout.strip()}
    except (OSError, subprocess.SubprocessError, ValueError, KeyError) as error:
        # GitHub details can include credential-helper output, so keep them out of reports.
        log.write_text(f"GitHub issue operation failed ({type(error).__name__}).\n", encoding="utf-8")
        return {"status": "failed"}


def observe_performance(python, checkout, root, slug, panel, probe, build_id, run, env):
    directory = run / "performance" / slug
    directory.mkdir(parents=True)
    result = {"status": "error"}
    try:
        plan, skip = performance_plan(root, slug, panel, checkout)
        if plan is None:
            result["status"] = skip
            return result
        fixture, baseline, mode = plan
        result["mode"] = mode
        verify_panel(probe, panel)
        verify_build(probe, build_id)
        existing = baseline.is_file()
        first = bench_report(python, checkout, panel, fixture, baseline if existing else None,
                             mode, directory / "first", env)
        verify_build(probe, build_id)
        result["first"] = first["status"]
        commit = build_id.split("-", 1)[0]
        confirmed = []

        if first["status"] == "recorded" and not existing:
            # The first complete run is a fixed reference until the operator changes it.
            baseline.parent.mkdir(parents=True, exist_ok=True)
            temporary = baseline.with_suffix(".tmp")
            temporary.write_text(json.dumps(dict(first, nightly_commit=commit), indent=2) + "\n",
                                 encoding="utf-8")
            temporary.replace(baseline)
            result["status"] = "baseline recorded"
        elif first["status"] == "regression":
            second = bench_report(python, checkout, panel, fixture, baseline,
                                  mode, directory / "confirmation", env)
            verify_build(probe, build_id)
            result["confirmation"] = second["status"]
            original, repeated = regression_rows(first), regression_rows(second)
            for (step, metric, statistic), (old, new) in repeated.items():
                key = step, metric, statistic
                if key in original:
                    first_value = original[key][1]
                    confirmed.append(f"`{step}` {metric} {statistic} was {old:.1f} in the baseline, "
                                     f"{first_value:.1f} in the first run and {new:.1f} on repeat.")
            result["status"] = "regression" if confirmed else "unconfirmed regression"
            if second["status"] == "failed":
                result["status"] = "confirmation failed"
        elif first["status"] == "failed":
            failure = first.get("interaction_failure")
            if failure and existing:
                # A verified starting view gives direct evidence for a wrong or missed interaction.
                confirmed.append(f"`{failure['step']}` failed its interaction check "
                                 f"(`{failure['kind']}`) from the expected starting view.")
                result["status"] = "interaction failure"
            else:
                result["status"] = "benchmark failed"
        else:
            result["status"] = first["status"] if first["status"] in {"pass", "warning"} else "error"
        if confirmed:
            reference = json.loads(baseline.read_text()).get("nightly_commit", "")
            if re.fullmatch(r"[0-9a-f]{40}", reference):
                confirmed.insert(0, f"Baseline firmware commit `{reference}`.")
            result["issue"] = github_issue(slug, commit, confirmed, checkout, directory / "github.log")
    except (OSError, RuntimeError, ValueError, KeyError, TypeError) as error:
        result["error"] = str(error)
    finally:
        (directory / "status.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    return result


def test_panel(python, checkout, root, slug, panel, probe, version, build_id, duration, run, bench_lock):
    key_path = panel.get("api_noise_psk_file")
    env = os.environ.copy()
    if key_path:
        env["ESPCONTROL_API_NOISE_PSK"] = Path(key_path).expanduser().read_text().strip()
    # Fixture entities can be shared between panels. Keep replay and screenshot capture serial.
    if panel.get("performance_fixture"):
        with bench_lock:
            observe_performance(python, checkout, root, slug, panel, probe, build_id, run, env)
    verify_build(probe, build_id)
    if panel.get("preserve_api_encryption") and not key_path:
        observe_web(probe, panel, duration, run / slug)
        verify_build(probe, build_id)
        return "passed (HTTP)"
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

    status["performance"].update({slug: {"status": "pending" if panel.get("performance_fixture")
                                                  else "not configured"}
                                  for slug, panel in panels.items()})
    tests = {}
    bench_lock = Lock()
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
                    _, detail = performance_plan(root, slug, panel, checkout)
                    status["performance"][slug] = {"status": detail}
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
                tests[pool.submit(test_panel, python, checkout, root, slug, panel, probe,
                                  version, build_id, args.duration, run, bench_lock)] = slug
                status["panels"][slug] = "testing"
            except (OSError, RuntimeError, ValueError, TypeError) as error:
                status["panels"][slug] = f"{status['panels'][slug]} failed: {error}"
            update()

        for test in as_completed(tests):
            slug = tests[test]
            try:
                status["panels"][slug] = test.result()
            except (OSError, RuntimeError, ValueError) as error:
                status["panels"][slug] = f"runtime test failed: {error}"
            performance = run / "performance" / slug / "status.json"
            if performance.is_file():
                status["performance"][slug] = json.loads(performance.read_text())
            update()

    expected = {"ready"} if args.check else {"passed", "passed (HTTP)"}
    performance_errors = {"error", "regression", "confirmation failed",
                          "interaction failure", "benchmark failed"}
    return (all(status["panels"].get(slug) in expected for slug in DEVICES) and
            all(item["status"] not in performance_errors for item in status["performance"].values()))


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
                  "status": "running", "panels": {}, "performance": {}}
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
