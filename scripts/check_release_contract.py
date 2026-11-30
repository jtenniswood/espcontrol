#!/usr/bin/env python3
"""Verify that every release-facing artifact declares one compatible contract."""

from __future__ import annotations

from itertools import dropwhile
import json
import os
import re
from urllib.request import Request, urlopen
from pathlib import Path
from tempfile import TemporaryDirectory
from firmware_release import current_web_bundle
from panel_config_navigation_policy import navigation_depths, reader_floor_releases, validate_navigation_reader_floor


ROOT = Path(__file__).resolve().parents[1]
CONTRACT = ROOT / "product" / "release_contract.json"
PRODUCT_MODEL = ROOT / "product" / "model_v2.json"
DEVICE_MANIFEST = ROOT / "devices" / "manifest.json"
WEB_MANIFEST = ROOT / "docs" / "public" / "webserver" / "web-assets.json"
DOCUMENT_HEADER = ROOT / "components" / "espcontrol" / "panel_config_document.h"
CAPABILITIES_HEADER = ROOT / "components" / "espcontrol" / "panel_config_capabilities.h"
COMPATIBILITY_POLICY = ROOT / "components" / "espcontrol" / "configuration_release_policy.h"
FIRMWARE_MODES = {
    "dual-write": "DUAL_WRITE",
    "read-import-only": "READ_IMPORT_ONLY",
    "native-only": "NATIVE_ONLY",
}


