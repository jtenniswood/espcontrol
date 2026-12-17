#!/usr/bin/env python3
"""Exercise nightly decisions without flashing a display or creating a real issue."""

import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch

import nightly_panel_testing as nightly

SLUG = nightly.DEVICES[0]
COMMIT = "a" * 40
BUILD = COMMIT + "-test"
TAP = ["switch_on", "frame_ms", "median", 100, 131, "regression"]
DRAG = ["slider_right", "drag_gap_ms", "median", 80, 115, "regression"]


def report(status, rows=(), **details):
    return {"status": status, "comparisons": [{"rows": list(rows)}], **details}


class NightlyOverlayTests(unittest.TestCase):
    def test_build_id_does_not_replace_panel_boot_hooks(self):
        with TemporaryDirectory() as folder:
            overlay = nightly.panel_yaml(Path(folder), False, BUILD).read_text()
        self.assertIn("    - priority: -125", overlay.splitlines())
        self.assertNotIn("    priority: -100", overlay.splitlines())
        self.assertIn(BUILD, overlay)


class NightlyPerformanceTests(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.checkout = self.root / "checkout"
        scripts = self.checkout / "scripts"
        scripts.mkdir(parents=True)
        self.runner = scripts / "test_device_performance.py"
        self.runner.touch()
        self.fixture = self.root / "fixture.json"
        self.fixture.write_text("{}")
        self.panel = {"host": "127.0.0.1", "performance_fixture": "fixture.json"}
        self.baseline = self.root / "performance" / "baselines" / f"{SLUG}-standard.json"
        self.run = self.root / "run"
        self.issue = Mock(return_value={"status": "opened", "url": "https://github.com/example/issues/42"})
        self.bench = Mock()
        for target, value in (("verify_panel", Mock()), ("verify_build", Mock()),
                              ("bench_report", self.bench), ("github_issue", self.issue)):
            p = patch.object(nightly, target, value)
            p.start()
            self.addCleanup(p.stop)

    def check(self):
        return nightly.observe_performance("python3", self.checkout, self.root, SLUG,
                                           self.panel, None, BUILD, self.run, {})

    def seed(self):
        self.baseline.parent.mkdir(parents=True)
        self.baseline.write_text(json.dumps(report("recorded")))

    def test_optional_fixture_and_api_requirements(self):
        self.assertEqual(nightly.performance_plan(self.root, SLUG, {}, self.checkout)[1], "not configured")
        encrypted = dict(self.panel, preserve_api_encryption=True)
        self.assertEqual(nightly.performance_plan(self.root, SLUG, encrypted, self.checkout)[1],
                         "native API key required")
        self.runner.unlink()
        self.assertEqual(self.check()["status"], "waiting for benchmark on main")
        self.bench.assert_not_called()
        self.issue.assert_not_called()

    def test_first_complete_run_pins_baseline(self):
        self.bench.return_value = report("recorded")
        self.assertEqual(self.check()["status"], "baseline recorded")
        self.assertEqual(json.loads(self.baseline.read_text())["status"], "recorded")
        self.assertIsNone(self.bench.call_args.args[4])
        self.issue.assert_not_called()

    def test_only_repeated_regression_is_published(self):
        self.seed()
        self.bench.side_effect = [report("regression", [TAP, DRAG]), report("regression", [DRAG])]
        outcome = self.check()
        self.assertEqual(outcome["status"], "regression")
        self.assertEqual(outcome["issue"]["status"], "opened")
        self.assertEqual(self.bench.call_count, 2)
        self.assertEqual(self.bench.call_args.args[4], self.baseline)
        self.assertIn("slider_right", self.issue.call_args.args[2][0])
        self.assertNotIn("switch_on", self.issue.call_args.args[2][0])
        self.assertEqual(json.loads((self.run / "performance" / SLUG / "status.json").read_text()), outcome)

    def test_different_slowdowns_do_not_open_a_ticket(self):
        self.seed()
        self.bench.side_effect = [report("regression", [TAP]), report("regression", [DRAG])]
        self.assertEqual(self.check()["status"], "unconfirmed regression")
        self.issue.assert_not_called()

    def test_prepare_failures_are_not_regressions(self):
        self.seed()
        self.bench.return_value = report("failed", error="starting layout did not match")
        self.assertEqual(self.check()["status"], "benchmark failed")
        self.issue.assert_not_called()

    def test_failed_qualifying_interaction_is_reported(self):
        self.seed()
        self.bench.return_value = report("failed", interaction_failure={"step": "switch_on",
                                                                      "kind": "unexpected_view"})
        self.assertEqual(self.check()["status"], "interaction failure")
        self.issue.assert_called_once()

    def test_missing_or_invalid_explicit_baseline_does_not_seed(self):
        self.panel["performance_baseline"] = "absent.json"
        self.assertEqual(self.check()["status"], "error")
        self.bench.assert_not_called()
        self.issue.assert_not_called()


class GitHubIssueTests(unittest.TestCase):
    def test_deduplication_and_sanitized_creation(self):
        with TemporaryDirectory() as path:
            cwd = Path(path)
            title = f"Nightly panel performance regression on {SLUG}"
            expected = "https://github.com/jtenniswood/espcontrol/issues/42"
            run = subprocess.CompletedProcess([], 0, stdout=json.dumps([{"title": title, "url": expected}]))
            with patch.object(nightly.subprocess, "run", return_value=run) as api:
                found = nightly.github_issue(SLUG, COMMIT, ["A slow frame."], cwd, cwd / "github.log")
            self.assertEqual(found, {"status": "existing", "url": expected})
            api.assert_called_once()
            empty = subprocess.CompletedProcess([], 0, stdout="[]")
            created = subprocess.CompletedProcess([], 0, stdout=expected + "\n")
            with patch.object(nightly.subprocess, "run", side_effect=[empty, created]) as api:
                found = nightly.github_issue(SLUG, COMMIT, ["A slow frame."], cwd, cwd / "github.log")
            self.assertEqual(found, {"status": "opened", "url": expected})
            self.assertEqual(api.call_count, 2)
            body = (cwd / "github.issue.md").read_text()
            self.assertIn(COMMIT, body)
            self.assertIn("A slow frame.", body)
            self.assertNotIn(str(cwd), body)


if __name__ == "__main__":
    unittest.main()
