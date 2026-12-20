#!/usr/bin/env python3
"""Smoke tests for scripts/firmware_release.py."""

from __future__ import annotations

from contextlib import redirect_stderr
from functools import partial
import hashlib
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import io
import json
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
from threading import Thread
from unittest.mock import patch

from build import BuildError, load_published_web_bundles
import firmware_release
import prepare_c6_firmware
import prepare_release_web_assets


SLUG = "guition-esp32-s3-4848s040"
RECOVERY_SLUG = "guition-esp32-p4-jc4880p443"
VERSION = "v9.8.7"
CHIP = "ESP32-S3"
PROJECT_NAME = "jtenniswood.espcontrol"
ESPHOME_ENV = Path(__file__).resolve().parents[1] / ".github" / "esphome.env"
RELEASE_WORKFLOW = Path(__file__).resolve().parents[1] / ".github" / "workflows" / "release.yml"
PAGES_WORKFLOW = Path(__file__).resolve().parents[1] / ".github" / "workflows" / "pages.yml"
FIRMWARE_COMPILE_WORKFLOW = Path(__file__).resolve().parents[1] / ".github" / "workflows" / "firmware-compile.yml"
NIGHTLY_FIRMWARE_WORKFLOW = Path(__file__).resolve().parents[1] / ".github" / "workflows" / "nightly-firmware.yml"
ROOT = Path(__file__).resolve().parents[1]
RELEASE_CONTRACT = ROOT / "product" / "release_contract.json"
WEB_MANIFEST = ROOT / "docs" / "public" / "webserver" / "web-assets.json"
WEB_ROOT = WEB_MANIFEST.parent
SOURCE_REVISION = "a" * 40
RELEASE_SKILL = (
    Path(__file__).resolve().parents[1]
    / ".agents"
    / "skills"
    / "release"
    / "SKILL.md"
)
ESPHOME_ENV_RE = re.compile(r"^ESPHOME_VERSION=20[0-9]{2}\.[0-9]{1,2}\.[0-9]{1,2}$")


class QuietHandler(SimpleHTTPRequestHandler):
    def log_message(self, format: str, *args: object) -> None:
        pass


def write_image(path: Path, *strings: str) -> None:
    payload = bytearray(b"\x00header\x00")
    for item in strings:
        payload.extend(item.encode("ascii"))
        payload.append(0)
    path.write_bytes(bytes(payload))


def project_version_string(version: str) -> str:
    return f"Project {PROJECT_NAME} version {version}"


def release_image_strings(version: str, *extra: str) -> tuple[str, ...]:
    return (
        version,
        project_version_string(version),
        "package_import_url",
        version,
        PROJECT_NAME,
        "project_version",
        *extra,
    )


def write_release_image(path: Path, version: str, *extra: str) -> None:
    write_image(path, *release_image_strings(version, *extra))


def run_ok(args: list[str]) -> None:
    code = firmware_release.main(args)
    assert code == 0, f"{args} exited {code}"


def run_fails(args: list[str]) -> None:
    with redirect_stderr(io.StringIO()):
        code = firmware_release.main(args)
    assert code != 0, f"{args} unexpectedly passed"


class FakeGitHub:
    def __init__(self, tag: str, draft: bool = True, wrong_size: bool = False) -> None:
        self.tag = tag
        self.draft = draft
        self.wrong_size = wrong_size
        self.assets: list[dict[str, object]] = []
        self.calls: list[list[str]] = []

    def __call__(self, arguments: list[str]) -> str:
        self.calls.append(arguments)
        if arguments[:2] == ["release", "view"]:
            return json.dumps({"tagName": self.tag, "isDraft": self.draft, "assets": self.assets})
        if arguments[:2] == ["release", "upload"]:
            end = arguments.index("--clobber")
            files = [Path(value) for value in arguments[3:end]]
            self.assets = [
                {
                    "name": path.name,
                    "size": path.stat().st_size + (1 if self.wrong_size else 0),
                }
                for path in files
            ]
            return ""
        if arguments[:2] == ["release", "edit"]:
            self.draft = False
            return ""
        raise AssertionError(f"unexpected fake gh command: {arguments}")