def read_json(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def constant(path: Path, name: str) -> int:
    match = re.search(rf"constexpr uint16_t {name} = (\d+);", path.read_text(encoding="utf-8"))
    if not match:
        raise AssertionError(f"{path.relative_to(ROOT)}: missing {name}")
    return int(match.group(1))


def compatibility_policy(contract: dict) -> dict:
    compatibility = contract.get("panelConfigCompatibility")
    assert isinstance(compatibility, dict), "release contract lacks PanelConfig compatibility policy"
    assert compatibility.get("phase") in FIRMWARE_MODES, (
        "PanelConfig compatibility phase is invalid"
    )
    assert compatibility.get("dualWriteStableReleases") == 2, (
        "PanelConfig compatibility policy must retain two dual-write stable releases"
    )
    assert compatibility.get("readImportOnlyStableReleases") == 1, (
        "PanelConfig compatibility policy must retain one read/import-only stable release"
    )
    if compatibility["phase"] == "native-only":
        gateway = compatibility.get("legacyGatewayRelease")
        assert isinstance(gateway, str) and re.fullmatch(r"v\d+\.\d+\.\d+", gateway), (
            "native-only requires a stable legacy gateway version"
        )
    return compatibility


def validate_release_history(contract: dict, releases: list[dict]) -> None:
    """Require published manifests for the preceding compatibility phase."""
    policy = compatibility_policy(contract)
    validate_navigation_reader_floor(contract, releases)
    if contract["panelConfigDocumentVersion"] > 1:
        for release in reader_floor_releases(contract, releases):
            versions = release["manifest"].get("releaseContract", {}).get("panelConfigReadVersions", [])
            assert contract["panelConfigDocumentVersion"] in versions, (
                "supported downgrade floor includes a release without the required document reader"
            )
    phase = policy["phase"]
    if phase == "dual-write":
        return

    compatibility_version = contract["panelConfigDocumentVersion"]
    if phase == "native-only":
        gateway = next(
            (release for release in releases if release.get("tagName") == policy["legacyGatewayRelease"]),
            None,
        )
        gateway_contract = gateway["manifest"].get("releaseContract", {}) if gateway else {}
        gateway_version = gateway_contract.get("panelConfigDocumentVersion")
        assert (type(gateway_version) is int and 1 <= gateway_version <= compatibility_version and
                gateway_contract.get("panelConfigCompatibility", {}).get("phase") == "read-import-only"), (
            "legacy gateway must be a published read/import-only release"
        )
        compatibility_version = gateway_version

    def published_phase(release: dict) -> str | None:
        declared = release["manifest"].get("releaseContract", {})
        declared_phase = declared.get("panelConfigCompatibility", {}).get("phase")
        declared_version = declared.get("panelConfigDocumentVersion")
        if declared_version == compatibility_version:
            return declared_phase
        if (phase == declared_phase == "native-only" and type(declared_version) is int and
                compatibility_version < declared_version <= contract["panelConfigDocumentVersion"]):
            return declared_phase
        return None

    assert any(published_phase(release) is not None for release in releases), (
        "no published release manifests match this PanelConfig document version"
    )
    tags = [release.get("tagName") for release in releases]
    assert all(tags) and len(set(tags)) == len(tags), (
        "compatibility windows require distinct published stable releases"
    )
    # Retain every stable release in order: filtering by document version can
    # turn two releases separated by a v1 rollback into a consecutive window.
    phases = [published_phase(release) for release in releases]
    preceding = list(dropwhile(lambda published_phase: published_phase == phase, phases))
    if phase == "native-only":
        previous_phase = "read-import-only"
        required = policy["readImportOnlyStableReleases"]
    else:
        previous_phase = "dual-write"
        required = policy["dualWriteStableReleases"]
    assert preceding[:required] == [previous_phase] * required, (
        f"{phase} requires {required} consecutive published {previous_phase} releases "
        "with the required PanelConfig document version"
    )


def github_release_history(repository: str) -> list[dict]:
    """Read immutable release manifests, newest first, from GitHub releases."""
    assert re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repository), (
        "GitHub repository must be OWNER/NAME"
    )
    headers = {"Accept": "application/vnd.github+json"}
    token = os.environ.get("GH_TOKEN") or os.environ.get("GITHUB_TOKEN")
    if token:
        headers["Authorization"] = f"Bearer {token}"

    def fetch_json(url: str) -> object:
        request = Request(url, headers=headers)
        with urlopen(request, timeout=20) as response:  # nosec B310: URLs are checked below.
            return json.loads(response.read().decode("utf-8"))

    releases = []
    page = 1
    while len(releases) < 100:
        batch = fetch_json(f"https://api.github.com/repos/{repository}/releases?per_page=100&page={page}")
        assert isinstance(batch, list), "GitHub releases response was not a list"
        releases.extend(item for item in batch if not item["tag_name"].startswith("v0.0.0-nightly."))
        if len(batch) < 100:
            break
        page += 1
    history = []
    for release in releases[:100]:
        if release.get("draft") or release.get("prerelease"):
            continue
        asset = next((item for item in release.get("assets", []) if item.get("name") == "release-manifest.json"), None)
        if asset is None:
            # Missing proof cannot disappear from a supported downgrade range.
            history.append({"tagName": release.get("tag_name"), "manifest": {}})
            continue
        url = asset.get("browser_download_url")
        assert isinstance(url, str) and url.startswith("https://"), "release manifest asset URL is invalid"
        manifest = fetch_json(url)
        assert isinstance(manifest, dict), "release manifest asset was not a JSON object"
        assert manifest.get("releaseVersion") == release.get("tag_name"), (
            f"published release manifest does not match tag {release.get('tag_name')}"
        )
        assert isinstance(manifest.get("releaseContract"), dict), (
            f"published release {release.get('tag_name')} lacks its release contract"
        )
        history.append({"tagName": release["tag_name"], "manifest": manifest})
    return history


