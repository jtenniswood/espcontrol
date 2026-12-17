#!/usr/bin/env python3
"""Measure on-panel interactions and compare them to saved runs."""
from __future__ import annotations

import argparse
import asyncio
from collections import defaultdict
from contextlib import suppress
from datetime import datetime, timezone
import hashlib
import json
import math
from pathlib import Path
import re
import secrets
from statistics import median
import sys

from capture_device_logs import log_text, native_client, positive
from test_device_runtime import CRASH, HttpProbe

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "screen-captures"))
from capture import MAX_PIXELS, frame_png  # noqa: E402

REPETITIONS = {"quick": 10, "standard": 50, "extended": 200}
VERSION = 1
HOST = re.compile(r"[a-zA-Z0-9_.:\[\]-]+")
NAME = re.compile(r"[a-z][a-z0-9_]{0,39}")


class InteractionFailure(ValueError):
    """An interaction failed after the runner verified the starting view."""

    def __init__(self, step, kind, message):
        super().__init__(f"{step}: {message}")
        self.step = step
        self.kind = kind


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def valid_int(value, low, high):
    return type(value) is int and low <= value <= high


def point(value, width, height):
    return (isinstance(value, list) and len(value) == 2 and
            valid_int(value[0], 0, width - 1) and valid_int(value[1], 0, height - 1))


def read_fixture(path):
    fixture = read_json(path)
    if not isinstance(fixture, dict) or fixture.get("version") != VERSION:
        raise ValueError("unsupported fixture version")
    geometry = fixture.get("geometry")
    if not isinstance(geometry, list) or len(geometry) != 2 or not all(
        valid_int(value, 1, 4096) for value in geometry
    ):
        raise ValueError("enter the PNG width and height in fixture geometry")
    width, height = geometry
    steps = fixture.get("steps")
    if not isinstance(steps, list) or not 1 <= len(steps) <= 32:
        raise ValueError("fixture must contain 1 to 32 ordered steps")
    names = set()
    for step in steps:
        name = step.get("name") if isinstance(step, dict) else None
        if not isinstance(name, str) or not NAME.fullmatch(name) or name in names:
            raise ValueError("each step needs a unique lowercase name")
        names.add(name)
        start, end = step.get("start"), step.get("end", step.get("start"))
        if not point(start, width, height) or not point(end, width, height):
            raise ValueError(f"{name} has invalid gesture coordinates")
        region = step.get("region")
        if (not isinstance(region, list) or len(region) != 4 or
                not point(region[:2], width, height) or not point(region[2:], width, height) or
                region[0] > region[2] or region[1] > region[3]):
            raise ValueError(f"{name} needs an inclusive [left, top, right, bottom] render region")
        duration = step.get("duration_ms", 72)
        count = step.get("count", 1)
        gap = step.get("gap_ms", 32)
        settle = step.get("settle_ms", 550)
        if (not valid_int(duration, 1, 3000) or not valid_int(count, 1, 12) or
                not valid_int(gap, 16, 1000) or not valid_int(settle, 150, 6000) or
                settle + count * (duration + gap) > 12000 or (start != end and count != 1)):
            raise ValueError(f"{name} exceeds the bounded gesture settings")
        if step.get("measure", "press") not in {"press", "release", "drag"}:
            raise ValueError(f"{name} has an unknown measurement")
        if step.get("measure") == "drag" and start == end:
            raise ValueError(f"{name} needs different points to measure a drag")
        dispatches = step.get("dispatches", 0)
        if not valid_int(dispatches, 0, 12) or type(step.get("confirm_switch", False)) is not bool:
            raise ValueError(f"{name} has invalid Home Assistant expectations")
        if step.get("confirm_switch", False) and dispatches != 1:
            raise ValueError(f"{name} needs one dispatch when checking switch confirmation")
        for key in ("before", "after"):
            probes = step.get(key)
            if not isinstance(probes, list) or not 2 <= len(probes) <= 32:
                raise ValueError(f"{name} needs 2 to 32 {key} pixel checks")
            locations = set()
            for probe in probes:
                if (not isinstance(probe, list) or len(probe) != 3 or not point(probe[:2], width, height)
                        or not isinstance(probe[2], str) or not re.fullmatch(r"[0-9a-fA-F]{4}", probe[2])):
                    raise ValueError(f"{name} needs {key} checks in the form [x, y, \"RGB565\"]")
                locations.add(tuple(probe[:2]))
            if len(locations) != len(probes):
                raise ValueError(f"{name} needs distinct {key} pixel locations")
        prior = {(x, y): color.lower() for x, y, color in step["before"]}
        changed = any(prior.get((x, y), color.lower()) != color.lower()
                      for x, y, color in step["after"])
        if count % 2 and not changed:
            raise ValueError(f"{name} needs a shared pixel that distinguishes the two views")
        step.update(end=end, duration_ms=duration, count=count, gap_ms=gap,
                    window_ms=settle + count * (duration + gap))
    return fixture