def validate_esphome_env(path: Path) -> None:
    lines = path.read_text(encoding="utf-8").splitlines()
    assert len(lines) == 1, f"{path}: expected exactly one ESPHOME_VERSION line"
    assert ESPHOME_ENV_RE.fullmatch(lines[0]), (
        f"{path}: expected ESPHOME_VERSION to be a stable numeric ESPHome release, "
        "for example ESPHOME_VERSION=2026.8.1"
    )


def test_esphome_env_format() -> None:
    validate_esphome_env(ESPHOME_ENV)
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        valid = base / "valid.env"
        valid.write_text("ESPHOME_VERSION=2026.8.1\n", encoding="utf-8")
        validate_esphome_env(valid)

        for value in (
            "",
            "export ESPHOME_VERSION=2026.8.1\n",
            "ESPHOME_VERSION=\"2026.8.1\"\n",
            "ESPHOME_VERSION=2026.8.1-beta.1\n",
            "OTHER_VERSION=2026.8.1\n",
            "ESPHOME_VERSION=2026.8.1\nEXTRA=value\n",
        ):
            invalid = base / "invalid.env"
            invalid.write_text(value, encoding="utf-8")
            try:
                validate_esphome_env(invalid)
            except AssertionError:
                pass
            else:
                raise AssertionError(f"invalid ESPHome env value passed validation: {value!r}")


def test_release_workflow_uses_current_ota_output() -> None:
    workflow = RELEASE_WORKFLOW.read_text(encoding="utf-8")
    current_copy = 'cp "${BUILD_DIR}/firmware.ota.bin" dist/firmware/${{ matrix.slug }}.ota.bin'
    legacy_copy = 'cp "${BUILD_DIR}/firmware.bin" dist/firmware/${{ matrix.slug }}.ota.bin'
    assert current_copy in workflow, "release workflow must package ESPHome's firmware.ota.bin output"
    assert legacy_copy not in workflow, "release workflow still packages the obsolete firmware.bin output"
    assert "types: [published]" not in workflow, "public releases must not start an incomplete firmware build"
    assert "required: true" in workflow, "release workflow must require an explicit draft tag"
    build_jobs, publish_job = workflow.split("\n  publish:\n", 1)
    assert "scripts/firmware_release.py verify-draft" not in build_jobs
    assert publish_job.index("scripts/firmware_release.py verify-draft") < publish_job.index(
        "scripts/firmware_release.py publish-draft"
    ), "the publishing job must verify the private draft before uploading firmware"
    assert "scripts/firmware_release.py generate-release-manifest" in workflow
    assert "scripts/firmware_release.py verify-release-manifest" in workflow
    assert "scripts/firmware_release.py verify-bundle" in workflow
    assert "scripts/firmware_release.py publish-draft" in workflow
    assert "--source-revision" in workflow
    assert "scripts/firmware_release.py verify-recovery" in workflow
    assert "scripts/check_release_contract.py --github-repository" in workflow
    assert "GH_TOKEN: ${{ github.token }}" in workflow
    assert "CMake ${CMAKE_VERSION} is older than the required version 3.20" in workflow
    assert '"cmake==3.31.10"' in workflow
    assert "npx playwright install --with-deps chromium" in workflow
    assert str(prepare_c6_firmware.C6_RELATIVE_PATH) in workflow
    assert "path: dist/firmware/" in workflow, "publishable firmware must use the dist boundary"
    assert "name: Prepare release web assets" in workflow
    assert "scripts/prepare_release_web_assets.py" in workflow
    assert "--legacy-web-manifest" in workflow
    assert "--published-web-assets" in workflow
    assert "unique | .[]" in workflow
    assert "name: Upload release web assets" in workflow
    assert "name: Download release web assets" in workflow
    assert "dist/release-web-assets" in workflow
    assert "Include release web assets in distribution" in workflow


