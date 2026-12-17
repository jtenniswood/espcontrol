#!/usr/bin/env python3
"""Offline checks for the performance report and visual fixture."""
import json
from pathlib import Path
import tempfile
import unittest

from test_device_performance import (Frame, ROOT, VERSION, comparison_rows, difference, extract_metrics,
                                     physical_metrics, read_fixture, statistics)


class DevicePerformanceTests(unittest.TestCase):
    def test_sample_fixture_and_distinct_view(self):
        fixture = read_fixture(ROOT / "scripts/fixtures/device-performance-example.json")
        self.assertEqual(len(fixture["steps"]), 11)
        step = fixture["steps"][0]
        step["after"] = step["before"]
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "fixture.json"
            path.write_text(json.dumps(fixture), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "distinguishes the two views"):
                read_fixture(path)

    def test_frame_coordinates_for_each_rotation(self):
        frame = Frame.__new__(Frame)
        frame.width, frame.height = 3, 2
        frame.data = bytes.fromhex("0001 0002 0003 0004 0005 0006")
        for rotation, geometry, corner in (
            (0, [3, 2], "0001"), (90, [2, 3], "0003"),
            (180, [3, 2], "0006"), (270, [2, 3], "0004"),
        ):
            frame.rotation = rotation
            self.assertEqual(frame.geometry, geometry)
            self.assertTrue(frame.check([[0, 0, corner]]))

    def test_counts_and_timing(self):
        step = {"count": 1, "window_ms": 600, "measure": "release"}
        trace = dict(status="complete", blocked_actions=0, dispatches=0, presses=1, releases=1,
                     delivered_presses=1, delivered_releases=1, up=100, up_read=108,
                     release_draw=129, release_frame=145)
        self.assertEqual(extract_metrics(step, trace),
                         {"frame_ms": 45, "input_ms": 8, "first_flush_ms": 21})
        for key, value in [("blocked_actions", 1), ("delivered_presses", 2), ("release_frame", -1)]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                extract_metrics(step, trace | {key: value})

    def test_thresholds_and_comparability(self):
        self.assertEqual(difference(20, 29, "frame_ms"), "pass")
        self.assertEqual(difference(100, 111, "frame_ms"), "warning")
        self.assertEqual(difference(100, 122, "frame_ms"), "regression")
        self.assertEqual(difference(20, 15, "drag_fps"), "regression")
        self.assertEqual(statistics(list(range(1, 51))), {"n": 50, "median": 25.5, "p95": 48, "max": 50})
        report = dict(status="recorded", version=VERSION, key="panel-a", mode="quick",
                      timings={"tap": {"frame_ms": statistics([30] * 10)}}, memory={}, physical={})
        self.assertEqual(len(comparison_rows(report, report)), 1)
        with self.assertRaisesRegex(ValueError, "same panel"):
            comparison_rows(report, report | {"key": "panel-b"})

    def test_physical_frame_counts_and_short_tap_failures(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "video.json"
            frames = [[100, 106]] * 5
            path.write_text(json.dumps(dict(fps=120, touch=frames, wake=frames, short_taps=[10, 9])),
                            encoding="utf-8")
            report = physical_metrics(path)
            self.assertEqual(report["latency_ms"]["wake"]["median"], 50)
            self.assertFalse(report["short_taps_passed"])


if __name__ == "__main__":
    unittest.main()
