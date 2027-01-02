"""Local contract tests; no real runner, mount, credential or Docker access."""
import importlib.util
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

SPEC = importlib.util.spec_from_file_location(
    "runner_readiness", Path(__file__).resolve().parents[1] / "scripts/check_runner_readiness.py")
assert SPEC is not None and SPEC.loader is not None
readiness = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(readiness)


class ReadinessTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        root = Path(self.tmp.name).resolve()
        self.work = root / "work"
        self.temp = root / "temp"
        self.work.mkdir()
        self.temp.mkdir()
        self.hook = Path(self.tmp.name) / "cleanup.sh"
        self.hook.write_text("#!/bin/sh\nexit 0\n")
        self.hook.chmod(0o755)
        self.env = {
            "GITHUB_REPOSITORY": "owner/project", "GITHUB_WORKSPACE": str(self.work),
            "GITHUB_SHA": "a" * 40, "RUNNER_TEMP": str(self.temp),
            "ACTUAL_RUNNER_NAME": "github-runner-project", "ACTUAL_RUNNER_OS": "Linux",
            "ACTUAL_RUNNER_ARCH": "X64", "RUNNER_LABELS": "project,runner,github-runner-project",
            "RUNNER_CLEANUP_WORKSPACE": "true", "RUNNER_CLEANUP_TMP": "true",
            "RUNNER_CLEANUP_DOCKER": "false", "ACTIONS_RUNNER_HOOK_JOB_COMPLETED": str(self.hook),
            "DOCKER_HOST": "unix:///var/run/docker.sock",
        }
        self.commands = []

    def command(self, args):
        self.commands.append(args)
        if args[0] == "git":
            return str(self.work) if args[-1] == "--show-toplevel" else "a" * 40
        if args[0] == "findmnt":
            return '{"filesystems":[{"fstype":"ext4","source":"/dev/loop7[work]","size":21000000000,"maj:min":"7:7"}]}'
        if args[0] == "docker":
            return '["name=rootless"]' if "info" in args else "29.0.0"
        raise AssertionError(args)

    def check(self, repository="owner/project", runner="github-runner-project"):
        with patch.dict(os.environ, self.env, clear=True), \
             patch.object(readiness, "command", side_effect=self.command), \
             patch.object(readiness, "is_socket", return_value=True), \
             patch.object(readiness.platform, "system", return_value="Linux"), \
             patch.object(readiness.platform, "machine", return_value="x86_64"):
            readiness.verify(repository, runner)

    def test_current_contract_passes_and_only_own_probes_removed(self):
        unrelated = self.temp / "unrelated"
        unrelated.write_text("keep")
        self.check()
        self.assertEqual(list(self.work.iterdir()), [])
        self.assertEqual(list(self.temp.iterdir()), [unrelated])
        docker = [cmd for cmd in self.commands if cmd[0] == "docker"]
        self.assertEqual(len(docker), 1)
        self.assertIn("version", docker[0])
        self.assertNotIn("run", docker[0])

    def test_registered_runner_labels_pass(self):
        registrations = {
            "espcontrol-runner01-1": "runner01,espcontrol-runner01-1,github-runner-espcontrol-1",
            "espcontrol-runner01-2": "runner01,espcontrol-runner01-2,github-runner-espcontrol-2",
            "espcontrol-runner01-3": "runner01,espcontrol-runner01-3,github-runner-espcontrol-3",
            "espcontrol-runner02-a": "runner02,espcontrol-runner02-a",
            "espcontrol-runner02-b": "runner02,espcontrol-runner02-b",
        }
        self.env["GITHUB_REPOSITORY"] = "jtenniswood/espcontrol"
        for runner, custom_labels in registrations.items():
            self.env["ACTUAL_RUNNER_NAME"] = runner
            if "runner02" in runner:
                self.env["ACTIONS_RUNNER_HOOK_JOB_STARTED"] = str(self.hook)
                self.env["DOCKER_HOST"] = "unix:///runner-docker/docker.sock"
            for defaults in ("", "self-hosted,Linux,X64,"):
                with self.subTest(runner=runner, default_labels=bool(defaults)):
                    self.env["RUNNER_LABELS"] = defaults + "espcontrol,runner," + custom_labels
                    with patch.object(readiness, "RUNNER02_HOOK", self.hook), \
                         patch.object(readiness, "RUNNER02_WORK_ROOT", self.work.parent):
                        self.check("jtenniswood/espcontrol", runner)

    def test_runner01_compose_labels_pass(self):
        self.env.update(GITHUB_REPOSITORY="jtenniswood/espcontrol",
                        ACTUAL_RUNNER_NAME="espcontrol-runner01-1",
                        RUNNER_LABELS="espcontrol,runner")
        self.check("jtenniswood/espcontrol", "espcontrol-runner01-1")

    def test_runner02_wrong_instance_label_refused(self):
        self.env.update(GITHUB_REPOSITORY="jtenniswood/espcontrol",
                        ACTUAL_RUNNER_NAME="espcontrol-runner02-a",
                        RUNNER_LABELS="espcontrol,runner,runner02,espcontrol-runner02-b")
        with self.assertRaisesRegex(RuntimeError, "Missing required runner labels"):
            self.check("jtenniswood/espcontrol", "espcontrol-runner02-a")

    def test_missing_required_label_refused_even_with_other_labels(self):
        for labels in ("runner,github-runner-project", "project,github-runner-project",
                       ""):
            with self.subTest(labels=labels):
                self.env["RUNNER_LABELS"] = "host-group," + labels
                with self.assertRaisesRegex(RuntimeError, "Missing required runner labels"):
                    self.check()

    def test_wrong_repository_or_runner_refused(self):
        for key in ["GITHUB_REPOSITORY", "ACTUAL_RUNNER_NAME", "ACTUAL_RUNNER_OS", "ACTUAL_RUNNER_ARCH"]:
            with self.subTest(key=key):
                old = self.env[key]
                self.env[key] = "wrong"
                with self.assertRaises(RuntimeError): self.check()
                self.env[key] = old

    def test_old_labels_and_dind_refused(self):
        for key, value in [("RUNNER_LABELS", "project,server,dev"),
                           ("DOCKER_HOST", "tcp://github-runner-docker:2375"),
                           ("RUNNER_CLEANUP_DOCKER", "true")]:
            with self.subTest(key=key):
                old = self.env[key]
                self.env[key] = value
                with self.assertRaises(RuntimeError): self.check()
                self.env[key] = old

    def test_bootstrap_token_presence_refused_without_printing_value(self):
        for value in ["", "test-value-not-a-credential"]:
            self.env["ACCESS_TOKEN"] = value
            with self.assertRaisesRegex(RuntimeError, "bootstrap") as raised: self.check()
            self.assertNotIn("test-value-not-a-credential", str(raised.exception))

    def test_non_executable_hook_refused(self):
        self.hook.chmod(0o644)
        with self.assertRaises(RuntimeError): self.check()

    def test_storage_drift_refused(self):
        real_command = self.command
        for change in [{"fstype": "tmpfs"}, {"size": 50000000000}, {"source": "/dev/sda1"},
                       {"size": 1000000000}, {"maj:min": "8:1"}]:
            with self.subTest(change=change):
                def altered(args):
                    import json
                    result = real_command(args)
                    if args[0] == "findmnt" and ("maj:min" not in change or args[-1] == str(self.temp)):
                        data = json.loads(result)
                        data["filesystems"][0].update(change)
                        return json.dumps(data)
                    return result
                with patch.object(self, "command", side_effect=altered):
                    with self.assertRaises(RuntimeError): self.check()

    def test_checkout_mismatch_refused(self):
        self.env["GITHUB_SHA"] = "b" * 40
        with self.assertRaises(RuntimeError): self.check()

    def test_missing_socket_refused(self):
        with patch.object(readiness, "is_socket", return_value=False):
            # check() sets the positive fixture; directly exercise the predicate helper instead.
            with patch.dict(os.environ, self.env, clear=True), \
                 patch.object(readiness, "command", side_effect=self.command), \
                 patch.object(readiness.platform, "system", return_value="Linux"), \
                 patch.object(readiness.platform, "machine", return_value="x86_64"):
                with self.assertRaises(RuntimeError): readiness.verify("owner/project", "github-runner-project")


if __name__ == "__main__":
    unittest.main()