def test_device_matrix_sparse_checkouts_include_product_model() -> None:
    required_paths = (
        "common/device/screen_clock.yaml",
        "product/model_v2.json",
        "scripts/product_model_v2.py",
        "product/v2/icons.json",
        "product/v2/card_contract.json",
        "product/v2/entity_names.json",
        "product/v2/translations/strings.*.txt",
        "product/v2/product_compatibility.json",
    )
    nightly = NIGHTLY_FIRMWARE_WORKFLOW.read_text(encoding="utf-8")
    assert "uses: ./.github/workflows/release.yml" in nightly
    assert "nightly: true" in nightly
    workflow = FIRMWARE_COMPILE_WORKFLOW.read_text(encoding="utf-8")
    for required_path in required_paths:
        assert required_path in workflow, (
            f"{FIRMWARE_COMPILE_WORKFLOW.name} sparse device-matrix checkout is missing {required_path}"
        )


def test_pages_excludes_draft_prereleases() -> None:
    workflow = PAGES_WORKFLOW.read_text(encoding="utf-8")
    assert "select((.draft | not) and .prerelease)" in workflow
    assert "select(.prerelease)" not in workflow
    assert 'select((.draft | not) and .prerelease and (.tag_name | startswith("v0.0.0-nightly.") or contains("-pinning.") | not))' in workflow
    assert workflow.count("!contains(github.event.workflow_run.head_branch, '-pinning.')") == 3
    assert 'stage_channel stable "$STABLE_TAG"' in workflow
    assert 'stage_channel nightly "$nightly_tag"' in workflow
    assert 'workflows: ["Build Release", "Nightly Firmware"]' in workflow
    assert "actions: read" in workflow
    assert "name: Download verified release web assets" in workflow
    assert "run-id: ${{ github.event.workflow_run.id }}" in workflow
    assert "name: Use verified release web assets" in workflow
    assert "if: github.event_name != 'workflow_run'" in workflow


def test_release_skill_creates_selected_tag_before_draft() -> None:
    skill = RELEASE_SKILL.read_text(encoding="utf-8")
    tag_creation = skill.index('git tag -a "$TAG"')
    assert skill.index('TAG="vX.Y.Z"') < tag_creation
    assert skill.index('TAG="vX.Y.Z-beta.N"') < tag_creation
    assert skill.index('gh release create "$TAG"', tag_creation) > tag_creation


def test_release_preparation_is_workflow_owned() -> None:
    skill = RELEASE_SKILL.read_text(encoding="utf-8")
    workflow = RELEASE_WORKFLOW.read_text(encoding="utf-8")
    pages_workflow = PAGES_WORKFLOW.read_text(encoding="utf-8")
    assert "No preparation PR is required." in skill
    assert "gh pr create --base main" not in skill
    assert "name: Prepare release web assets" in workflow
    assert "name: Prepare published release web assets" in pages_workflow
    assert "--legacy-only" in pages_workflow
    assert "--legacy-web-manifest" in pages_workflow
    assert "--published-web-assets" in pages_workflow
    assert "git push origin main" not in skill
    with TemporaryDirectory() as tmp:
        build_script = Path(tmp) / "build.py"
        build_script.write_text(
            'WEB_ASSET_SUPPORTED_FIRMWARE_VERSIONS = (\n    "dev",\n    "v1.0.0",\n)\n'
            'WEB_ASSET_CURRENT_FIRMWARE_VERSION = None\n',
            encoding="utf-8",
        )
        releases = [
            {"tagName": "v1.0.0-pinning.1", "isDraft": False, "isPrerelease": True},
            {"tagName": "v1.0.0", "isDraft": False, "isPrerelease": False},
            {"tagName": "v0.9.0", "isDraft": False, "isPrerelease": False},
            {"tagName": "v1.1.0-beta.1", "isDraft": False, "isPrerelease": True},
        ]
        assert prepare_release_web_assets.prepare(build_script, "v1.1.0", releases) is True
        assert prepare_release_web_assets.prepare(build_script, "v1.1.0", releases) is False
        assert "v1.0.0-pinning.1" not in build_script.read_text(encoding="utf-8")
        assert (
            '    "dev",\n    "v1.1.0",\n    "v1.0.0",\n    "v0.9.0",\n'
            '    "v1.1.0-beta.1",'
        ) in build_script.read_text(encoding="utf-8")

        assert prepare_release_web_assets.prepare(build_script, "v1.2.0-beta.1", releases) is True
        assert '    "v1.2.0-beta.1",' in build_script.read_text(encoding="utf-8")
        assert '    "v1.1.0-beta.1",' not in build_script.read_text(encoding="utf-8")
        assert prepare_release_web_assets.prepare(
            build_script, "v1.2.0-beta.1", releases, set_current_version=False
        ) is True
        assert "WEB_ASSET_CURRENT_FIRMWARE_VERSION = None" in build_script.read_text(encoding="utf-8")