class Frame:
    def __init__(self, probe):
        with probe.open("/display-test/frame") as response:
            if response.headers.get_content_type() != "application/octet-stream":
                raise ValueError("panel did not return a diagnostic frame")
            self.width, self.height, self.rotation = map(int, response.headers["X-Frame-Geometry"].split(","))
            size = self.width * self.height
            if (self.width < 1 or self.height < 1 or size > MAX_PIXELS or
                    self.rotation not in (0, 90, 180, 270)):
                raise ValueError("invalid diagnostic frame geometry")
            self.data = response.read(size * 2 + 1)
            if len(self.data) != size * 2:
                raise ValueError("incomplete diagnostic frame")

    @property
    def geometry(self):
        return [self.height, self.width] if self.rotation in (90, 270) else [self.width, self.height]

    def pixel(self, x, y):
        width, height = self.width, self.height
        col, row = {0: (x, y), 90: (width - 1 - y, x),
                    180: (width - 1 - x, height - 1 - y), 270: (y, height - 1 - x)}[self.rotation]
        offset = 2 * (row * width + col)
        return self.data[offset:offset + 2].hex()

    def check(self, probes):
        return all(self.pixel(x, y) == value.lower() for x, y, value in probes)

    def save(self, path):
        with path.open("xb") as file:
            file.write(frame_png(self.width, self.height, self.rotation, self.data))


def extract_metrics(step, trace):
    count = step["count"]
    if (trace["status"] != "complete" or trace["blocked_actions"] or
        any(trace[key] != count for key in ("presses", "releases", "delivered_presses", "delivered_releases")) or
        trace["dispatches"] != step.get("dispatches", 0)):
        raise ValueError("gesture, input delivery or Home Assistant action count was incorrect")
    if step.get("confirm_switch") and (trace["confirmations"] != 1 or trace["confirmation"] < 0):
        raise ValueError("expected switch state was not returned by Home Assistant")
    measure = step.get("measure", "press")
    start, delivered, flush, frame = (
        ("up", "up_read", "release_draw", "release_frame") if measure == "release" else
        ("down", "down_read", "draw", "first_frame")
    )
    a, b, c, d = (trace[key] for key in (start, delivered, flush, frame))
    if not 0 <= a <= b <= c <= d <= step["window_ms"]:
        raise ValueError("no rendered response was observed in the target region")
    result = {"frame_ms": d - a, "input_ms": b - a, "first_flush_ms": c - b}
    if measure == "drag":
        elapsed = trace["up"] - trace["down"]
        if elapsed <= 0 or trace["drag_frames"] < 2:
            raise ValueError("fewer than two refreshes occurred during the drag")
        result.update(drag_fps=1_000 * trace["drag_frames"] / elapsed, drag_gap_ms=trace["drag_gap"])
    if step.get("confirm_switch"):
        if trace["dispatch"] < trace["down"]:
            raise ValueError("invalid switch dispatch stamp")
        result.update(dispatch_ms=trace["dispatch"] - trace["down"], ha_return_ms=trace["confirmation"])
    return result


def statistics(values):
    ordered = sorted(values)
    return {"n": len(values), "median": median(values),
            "p95": ordered[math.ceil(0.95 * len(values)) - 1], "max": ordered[-1]}


