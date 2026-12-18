#!/usr/bin/env python3
"""Tests for staging firmware channel packages without network requests."""

import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))

from firmware_release import FirmwareReleaseError, PROJECT_NAME, load_manifest, md5sum, release_asset_hashes
import stage_firmware_channel as channel_stage
import nightly_firmware
from prepare_release_web_assets import supported_versions


SLUG = "guition-esp32-s3-4848s040"
TAG = "v2.16.0"
REVISION = "a" * 40


NIGHTLY = "v0.0.0-nightly.123"


class NightlyTest(unittest.TestCase):
    def test_only_published_revisions_suppress_builds(self):
        release = {"tag_name": NIGHTLY, "draft": False, "prerelease": True, "target_commitish": REVISION}
        self.assertTrue(nightly_firmware.already_released([release], [], REVISION))
        self.assertFalse(nightly_firmware.already_released([release], [], "b" * 40))
        self.assertFalse(nightly_firmware.already_released([{**release, "draft": True}], [NIGHTLY], REVISION))
        self.assertFalse(nightly_firmware.already_released([], [], REVISION))
        full = {"tag_name": TAG, "draft": False, "target_commitish": "main"}
        self.assertTrue(nightly_firmware.already_released([full], [TAG], REVISION))
        self.assertFalse(nightly_firmware.already_released([full], [], REVISION))

    def test_draft_retry_must_match_commit_and_channel(self):
        draft = {"tag_name": NIGHTLY, "draft": True, "prerelease": True, "target_commitish": REVISION}
        with patch.object(nightly_firmware, "run_gh") as github:
            nightly_firmware.prepare_draft("owner/repo", NIGHTLY, REVISION, [draft])
            for changed in ({"target_commitish": "main"}, {"prerelease": False}, {"draft": False}):
                with self.assertRaises(ValueError):
                    nightly_firmware.prepare_draft("owner/repo", NIGHTLY, REVISION, [{**draft, **changed}])
            github.assert_not_called()
            nightly_firmware.prepare_draft("owner/repo", NIGHTLY, REVISION, [])
            self.assertIn("--prerelease", github.call_args.args[0])
            self.assertIn(REVISION, github.call_args.args[0])

    def test_nightly_does_not_replace_beta(self):
        versions = supported_versions(TAG, [
            {"tagName": NIGHTLY, "isDraft": False, "isPrerelease": True},
            {"tagName": "v2.18.0-beta.1", "isDraft": False, "isPrerelease": True},
        ])
        self.assertNotIn(NIGHTLY, versions)
        self.assertIn("v2.18.0-beta.1", versions)


class ChannelStagingTest(unittest.TestCase):
    def setUp(self):
        scratch = TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.source = self.root / "release"
        self.source.mkdir()
        self.output = self.root / "artifact"
        self.ota = self.source / f"{SLUG}.ota.bin"
        self.factory = self.source / f"{SLUG}.factory.bin"
        image = "\0".join((
            TAG, f"Project {PROJECT_NAME} version {TAG}",
            "package_import_url", TAG, PROJECT_NAME, "project_version",
        )).encode()
        self.ota.write_bytes(image)
        self.factory.write_bytes(image)
        channel_stage.write_json(self.source / f"{SLUG}.manifest.json", {
            "version": TAG,
            "home_assistant_domain": "esphome",
            "builds": [{
                "chipFamily": "ESP32-S3",
                "ota": {
                    "path": self.ota.name,
                    "md5": md5sum(self.ota),
                    "release_url": f"https://github.com/jtenniswood/espcontrol/releases/tag/{TAG}",
                },
                "parts": [{"path": self.factory.name, "offset": 0}],
            }],
        })
        channel_stage.write_json(self.source / "release-manifest.json", {
            "schemaVersion": 1,
            "releaseVersion": TAG,
            "sourceRevision": REVISION,
            "firmwareAssets": release_asset_hashes(self.source, [SLUG]),
            "webBundle": {"deviceProfiles": [SLUG]},
        })

    def test_outputs_are_isolated_and_paths_resolve(self):
        for channel in channel_stage.CHANNELS:
            with self.subTest(channel=channel):
                output = self.root / channel
                release_date = "2026-12-13"
                self.assertEqual(channel_stage.stage_release(self.source, output, channel, TAG, REVISION, release_date), [SLUG])
                device = output / "firmware" / SLUG
                directory = device / channel
                self.assertEqual(list(device.iterdir()), [directory])
                native = load_manifest(directory / "native.json")
                installer = load_manifest(directory / "manifest.json")
                history = load_manifest(directory / "versions.json")
                self.assertNotIn("parts", native["builds"][0])
                expected_date = release_date if channel == "nightly" else None
                self.assertEqual(native.get("release_date"), expected_date)
                self.assertEqual(installer.get("release_date"), expected_date)
                self.assertEqual(history["versions"][0].get("release_date"), expected_date)
                self.assertEqual(native["version"], TAG)
                ota = native["builds"][0]["ota"]
                self.assertEqual(history["versions"][0]["ota"], ota)
                self.assertEqual((directory / ota["path"]).read_bytes(), self.ota.read_bytes())
                factory = installer["builds"][0]["parts"][0]
                self.assertEqual((directory / factory["path"]).read_bytes(), self.factory.read_bytes())
                self.assertEqual(Path(ota["path"]).parent, Path("versions") / TAG)

    def test_wrong_revision_does_not_produce_an_artifact(self):
        with self.assertRaisesRegex(FirmwareReleaseError, "selected tag and commit"):
            channel_stage.stage_release(self.source, self.output, "stable", TAG, "b" * 40)
        self.assertFalse(self.output.exists())

    def test_corrupted_binary_does_not_produce_an_artifact(self):
        self.ota.write_bytes(b"corrupted")
        with self.assertRaisesRegex(FirmwareReleaseError, "checksum"):
            channel_stage.stage_release(self.source, self.output, "stable", TAG, REVISION)
        self.assertFalse(self.output.exists())

    def test_drafts_and_stable_prereleases_are_rejected_before_download(self):
        for channel, tag, draft, prerelease in (
            ("stable", NIGHTLY, False, True),
            ("latest", NIGHTLY, False, True),
            ("nightly", TAG, False, False),
            ("nightly", NIGHTLY, False, False),
            ("nightly", NIGHTLY, True, True),
            ("stable", TAG, True, False),
            ("latest", TAG, True, False),
            ("stable", f"{TAG}-beta.1", False, True),
        ):
            with self.subTest(channel=channel, tag=tag, draft=draft):
                response = json.dumps({"tagName": tag, "isDraft": draft, "isPrerelease": prerelease})
                with patch.object(channel_stage, "run_gh", return_value=response) as github:
                    with self.assertRaises(FirmwareReleaseError):
                        channel_stage.prepare_channel("jtenniswood/espcontrol", channel, tag, self.output)
                    github.assert_called_once()


if __name__ == "__main__":
    unittest.main()