def make_release_files(base: Path, slug: str = SLUG, version: str = VERSION) -> tuple[Path, Path, Path]:
    factory = base / f"{slug}.factory.bin"
    ota = base / f"{slug}.ota.bin"
    manifest = base / f"{slug}.manifest.json"
    write_release_image(factory, version)
    write_release_image(ota, version)
    run_ok([
        "manifest",
        "--slug", slug,
        "--chip", "ESP32-P4" if slug == RECOVERY_SLUG else CHIP,
        "--version", version,
        "--factory", str(factory),
        "--ota", str(ota),
        "--out", str(manifest),
    ])
    assert json.loads(manifest.read_text())["new_install_improv_wait_time"] == 0
    return manifest, factory, ota


def make_recovery_files(
    base: Path, slug: str = RECOVERY_SLUG, version: str = VERSION
) -> tuple[Path, Path, Path, Path, Path]:
    normal_manifest, normal_factory, normal_ota = make_release_files(base, slug, version)
    recovery = base / f"{slug}.recovery.bin"
    recovery_manifest = base / f"{slug}.recovery.manifest.json"
    c6_firmware = base / ".build-dependencies" / "network_adapter_esp32c6.bin"
    c6_firmware.parent.mkdir()
    c6_firmware.write_bytes(b"verified-c6-payload")
    with normal_factory.open("ab") as handle:
        handle.write(c6_firmware.read_bytes())
    recovery.write_bytes(normal_factory.read_bytes())
    run_ok([
        "recovery-manifest",
        "--slug", slug,
        "--version", version,
        "--recovery", str(recovery),
        "--out", str(recovery_manifest),
    ])
    assert json.loads(recovery_manifest.read_text())["new_install_improv_wait_time"] == 0
    return recovery_manifest, recovery, c6_firmware, normal_factory, normal_ota


def web_manifest_for(base: Path, device_profiles: list[str]) -> Path:
    data = json.loads(WEB_MANIFEST.read_text(encoding="utf-8"))
    for bundle in data["bundles"]:
        bundle["deviceProfiles"] = device_profiles
        bundle["firmwareVersions"] = [VERSION]
    path = base.parent / "web-assets.json"
    path.write_text(json.dumps(data), encoding="utf-8")
    return path


def test_published_bundle_retention() -> None:
    with TemporaryDirectory() as tmp:
        output = Path(tmp)
        versions = ["v2.14.0", "v2.13.0"]
        sources = {}
        for version in versions:
            content = f"editor for {version}".encode()
            digest = hashlib.sha256(content).hexdigest()
            sources[version] = ({
                "id": digest,
                "path": f"bundles/{digest}/www.js",
                "sha256": digest,
                "webAssetVersion": 2,
                "deviceProfiles": [SLUG],
                "firmwareVersions": [version],
            }, version)
        with patch.object(prepare_release_web_assets, "published_bundle", side_effect=sources.__getitem__), \
             patch.object(prepare_release_web_assets, "bundle_bytes", side_effect=lambda _, version: f"editor for {version}".encode()):
            prepare_release_web_assets.stage_published_bundles(output, versions)

        manifest = output / "web-assets.json"
        entries, files = load_published_web_bundles(manifest, versions)
        assert entries == {version: sources[version][0] for version in versions}
        for version, bundle in entries.items():
            assert files[bundle["path"]] == f"editor for {version}"

        old_bundle = output / entries[versions[-1]]["path"]
        old_bundle.write_text("unexpected contents", encoding="utf-8")
        try:
            load_published_web_bundles(manifest, versions)
        except BuildError as exc:
            assert "invalid digest" in str(exc)
        else:
            raise AssertionError("A damaged older editor bundle was accepted")