def physical_metrics(path):
    if path is None:
        return {}
    data = read_json(path)
    if not isinstance(data, dict) or set(data) != {"fps", "touch", "wake", "short_taps"}:
        raise ValueError("physical observations need fps, touch, wake and short_taps")
    fps = data["fps"]
    if not valid_int(fps, 60, 1000):
        raise ValueError("enter the real recording frame rate (at least 60 fps)")
    result = {}
    for label in ("touch", "wake"):
        pairs = data[label]
        if (not isinstance(pairs, list) or not 5 <= len(pairs) <= 100 or
                any(not isinstance(pair, list) or len(pair) != 2 or
                    not all(valid_int(i, 0, 10**9) for i in pair) or pair[1] < pair[0] for pair in pairs)):
            raise ValueError(f"enter at least five [contact frame, visible response frame] pairs for {label}")
        result[label] = statistics([(end - start) * 1000 / fps for start, end in pairs])
    counts = data["short_taps"]
    if (not isinstance(counts, list) or len(counts) != 2 or
            not valid_int(counts[0], 10, 1000) or not valid_int(counts[1], 0, 2000)):
        raise ValueError("short_taps needs [attempted, registered] with at least ten attempts")
    return {"observations": data, "latency_ms": result, "short_taps_passed": counts[0] == counts[1]}


def difference(reference, candidate, metric, floor_ms=10):
    decrease_is_worse = metric.endswith(("fps", "_bytes"))
    diff = reference - candidate if decrease_is_worse else candidate - reference
    floor = 2 if metric.endswith("fps") else 8192 if metric.endswith("_bytes") else floor_ms
    if diff < floor:
        return "pass"
    relative = 100 * diff / reference if reference else math.inf
    return "regression" if relative > 20 else "warning" if relative >= 10 else "pass"


def comparison_rows(report, baseline):
    if baseline.get("status") not in {"recorded", "pass", "warning"} or any(
        baseline.get(key) != report[key] for key in ("version", "key", "mode")
    ):
        raise ValueError("baseline must be a complete run on the same panel, fixture and mode")
    rows = []
    for name, metrics in report["timings"].items():
        for metric, summary in metrics.items():
            base = baseline["timings"][name][metric]
            fields = ("median",) if metric.endswith("fps") or report["mode"] == "quick" else ("median", "p95")
            for field in fields:
                old, new = base[field], summary[field]
                rows.append((name, metric, field, old, new, difference(old, new, metric)))
    for name, metrics in report["memory"].items():
        for metric, summary in metrics.items():
            base = baseline["memory"][name][metric]
            old, new = base["last"], summary["last"]
            rows.append((name, metric, "end", old, new, difference(old, new, metric)))
    if report["physical"] and baseline.get("physical"):
        physical, ref = report["physical"], baseline["physical"]
        fps = physical["observations"]["fps"]
        if ref["observations"]["fps"] != fps:
            return rows
        for name, summary in physical["latency_ms"].items():
            old = ref["latency_ms"][name]["median"]
            new = summary["median"]
            rows.append((name, "physical_ms", "median", old, new,
                         difference(old, new, "physical_ms", max(10, 2000 / fps))))
    return rows