def verify(*, product_model_path: Path = PRODUCT_MODEL,
           compatibility_policy_path: Path = COMPATIBILITY_POLICY) -> dict:
    contract = read_json(CONTRACT)
    read_depth, write_depth = navigation_depths(contract)
    assert contract["schemaVersion"] == 1, "release contract schema version must be 1"
    product_model = read_json(product_model_path)
    assert product_model["modelVersion"] == contract["productModelVersion"], (
        "Product Model version disagrees with release contract"
    )
    document_version = constant(compatibility_policy_path, "PANEL_CONFIG_DURABLE_WRITE_VERSION")
    capabilities = CAPABILITIES_HEADER.read_text(encoding="utf-8")
    assert "PANEL_CONFIG_DURABLE_WRITE_VERSION" in capabilities, (
        "firmware capabilities do not advertise the PanelConfig document version"
    )
    assert constant(DOCUMENT_HEADER, "PANEL_CONFIG_DOCUMENT_VERSION") == 1, (
        "native-v1 codec identity must remain available independently of the durable default"
    )
    assert document_version == contract["panelConfigDocumentVersion"], (
        "PanelConfig document version disagrees with release contract"
    )
    assert document_version == contract.get("panelConfigWriteVersion"), (
        "durable write policy disagrees with release contract"
    )
    assert constant(compatibility_policy_path, "PANEL_CONFIG_STORAGE_READ_NAVIGATION_DEPTH") == read_depth and \
        constant(compatibility_policy_path, "PANEL_CONFIG_STORAGE_WRITE_NAVIGATION_DEPTH") == write_depth, (
        "firmware navigation depths disagree with release contract"
    )
    assert re.search(r"PANEL_CONFIG_WRITE_NAVIGATION_DEPTH\s*=\s*PANEL_CONFIG_STORAGE_WRITE_NAVIGATION_DEPTH;", capabilities), (
        "firmware writable navigation depth must follow its explicit release policy"
    )
    reads = contract.get("panelConfigReadVersions")
    match = re.search(r"PANEL_CONFIG_STORAGE_READ_VERSIONS\s*=\s*\{([\d,\s]+)\}", compatibility_policy_path.read_text(encoding="utf-8"))
    assert match and reads == [int(n) for n in match.group(1).split(",")], (
        "stored document readers disagree with release contract"
    )
    assert isinstance(reads, list) and reads == sorted(set(reads)) and 1 in reads and document_version in reads, (
        "stored document reader policy is invalid"
    )
    assert type(contract["panelConfigDocumentVersion"]) is int and type(contract["panelConfigWriteVersion"]) is int and all(
        type(version) is int and 1 <= version <= 65534 for version in reads), (
        "stored document versions must be integer identities"
    )
    if document_version > 1:
        assert isinstance(contract.get("panelConfigMinimumReaderRelease"), str) and re.fullmatch(
            r"v\d+\.\d+\.\d+", contract["panelConfigMinimumReaderRelease"]), (
            "durable v2 requires an explicit stable minimum reader release"
        )
    capability_web_version = constant(CAPABILITIES_HEADER, "PANEL_CONFIG_WEB_ASSET_VERSION")
    assert capability_web_version == contract["webAssetVersion"], (
        "firmware web-asset version disagrees with release contract"
    )
    device_slugs = list(read_json(DEVICE_MANIFEST)["devices"])
    bundle = current_web_bundle(WEB_MANIFEST, WEB_MANIFEST.parent)
    assert bundle.get("webAssetVersion") == contract["webAssetVersion"], (
        "web-asset version disagrees with release contract"
    )
    assert bundle.get("deviceProfiles") == device_slugs, (
        "web-asset device profiles disagree with generated device manifest"
    )
    compatibility = compatibility_policy(contract)
    expected_mode = "LegacyConfigurationMode::" + FIRMWARE_MODES[compatibility["phase"]]
    assert expected_mode in compatibility_policy_path.read_text(encoding="utf-8"), (
        "firmware PanelConfig compatibility policy disagrees with release contract"
    )
    return contract