def test_v215_editor_uses_native_firmware_feeds() -> None:
    with TemporaryDirectory() as tmp:
        output = Path(tmp)
        original = (
            b'function manifest(){return origin+"/manifest.json"}'
            b'function versions(){return origin+"/versions.json"}'
            b'if(y===i)return{latest_version:r,ota_url:url(y)}'
        )
        digest = hashlib.sha256(original).hexdigest()
        versions = ["v2.15.0", "v2.14.0"]

        def published_bundle(version):
            return ({
                "id": digest,
                "sha256": digest,
                "path": f"bundles/{digest}/www.js",
                "webAssetVersion": 2,
                "deviceProfiles": [SLUG],
                "firmwareVersions": [version],
            }, SOURCE_REVISION)

        with patch.object(prepare_release_web_assets, "published_bundle", side_effect=published_bundle), \
             patch.object(prepare_release_web_assets, "bundle_bytes", return_value=original):
            prepare_release_web_assets.stage_published_bundles(output, versions)

        entries, files = load_published_web_bundles(output / "web-assets.json", versions)
        assert entries["v2.14.0"]["sha256"] == digest
        assert files[entries["v2.14.0"]["path"]].encode() == original
        patched = files[entries["v2.15.0"]["path"]]
        assert '"/native.json"' in patched
        assert '"/native-versions.json"' in patched
        assert 'y.split("/").pop()===i' in patched


def test_web_bundle_compatibility_aliases() -> None:
    with TemporaryDirectory() as tmp:
        path = web_manifest_for(Path(tmp) / "release", [SLUG])
        original = json.loads(path.read_text())
        bundle = firmware_release.current_web_bundle(path, WEB_ROOT)
        assert bundle["webAssetVersion"] == 2
        for field, value in [("webAssetVersion", 2), ("sha256", "0" * 64), ("deviceProfiles", [])]:
            data = json.loads(json.dumps(original))
            data["bundles"][1][field] = value
            path.write_text(json.dumps(data))
            try:
                firmware_release.current_web_bundle(path, WEB_ROOT)
            except firmware_release.FirmwareReleaseError:
                pass
            else:
                raise AssertionError(f"web manifest accepted an inconsistent alias: {field}")


def record_release_provenance(
    base: Path, slugs: list[str], recovery_slugs: list[str] | None = None
) -> None:
    web_manifest = web_manifest_for(base, slugs)
    firmware_release.generate_release_manifest(
        base,
        slugs,
        VERSION,
        SOURCE_REVISION,
        RELEASE_CONTRACT,
        web_manifest,
        WEB_ROOT,
        recovery_slugs,
    )


def publish_release(
    base: Path,
    slugs: list[str],
    notes: Path,
    github: FakeGitHub,
    recovery_slugs: list[str] | None = None,
) -> None:
    web_manifest = web_manifest_for(base, slugs)
    firmware_release.publish_draft_release(
        base,
        slugs,
        VERSION,
        "owner/repo",
        notes,
        recovery_slugs,
        SOURCE_REVISION,
        RELEASE_CONTRACT,
        web_manifest,
        WEB_ROOT,
        gh_runner=github,
    )


def test_recovery_manifest_and_payload_verification() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        recovery_manifest, recovery, c6, normal_factory, normal_ota = make_recovery_files(base)
        web_manifest = web_manifest_for(base, [RECOVERY_SLUG])
        verify_args = [
            "verify-recovery",
            "--slug", RECOVERY_SLUG,
            "--version", VERSION,
            "--manifest", str(recovery_manifest),
            "--recovery", str(recovery),
            "--c6-firmware", str(c6),
            "--normal-factory", str(normal_factory),
            "--normal-ota", str(normal_ota),
        ]
        run_ok(verify_args)
        run_ok([
            "generate-release-manifest",
            "--version", VERSION,
            "--dir", str(base),
            "--slugs", RECOVERY_SLUG,
            "--recovery-slugs", RECOVERY_SLUG,
            "--source-revision", SOURCE_REVISION,
            "--release-contract", str(RELEASE_CONTRACT),
            "--web-manifest", str(web_manifest),
            "--web-root", str(WEB_ROOT),
        ])
        run_ok([
            "verify-bundle",
            "--version", VERSION,
            "--dir", str(base),
            "--slugs", RECOVERY_SLUG,
            "--recovery-slugs", RECOVERY_SLUG,
        ])

        payload = c6.read_bytes()
        for image in (normal_factory, recovery, normal_ota):
            original = image.read_bytes()
            image.write_bytes(original + payload)
            run_fails(verify_args)
            if image != normal_ota:
                image.write_bytes(original.replace(payload, b""))
                run_fails(verify_args)
            image.write_bytes(original)