async def run_panel(args, fixture, directory, report):
    from aioesphomeapi import APIClient, LogLevel

    probe = HttpProbe(args.host, args.http_port, args.timeout)
    initial_time = asyncio.get_running_loop().time()
    initial = await asyncio.to_thread(probe.sample)
    client = native_client(APIClient, args.host, args.api_port, "EspControl Performance Test")
    token = None
    crashes = []

    async def action(name, **parameters):
        response = await asyncio.wait_for(client.execute_service(
            services[name], parameters, return_response=True, timeout=args.timeout), args.timeout)
        if response is None or not response.success:
            raise ValueError(f"panel rejected {name}")
        result = json.loads(response.response_data)
        if result.get("version") != VERSION:
            raise ValueError("unsupported trace API version")
        return result

    def observe_log(message):
        if CRASH.search(log_text(message)):
            crashes.append("firmware crash signature received")

    await asyncio.wait_for(client.connect(login=True), args.timeout)
    try:
        info = await asyncio.wait_for(client.device_info(), args.timeout)
        mac = re.sub(r"[:-]", "", info.mac_address).lower()
        if not re.fullmatch(r"[0-9a-f]{12}", mac) or not mac.endswith(initial["mac_suffix"]):
            raise ValueError("HTTP and ESPHome API point to different panels")
        report["firmware"] = {key: getattr(info, key) for key in
                              ("name", "model", "project_version", "esphome_version", "compilation_time")}
        report["key"] = {"device": hashlib.sha256(mac.encode()).hexdigest(), "geometry": fixture["geometry"],
                         "fixture": hashlib.sha256(json.dumps(fixture, sort_keys=True).encode()).hexdigest()}
        for path in args.baseline:
            base = read_json(path)
            if base.get("status") not in {"recorded", "pass", "warning"} or any(
                base.get(key) != report[key] for key in ("version", "key", "mode")
            ):
                raise ValueError(f"baseline {path.name} uses another panel, fixture or mode")
        _, offered = await asyncio.wait_for(client.list_entities_services(), args.timeout)
        services = {service.name: service for service in offered}
        if not {"performance_trace_start", "performance_trace_result"}.issubset(services):
            raise ValueError("panel firmware does not include interaction performance diagnostics")
        client.subscribe_logs(observe_log, log_level=LogLevel.LOG_LEVEL_WARN, dump_config=False)
        ready = await action("performance_trace_result", token=0, cancel=False)
        if ready["status"] != "ready":
            raise ValueError(f"trace unavailable ({ready['status']}). Enable Diagnostics and let any open run finish")
        memory = {kind: {key: [value] for key, value in ready[kind].items()} for kind in ("internal", "psram")}
        measurements = defaultdict(lambda: defaultdict(list))
        await asyncio.sleep(0.25)
        frame = await asyncio.to_thread(Frame, probe)
        last_clock = initial["clock_ms"]
        last_probe = initial_time

        with (directory / "samples.jsonl").open("x", encoding="utf-8") as raw:
            # One untimed-for-report cycle warms the same card and modal caches.
            for repeat in range(REPETITIONS[args.mode] + 1):
                for step in fixture["steps"]:
                    name = step["name"]
                    if crashes:
                        raise ValueError(crashes[0])
                    if frame.geometry != fixture["geometry"] or not frame.check(step["before"]):
                        frame.save(directory / f"{repeat:03}-{name}-before.png")
                        raise ValueError(f"{name}: starting view does not match its pixel checks")
                    token = secrets.randbelow(2**31 - 1) + 1
                    x, y = step["start"]
                    end_x, end_y = step["end"]
                    left, top, right, bottom = step["region"]
                    accepted = await action("performance_trace_start", token=token, x=x, y=y,
                                            end_x=end_x, end_y=end_y, duration_ms=step["duration_ms"],
                                            count=step["count"], gap_ms=step["gap_ms"], window_ms=step["window_ms"],
                                            left=left, top=top, right=right, bottom=bottom)
                    if accepted["status"] != "accepted":
                        raise ValueError(f"{name}: trace could not start ({accepted['status']})")
                    await asyncio.sleep(step["window_ms"] / 1_000)
                    trace = await action("performance_trace_result", token=token, cancel=False)
                    if trace["status"] in {"complete", "interrupted"}:
                        token = None
                    raw.write(json.dumps({"step": name, "repeat": repeat, "trace": trace}) + "\n")
                    raw.flush()
                    frame = await asyncio.to_thread(Frame, probe)
                    if trace["status"] != "complete" or trace["blocked_actions"]:
                        raise ValueError(f"{name}: trace was interrupted or attempted an action outside the test fixture")
                    if repeat == 0 or frame.geometry != fixture["geometry"] or not frame.check(step["after"]):
                        frame.save(directory / f"{repeat:03}-{name}-after.png")
                    if frame.geometry != fixture["geometry"] or not frame.check(step["after"]):
                        raise InteractionFailure(name, "unexpected_view", "resulting view does not match its pixel checks")
                    try:
                        metrics = extract_metrics(step, trace)
                    except ValueError as exc:
                        raise InteractionFailure(name, "interaction_failed", str(exc)) from exc
                    if repeat:
                        for key, value in metrics.items():
                            measurements[name][key].append(value)
                        for kind, fields in memory.items():
                            for key, values in fields.items():
                                values.append(trace[kind][key])
                if repeat % 10 == 0:
                    print(f"{args.host} completed {repeat}/{REPETITIONS[args.mode]} timed cycles", flush=True)
                now = asyncio.get_running_loop().time()
                if now - last_probe >= 30 or repeat == REPETITIONS[args.mode]:
                    fresh = await asyncio.to_thread(probe.sample)
                    clock_delta = (fresh["clock_ms"] - last_clock) % 2**32
                    if fresh["mac_suffix"] != initial["mac_suffix"] or clock_delta > (now - last_probe + 8) * 1_000:
                        raise ValueError("panel identity changed or it restarted during the run")
                    last_clock = fresh["clock_ms"]
                    last_probe = asyncio.get_running_loop().time()

        if crashes:
            raise ValueError(crashes[0])
        report["timings"] = {name: {key: statistics(values) for key, values in fields.items()}
                             for name, fields in measurements.items()}
        if args.mode == "extended":
            report["durability"] = {
                name: {"first": median(fields["frame_ms"][:20]), "last": median(fields["frame_ms"][-20:])}
                for name, fields in measurements.items()
            }
        report["memory"] = {
            kind: {key: {"first": values[0], "last": values[-1], "minimum": min(values), "maximum": max(values)}
                   for key, values in fields.items()} for kind, fields in memory.items()
        }
    finally:
        if token is not None:
            with suppress(Exception):
                await action("performance_trace_result", token=token, cancel=True)
        with suppress(Exception):
            await client.disconnect()