def self_test() -> None:
    verify()
    contract = read_json(CONTRACT)
    future = json.loads(json.dumps(contract))
    future["panelConfigCompatibility"]["phase"] = "dual-write"
    future["panelConfigDocumentVersion"] = future["panelConfigWriteVersion"] = 2
    future["panelConfigWriteNavigationDepth"] = 1
    for floor, history, expected in [
        (None, [], False),
        ("v2.10.0", [], False),
        ("v2.10.0", [{"tagName": "v2.10.0", "manifest": {"releaseContract": {"panelConfigReadVersions": [1]}}}], False),
        ("v2.10.0", [{"tagName": "v2.11.0", "manifest": {}}, {"tagName": "v2.10.0", "manifest": {"releaseContract": {"panelConfigReadVersions": [1, 2]}}}], False),
        ("v2.10.0", [{"tagName": "v2.10.0", "manifest": {"releaseContract": {"panelConfigReadVersions": [1, 2]}}}], True),
    ]:
        future["panelConfigMinimumReaderRelease"] = floor
        try:
            validate_release_history(future, history)
        except AssertionError:
            assert not expected, "qualified dual-reader floor was rejected"
        else:
            assert expected, "durable v2 accepted a missing or unreadable downgrade floor"
    read_import_contract = json.loads(json.dumps(contract))
    read_import_contract["panelConfigCompatibility"]["phase"] = "read-import-only"
    read_import_contract.update(panelConfigDocumentVersion=2, panelConfigWriteVersion=2,
                                panelConfigWriteNavigationDepth=1, panelConfigMinimumReaderRelease="v2.10.0")

    def published(phase: str, tag: str) -> dict:
        manifest_contract = json.loads(json.dumps(read_import_contract))
        manifest_contract["panelConfigCompatibility"]["phase"] = phase
        return {"tagName": tag, "manifest": {"releaseContract": manifest_contract}}

    validate_release_history(read_import_contract, [published("dual-write", "v2.11.0"), published("dual-write", "v2.10.0")])
    # Consecutive means consecutive in the complete stable-release history,
    # including releases using an older document version or missing a manifest.
    older_document = published("dual-write", "v2.11.0")
    older_document["manifest"]["releaseContract"].update(
        panelConfigDocumentVersion=1, panelConfigWriteVersion=1,
    )
    for history in [
        [published("dual-write", "v2.12.0"), older_document, published("dual-write", "v2.10.0")],
        [older_document, published("dual-write", "v2.10.1"), published("dual-write", "v2.10.0")],
        [published("dual-write", "v2.12.0"), {"tagName": "v2.11.0", "manifest": {}},
         published("dual-write", "v2.10.0")],
        [published("read-import-only", "v2.13.0"), published("dual-write", "v2.12.0"),
         older_document, published("dual-write", "v2.10.0")],
    ]:
        try:
            validate_release_history(read_import_contract, history)
        except AssertionError as error:
            assert any(message in str(error) for message in (
                "2 consecutive published dual-write", "without the required document reader",
            ))
        else:
            raise AssertionError("compatibility window skipped an intervening stable release")

    for retained_releases in (1, 2, 3):
        history = [published("read-import-only", f"v2.{12 + i}.0")
                   for i in reversed(range(retained_releases))]
        validate_release_history(read_import_contract, history + [
            published("dual-write", "v2.11.0"), published("dual-write", "v2.10.0"),
        ])
    try:
        validate_release_history(read_import_contract, [published("dual-write", "v2.10.0")])
    except AssertionError as error:
        assert "2 consecutive published dual-write" in str(error)
    else:
        raise AssertionError("read/import-only accepted a single published dual-write release")
    try:
        validate_release_history(
            read_import_contract,
            [published("dual-write", "v2.12.0"), published("read-import-only", "v2.11.0"), published("dual-write", "v2.10.0")],
        )
    except AssertionError as error:
        assert "2 consecutive published dual-write" in str(error)
    else:
        raise AssertionError("read/import-only accepted non-consecutive dual-write releases")
    native_only_contract = json.loads(json.dumps(contract))
    native_only_policy = native_only_contract["panelConfigCompatibility"]
    native_only_policy["phase"] = "native-only"
    native_only_policy["legacyGatewayRelease"] = "v2.15.0"
    native_only_contract.update(panelConfigDocumentVersion=1, panelConfigWriteVersion=1,
                                panelConfigWriteNavigationDepth=1, panelConfigMinimumReaderRelease=None)
    def published_v1(phase: str, tag: str) -> dict:
        release = published(phase, tag)
        release["manifest"]["releaseContract"].update(
            panelConfigDocumentVersion=1, panelConfigWriteVersion=1,
            panelConfigMinimumReaderRelease=None,
        )
        return release

    gateway = published_v1("read-import-only", "v2.15.0")
    validate_release_history(native_only_contract, [gateway])
    validate_release_history(
        native_only_contract,
        [published_v1("native-only", "v2.17.0"), published_v1("native-only", "v2.16.0"), gateway],
    )
    try:
        validate_release_history(native_only_contract, [
            published_v1("native-only", "v2.17.0"), published_v1("dual-write", "v2.16.0"), gateway,
        ])
    except AssertionError as error:
        assert "1 consecutive published read-import-only" in str(error)
    else:
        raise AssertionError("native-only accepted release history without a read/import-only release")
    try:
        validate_release_history(native_only_contract, [published_v1("read-import-only", "v2.14.0")])
    except AssertionError as error:
        assert "legacy gateway must be a published" in str(error)
    else:
        raise AssertionError("native-only accepted an unpublished gateway release")
    native_v2_contract = json.loads(json.dumps(native_only_contract))
    native_v2_contract.update(
        panelConfigDocumentVersion=2, panelConfigWriteVersion=2, panelConfigWriteNavigationDepth=2,
        panelConfigMinimumReaderRelease="v2.16.0",
    )
    validate_release_history(native_v2_contract, [
        published("native-only", "v2.17.0"),
        published_v1("native-only", "v2.16.0"),
        gateway,
    ])
    original = PRODUCT_MODEL.read_text(encoding="utf-8")
    original_policy = COMPATIBILITY_POLICY.read_text(encoding="utf-8")
    current_phase = contract["panelConfigCompatibility"]["phase"]
    current_mode = FIRMWARE_MODES[current_phase]
    other_mode = next(mode for phase, mode in FIRMWARE_MODES.items() if phase != current_phase)
    try:
        validate_release_history(read_import_contract, [published("dual-write", "v2.10.0"), published("dual-write", "v2.10.0")])
    except AssertionError as error:
        assert "distinct published" in str(error)
    else:
        raise AssertionError("compatibility window counted one stable release twice")
    # These negative controls may run alongside firmware compilation. Never
    # mutate the actual model or C++ policy header, even briefly.
    with TemporaryDirectory() as temporary:
        model_path = Path(temporary) / "model.json"
        policy_path = Path(temporary) / "policy.h"
        original = PRODUCT_MODEL.read_text(encoding="utf-8")
        original_policy = COMPATIBILITY_POLICY.read_text(encoding="utf-8")
        model_path.write_text(original, encoding="utf-8")
        policy_path.write_text(original_policy, encoding="utf-8")
        product_model = json.loads(original)
        product_model["modelVersion"] = int(product_model["modelVersion"]) + 1
        model_path.write_text(json.dumps(product_model, indent=2) + "\n", encoding="utf-8")
        try:
            verify(product_model_path=model_path, compatibility_policy_path=policy_path)
        except AssertionError as error:
            assert "Product Model version" in str(error)
        else:
            raise AssertionError("mismatched Product Model version was accepted")
        model_path.write_text(original, encoding="utf-8")
        policy_path.write_text(
            original_policy.replace(
                f"LegacyConfigurationMode::{current_mode}",
                f"LegacyConfigurationMode::{other_mode}",
            ),
            encoding="utf-8",
        )
        try:
            verify(product_model_path=model_path, compatibility_policy_path=policy_path)
        except AssertionError as error:
            assert "firmware PanelConfig compatibility policy" in str(error)
        else:
            raise AssertionError("mismatched PanelConfig compatibility policy was accepted")


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser()
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument(
        "--github-repository",
        metavar="OWNER/NAME",
        help="verify the published immutable release manifests before advancing compatibility phase",
    )
    args = parser.parse_args()
    if args.self_test:
        self_test()
        print("Release contract self-test passed.")
    else:
        contract = verify()
        if args.github_repository:
            validate_release_history(contract, github_release_history(args.github_repository))
        print("Release contract checks passed.")