def test_c6_dependency_preparation_is_verified_and_atomic() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        source = base / "source.bin"
        output = base / "cache" / "firmware.bin"
        payload = b"test-c6-firmware"
        source.write_bytes(payload)
        original_hash = prepare_c6_firmware.C6_SHA256
        prepare_c6_firmware.C6_SHA256 = hashlib.sha256(payload).hexdigest()
        try:
            prepare_c6_firmware.prepare(output, source.as_uri())
            assert output.read_bytes() == payload

            source.write_bytes(b"different-source")
            prepare_c6_firmware.prepare(output, source.as_uri())
            assert output.read_bytes() == payload, "verified cache should be reused"

            output.write_bytes(b"corrupt-cache")
            try:
                prepare_c6_firmware.prepare(output, source.as_uri())
            except prepare_c6_firmware.C6FirmwareError:
                pass
            else:
                raise AssertionError("checksum mismatch unexpectedly passed")
            assert not output.exists(), "invalid dependency should not remain cached"
            assert not list(output.parent.glob("*.tmp")), "temporary downloads were not cleaned"
        finally:
            prepare_c6_firmware.C6_SHA256 = original_hash


def test_recovery_sources_stay_complete() -> None:
    recovery_yaml = (ROOT / "common/device/esp32_c6_recovery.yaml").read_text(
        encoding="utf-8"
    )
    assert f'version: "{prepare_c6_firmware.C6_VERSION}"' in recovery_yaml
    assert f'sha256: "{prepare_c6_firmware.C6_SHA256}"' in recovery_yaml
    assert str(prepare_c6_firmware.C6_RELATIVE_PATH).replace(
        ".firmware-deps/", "../.firmware-deps/"
    ) in recovery_yaml
    recovery_source = (ROOT / "components/c6_recovery/c6_recovery.cpp").read_text(
        encoding="utf-8"
    )
    recovery_header = (ROOT / "components/c6_recovery/c6_recovery.h").read_text(
        encoding="utf-8"
    )
    assert "esp_hosted_connect_to_slave()" in recovery_source
    assert "setup_priority::WIFI + 1.0f" in recovery_header
    assert "current_version > target_version" in recovery_source
    assert "current_version < target_version" in recovery_source
    online_updater = (
        ROOT / "common/device/esp32_c6_firmware_update.yaml"
    ).read_text(encoding="utf-8")
    assert "platform: c6_update" in online_updater
    assert "source: https://esphome.github.io/esp-hosted-firmware/" in online_updater
    p4_slugs = [
        entry["slug"]
        for entry in json.loads(
            subprocess.run(
                ["python3", "scripts/device_matrix.py", "release"],
                cwd=ROOT,
                check=True,
                capture_output=True,
                text=True,
            ).stdout
        )["include"]
        if entry["recovery"]
    ]
    for slug in p4_slugs:
        wrapper = ROOT / "builds" / f"{slug}.recovery.yaml"
        assert wrapper.is_file(), f"{slug}: recovery build wrapper is missing"
        assert f"!include {slug}.factory.yaml" in wrapper.read_text(encoding="utf-8")
        normal_factory = ROOT / "builds" / f"{slug}.factory.yaml"
        factory = normal_factory.read_text(encoding="utf-8")
        assert "esp32_c6_recovery" in factory
        assert "!include ../common/device/${c6_usb_package}.yaml" in factory


def test_valid_files_and_directory() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        manifest, factory, ota = make_release_files(base)
        run_ok([
            "verify-files",
            "--slug", SLUG,
            "--version", VERSION,
            "--manifest", str(manifest),
            "--factory", str(factory),
            "--ota", str(ota),
        ])
        run_ok(["verify-directory", "--version", VERSION, "--dir", str(base), "--slugs", SLUG])