def write_report(directory, report):
    (directory / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    text = ["# Device interaction performance", "", f"**{report['status'].upper()}**", ""]
    if report.get("firmware"):
        firmware = report["firmware"]
        text.extend([f"{firmware['name']} · EspControl {firmware['project_version']} · "
                     f"ESPHome {firmware['esphome_version']} · built {firmware['compilation_time']}", ""])
    if report.get("error"):
        text.extend([report["error"], ""])
    if report.get("physical"):
        counts = report["physical"]["observations"]["short_taps"]
        text.extend([f"Physical short taps registered {counts[1]} of {counts[0]}.", ""])
    text.extend(["| Interaction | Metric | Samples | Median | p95 | Maximum |",
                 "| --- | --- | ---: | ---: | ---: | ---: |"])
    timings = dict(report.get("timings", {}))
    if report.get("physical"):
        timings.update({name: {"physical_ms": summary}
                        for name, summary in report["physical"]["latency_ms"].items()})
    for name, metrics in timings.items():
        for key, data in metrics.items():
            text.append(f"| {name} | {key} | {data['n']} | {data['median']:.1f} | {data['p95']:.1f} | {data['max']:.1f} |")
    if report.get("durability"):
        text.extend(["", "| Extended run | First 20 median (ms) | Last 20 median (ms) |",
                     "| --- | ---: | ---: |"])
        for name, range_ms in report["durability"].items():
            text.append(f"| {name} | {range_ms['first']:.1f} | {range_ms['last']:.1f} |")
    if report.get("memory"):
        text.extend(["", "| Memory | Metric | Start | End | Minimum | Maximum |",
                     "| --- | --- | ---: | ---: | ---: | ---: |"])
        for kind, metrics in report["memory"].items():
            for key, data in metrics.items():
                text.append(f"| {kind} | {key} | {data['first']} | {data['last']} | {data['minimum']} | {data['maximum']} |")
    for comparison in report.get("comparisons", []):
        firmware = comparison.get("firmware", {})
        text.extend(["", f"## Reference {comparison['reference']}", "",
                     f"EspControl {firmware.get('project_version', 'unknown')} · "
                     f"built {firmware.get('compilation_time', 'unknown')}", ""])
        if comparison["physical_note"]:
            text.extend([comparison["physical_note"], ""])
        text.extend(["| Interaction | Metric | Statistic | Baseline | Current | Change | Result |",
                     "| --- | --- | --- | ---: | ---: | ---: | --- |"])
        for name, metric, statistic, old, new, result in comparison["rows"]:
            change = f"{(new - old) * 100 / old:+.1f}%" if old else "—"
            text.append(f"| {name} | {metric} | {statistic} | {old:.1f} | {new:.1f} | {change} | {result} |")
    text.extend(["", "Firmware timings end at LVGL refresh completion. Physical observations come from video.",
                 "Repeat suspect results under the same conditions before treating them as confirmed regressions."])
    (directory / "report.md").write_text("\n".join(text) + "\n", encoding="utf-8")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True, help="explicit LAN hostname or IP")
    parser.add_argument("--http-port", type=int, default=80)
    parser.add_argument("--api-port", type=int, default=6053)
    parser.add_argument("--timeout", type=positive, default=10)
    sub = parser.add_subparsers(dest="command", required=True)
    grab = sub.add_parser("capture", help="save one frame and print sampled RGB565 pixels")
    grab.add_argument("output", type=Path)
    grab.add_argument("--point", action="append", nargs=2, type=int, default=[], metavar=("X", "Y"))
    run = sub.add_parser("run", help="record a run or compare it with saved reports")
    run.add_argument("fixture", type=Path)
    run.add_argument("--mode", choices=REPETITIONS, default="standard")
    run.add_argument("--baseline", action="append", type=Path, default=[])
    run.add_argument("--physical", type=Path, help="optional frame counts from physical touch and wake video")
    run.add_argument("--output", type=Path)
    run.add_argument("--test-layout", action="store_true", required=True,
                     help="confirm the panel has the dedicated fixture layout and only virtual entities")
    args = parser.parse_args(argv)
    if not HOST.fullmatch(args.host) or not all(1 <= port <= 65535 for port in (args.http_port, args.api_port)):
        parser.error("enter a device hostname/IP and valid ports")
    if args.command == "capture":
        try:
            frame = Frame(HttpProbe(args.host, args.http_port, args.timeout))
            if any(not point(coords, *frame.geometry) for coords in args.point):
                raise ValueError("sample coordinates fall outside the capture")
            frame.save(args.output)
            print(json.dumps({"geometry": frame.geometry,
                              "pixels": [[x, y, frame.pixel(x, y)] for x, y in args.point]}))
            return 0
        except (OSError, ValueError, KeyError, AttributeError) as exc:
            parser.exit(2, f"{exc}\n")

    try:
        fixture = read_fixture(args.fixture)
        physical = physical_metrics(args.physical)
        stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ")
        directory = args.output or ROOT / "build" / "device-performance" / stamp
        directory.mkdir(parents=True, exist_ok=False, mode=0o700)
    except (OSError, ValueError) as exc:
        parser.exit(2, f"{exc}\n")

    report = {"version": VERSION, "mode": args.mode, "utc": stamp, "physical": physical, "status": "failed"}
    try:
        asyncio.run(run_panel(args, fixture, directory, report))
        comparisons = []
        for path in args.baseline:
            baseline = read_json(path)
            rows = comparison_rows(report, baseline)
            note = ""
            if physical and not any(row[1] == "physical_ms" for row in rows):
                note = "Physical observations require a baseline recorded at the same frame rate."
            comparisons.append({"reference": str(path), "firmware": baseline.get("firmware", {}),
                                "rows": rows, "physical_note": note})
        report["comparisons"] = comparisons
        results = {row[-1] for comparison in comparisons for row in comparison["rows"]}
        if physical and not physical["short_taps_passed"]:
            report["error"] = "Physical short taps were missed or duplicated."
        elif not comparisons:
            report["status"] = "recorded"
        else:
            report["status"] = next(result for result in ("regression", "warning", "pass")
                                    if result == "pass" or result in results)
    except KeyboardInterrupt:
        report["error"] = "Run interrupted."
    except InteractionFailure as exc:
        report["error"] = str(exc)
        report["interaction_failure"] = {"step": exc.step, "kind": exc.kind}
    except (OSError, ValueError, KeyError, TypeError, ImportError, AttributeError) as exc:
        report["error"] = str(exc) or type(exc).__name__
    except Exception as exc:
        # The native ESPHome client has its own connection and protocol exceptions.
        report["error"] = f"{type(exc).__name__}: {exc}"
    write_report(directory, report)
    print(f"{report['status'].upper()} — {directory / 'report.md'}")
    return 1 if report["status"] in {"failed", "regression"} else 0


if __name__ == "__main__":
    sys.exit(main())