def test_placeholder_fails() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        manifest, factory, ota = make_release_files(base)
        write_release_image(ota, VERSION, project_version_string("dev"))
        run_ok([
            "manifest",
            "--slug", SLUG,
            "--chip", CHIP,
            "--version", VERSION,
            "--factory", str(factory),
            "--ota", str(ota),
            "--out", str(manifest),
        ])
        run_fails([
            "verify-files",
            "--slug", SLUG,
            "--version", VERSION,
            "--manifest", str(manifest),
            "--factory", str(factory),
            "--ota", str(ota),
        ])


def test_unrelated_placeholder_strings_pass() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        manifest, factory, ota = make_release_files(base)
        write_release_image(ota, VERSION, "Version unknown", "Dev", "0.0.0", "Dev build", "dev")
        run_ok([
            "manifest",
            "--slug", SLUG,
            "--chip", CHIP,
            "--version", VERSION,
            "--factory", str(factory),
            "--ota", str(ota),
            "--out", str(manifest),
        ])
        run_ok([
            "verify-files",
            "--slug", SLUG,
            "--version", VERSION,
            "--manifest", str(manifest),
            "--factory", str(factory),
            "--ota", str(ota),
        ])


def test_wrong_manifest_version_fails() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        manifest, factory, ota = make_release_files(base)
        data = json.loads(manifest.read_text())
        data["version"] = "v0.0.1"
        manifest.write_text(json.dumps(data))
        run_fails([
            "verify-files",
            "--slug", SLUG,
            "--version", VERSION,
            "--manifest", str(manifest),
            "--factory", str(factory),
            "--ota", str(ota),
        ])


def test_missing_chip_family_fails() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        manifest, factory, ota = make_release_files(base)
        data = json.loads(manifest.read_text())
        data["builds"][0].pop("chipFamily")
        manifest.write_text(json.dumps(data))
        run_fails([
            "verify-files",
            "--slug", SLUG,
            "--version", VERSION,
            "--manifest", str(manifest),
            "--factory", str(factory),
            "--ota", str(ota),
        ])


def test_wrong_chip_family_fails() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        manifest, factory, ota = make_release_files(base)
        data = json.loads(manifest.read_text())
        data["builds"][0]["chipFamily"] = "ESP32-P4"
        manifest.write_text(json.dumps(data))
        run_fails([
            "verify-files",
            "--slug", SLUG,
            "--version", VERSION,
            "--manifest", str(manifest),
            "--factory", str(factory),
            "--ota", str(ota),
        ])


def test_wrong_md5_fails() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        manifest, factory, ota = make_release_files(base)
        write_image(ota, VERSION, "changed-after-manifest")
        run_fails([
            "verify-files",
            "--slug", SLUG,
            "--version", VERSION,
            "--manifest", str(manifest),
            "--factory", str(factory),
            "--ota", str(ota),
        ])


def test_missing_asset_fails() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        make_release_files(base)
        (base / f"{SLUG}.factory.bin").unlink()
        run_fails(["verify-directory", "--version", VERSION, "--dir", str(base), "--slugs", SLUG])


def test_release_inventory_rejects_extra_files() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        make_release_files(base)
        (base / "partial-build.log").write_text("not a release asset", encoding="utf-8")
        try:
            firmware_release.verify_release_inventory(base, [SLUG])
        except firmware_release.FirmwareReleaseError:
            pass
        else:
            raise AssertionError("release inventory accepted an unexpected build file")


def test_release_provenance_rejects_a_different_source_revision() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        make_release_files(base)
        record_release_provenance(base, [SLUG])
        web_manifest = web_manifest_for(base, [SLUG])
        firmware_release.verify_release_manifest(
            base,
            [SLUG],
            VERSION,
            SOURCE_REVISION,
            RELEASE_CONTRACT,
            web_manifest,
            WEB_ROOT,
        )
        try:
            firmware_release.verify_release_manifest(
                base,
                [SLUG],
                VERSION,
                "b" * 40,
                RELEASE_CONTRACT,
                web_manifest,
                WEB_ROOT,
            )
        except firmware_release.FirmwareReleaseError:
            pass
        else:
            raise AssertionError("release manifest accepted a different source revision")


def test_draft_release_publishes_only_after_remote_asset_verification() -> None:
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        base = root / "firmware"
        base.mkdir()
        make_release_files(base)
        notes = root / "release-notes.md"
        notes.write_text("Verified release notes\n", encoding="utf-8")
        github = FakeGitHub(VERSION)
        record_release_provenance(base, [SLUG])
        publish_release(base, [SLUG], notes, github)
        assert github.draft is False
        assert [call[:2] for call in github.calls] == [
            ["release", "view"],
            ["release", "upload"],
            ["release", "view"],
            ["release", "edit"],
            ["release", "view"],
        ]


def test_published_or_mismatched_asset_release_stays_unpublished() -> None:
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        base = root / "firmware"
        base.mkdir()
        make_release_files(base)
        notes = root / "release-notes.md"
        notes.write_text("Verified release notes\n", encoding="utf-8")

        record_release_provenance(base, [SLUG])

        already_published = FakeGitHub(VERSION, draft=False)
        try:
            publish_release(base, [SLUG], notes, already_published)
        except firmware_release.FirmwareReleaseError:
            pass
        else:
            raise AssertionError("publisher accepted an already-public release")
        assert len(already_published.calls) == 1

        wrong_size = FakeGitHub(VERSION, wrong_size=True)
        try:
            publish_release(base, [SLUG], notes, wrong_size)
        except firmware_release.FirmwareReleaseError:
            pass
        else:
            raise AssertionError("publisher accepted an asset with the wrong byte size")
        assert wrong_size.draft is True
        assert not any(call[:2] == ["release", "edit"] for call in wrong_size.calls)


def test_wrong_slug_path_fails() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        manifest, factory, ota = make_release_files(base)
        data = json.loads(manifest.read_text())
        data["builds"][0]["ota"]["path"] = "other-panel.ota.bin"
        manifest.write_text(json.dumps(data))
        run_fails([
            "verify-files",
            "--slug", SLUG,
            "--version", VERSION,
            "--manifest", str(manifest),
            "--factory", str(factory),
            "--ota", str(ota),
        ])


def test_public_pages_verification() -> None:
    with TemporaryDirectory() as tmp:
        base = Path(tmp)
        stable_dir = base / "firmware" / SLUG
        stable_dir.mkdir(parents=True)
        stable_manifest, _, _ = make_release_files(stable_dir)
        stable_manifest.rename(stable_dir / "manifest.json")

        beta_dir = stable_dir / "beta"
        beta_dir.mkdir()
        beta_manifest, _, _ = make_release_files(beta_dir, version="v9.8.8-beta.1")
        beta_manifest.rename(beta_dir / "manifest.json")

        handler = partial(QuietHandler, directory=str(base))
        server = ThreadingHTTPServer(("127.0.0.1", 0), handler)
        thread = Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            run_ok([
                "verify-pages",
                "--version", VERSION,
                "--base-url", f"http://127.0.0.1:{server.server_port}",
                "--slugs", SLUG,
            ])
        finally:
            server.shutdown()
            thread.join(timeout=5)


def main() -> int:
    test_esphome_env_format()
    test_release_workflow_uses_current_ota_output()
    test_device_matrix_sparse_checkouts_include_product_model()
    test_pages_excludes_draft_prereleases()
    test_release_skill_creates_selected_tag_before_draft()
    test_valid_files_and_directory()
    test_published_bundle_retention()
    test_v215_editor_uses_native_firmware_feeds()
    test_web_bundle_compatibility_aliases()
    test_placeholder_fails()
    test_unrelated_placeholder_strings_pass()
    test_wrong_manifest_version_fails()
    test_missing_chip_family_fails()
    test_wrong_chip_family_fails()
    test_wrong_md5_fails()
    test_missing_asset_fails()
    test_release_inventory_rejects_extra_files()
    test_recovery_manifest_and_payload_verification()
    test_c6_dependency_preparation_is_verified_and_atomic()
    test_recovery_sources_stay_complete()
    test_draft_release_publishes_only_after_remote_asset_verification()
    test_published_or_mismatched_asset_release_stays_unpublished()
    test_wrong_slug_path_fails()
    test_public_pages_verification()
    print("Firmware release helper tests passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
