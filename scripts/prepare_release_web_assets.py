#!/usr/bin/env python3
"""Add a release tag to the generated web bundle compatibility source."""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import subprocess
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
BUILD_SCRIPT = ROOT / "scripts" / "build.py"
RELEASE_CONTRACT = ROOT / "product" / "release_contract.json"
RELEASE_TAG_RE = re.compile(r"^v\d+\.\d+\.\d+(?:-[0-9A-Za-z][0-9A-Za-z.-]*)?$")
VERSION_LIST_RE = re.compile(
    r"(?ms)^(WEB_ASSET_SUPPORTED_FIRMWARE_VERSIONS = \(\n)(.*?)(^\))"
)
CURRENT_VERSION_RE = re.compile(
    r"(?m)^WEB_ASSET_CURRENT_FIRMWARE_VERSION = (.+)$"
)
MAX_STABLE_RELEASES = 5
BUNDLE_PATH_RE = re.compile(r"bundles/([0-9a-f]{64})/www\.js")
SOURCE_REVISION_RE = re.compile(r"[0-9a-f]{40}")
# Match the verified release bundle, including its minified manifest parser.
V215_EDITOR_PATCHES = (
    (b'"/manifest.json"', b'"/native.json"'),
    (b'"/versions.json"', b'"/native-versions.json"'),
    (
        b'if(y===i)return{latest_version:r,',
        b'if(y.split("/").pop()===i)return{latest_version:r,',
    ),
)


class PrepareReleaseWebAssetsError(RuntimeError):
    pass


def is_prerelease(tag: str) -> bool:
    return "-" in tag


def release_catalog() -> list[dict]:
    try:
        result = subprocess.run(
            [
                "gh", "release", "list", "--limit", "30",
                "--json", "tagName,isDraft,isPrerelease,publishedAt",
            ],
            check=True,
            capture_output=True,
            text=True,
        )
        data = json.loads(result.stdout)
    except (OSError, subprocess.CalledProcessError, json.JSONDecodeError) as exc:
        raise PrepareReleaseWebAssetsError(
            "Could not read the published release catalogue with gh"
        ) from exc
    if not isinstance(data, list):
        raise PrepareReleaseWebAssetsError("GitHub release catalogue is not a list")
    return [release for release in data if isinstance(release, dict)]


def supported_versions(
    tag: str, releases: list[dict], pinned: tuple[str, ...] = ()
) -> list[str]:
    published = [
        release
        for release in releases
        if release.get("isDraft") is False and isinstance(release.get("tagName"), str)
    ]
    stable = [
        release["tagName"]
        for release in published
        if release.get("isPrerelease") is False
    ]
    prereleases = [
        release["tagName"]
        for release in published
        if release.get("isPrerelease") is True
    ]
    if is_prerelease(tag):
        prereleases = [tag]
    else:
        stable = [tag, *stable]
    stable = list(dict.fromkeys(stable))[:MAX_STABLE_RELEASES]
    # Panels following the compatibility feed still need their immutable editor
    # after the gateway release ages out of the ordinary compatibility window.
    policy = json.loads(RELEASE_CONTRACT.read_text(encoding="utf-8")).get("panelConfigCompatibility", {})
    gateway_tag = policy.get("legacyGatewayRelease")
    if gateway_tag and gateway_tag not in stable:
        stable.append(gateway_tag)
    prereleases = list(dict.fromkeys(prereleases))[:1]
    return list(dict.fromkeys(["dev", *stable, *prereleases, *pinned]))


def prepare(path: Path, tag: str, releases: list[dict], set_current_version: bool = True,
            pinned: tuple[str, ...] = ()) -> bool:
    if not RELEASE_TAG_RE.fullmatch(tag):
        raise PrepareReleaseWebAssetsError(
            f"{tag!r} is not a full release tag such as v1.2.3 or v1.2.3-beta.1"
        )
    source = path.read_text(encoding="utf-8")
    match = VERSION_LIST_RE.search(source)
    if not match:
        raise PrepareReleaseWebAssetsError(
            f"Could not find WEB_ASSET_SUPPORTED_FIRMWARE_VERSIONS in {path}"
        )
    current_match = CURRENT_VERSION_RE.search(source)
    if not current_match:
        raise PrepareReleaseWebAssetsError(
            f"Could not find WEB_ASSET_CURRENT_FIRMWARE_VERSION in {path}"
        )
    versions = re.findall(r'"([^"]+)"', match.group(2))
    if not versions or versions[0] != "dev":
        raise PrepareReleaseWebAssetsError("web asset compatibility list must start with dev")
    updated_versions = supported_versions(tag, releases, pinned)
    updated_current = (
        f'WEB_ASSET_CURRENT_FIRMWARE_VERSION = "{tag}"'
        if set_current_version
        else "WEB_ASSET_CURRENT_FIRMWARE_VERSION = None"
    )
    if versions == updated_versions and current_match.group(0) == updated_current:
        return False
    entries = "".join(f'    "{version}",\n' for version in updated_versions)
    updated = source[:match.start()] + match.group(1) + entries + match.group(3) + source[match.end():]
    current_match = CURRENT_VERSION_RE.search(updated)
    assert current_match is not None
    updated = updated[:current_match.start()] + updated_current + updated[current_match.end():]
    path.write_text(updated, encoding="utf-8")
    return True


def published_bundle(version: str) -> tuple[dict, str]:
    if not RELEASE_TAG_RE.fullmatch(version):
        raise PrepareReleaseWebAssetsError(f"Invalid published release tag {version!r}")
    result = subprocess.run(
        ["gh", "release", "download", version, "--pattern", "release-manifest.json", "--output", "-"],
        check=True, capture_output=True,
    )
    manifest = json.loads(result.stdout)
    if not isinstance(manifest, dict) or not isinstance(manifest.get("webBundle"), dict):
        raise PrepareReleaseWebAssetsError(f"Missing published web bundle for {version}")
    revision = manifest.get("sourceRevision", "")
    bundle = manifest["webBundle"]
    path = bundle.get("path")
    path_match = BUNDLE_PATH_RE.fullmatch(path) if isinstance(path, str) else None
    profiles = bundle.get("deviceProfiles")
    versions = bundle.get("firmwareVersions")
    if (
        manifest.get("releaseVersion") != version
        or not isinstance(revision, str)
        or not SOURCE_REVISION_RE.fullmatch(revision)
        or path_match is None
        or bundle.get("sha256") != path_match.group(1)
        or bundle.get("id") != bundle["sha256"]
        or not isinstance(versions, list)
        or version not in versions
        or not isinstance(profiles, list)
        or not profiles
        or bundle.get("webAssetVersion") not in (1, 2)
    ):
        raise PrepareReleaseWebAssetsError(f"Invalid published web bundle for {version}")
    return {**bundle, "firmwareVersions": [version]}, revision


def bundle_bytes(bundle: dict, revision: str) -> bytes:
    source = f"{revision}:docs/public/webserver/{bundle['path']}"
    command = ["git", "show", source]
    result = subprocess.run(command, capture_output=True)
    if result.returncode:
        # Release and Pages workspaces can be shallow. Read the exact source
        # recorded in the release manifest, even if Pages dropped the bundle.
        subprocess.run(["git", "fetch", "--no-tags", "--depth=1", "origin", revision], check=True)
        result = subprocess.run(command, check=True, capture_output=True)
    if hashlib.sha256(result.stdout).hexdigest() != bundle["sha256"]:
        raise PrepareReleaseWebAssetsError(f"{source} differs from the published bundle")
    return result.stdout


def stage_published_bundles(output: Path, versions: list[str]) -> None:
    bundles = []
    for version in versions:
        bundle, revision = published_bundle(version)
        path = output / bundle["path"]
        if version == "v2.15.0":
            # Keep the published bundle intact for the releases that share it.
            # Its v2.14.0 users still need the compatibility update feed.
            content = bundle_bytes(bundle, revision)
            for original, replacement in V215_EDITOR_PATCHES:
                if content.count(original) != 1:
                    raise PrepareReleaseWebAssetsError("Unexpected v2.15.0 firmware code in the published editor")
                content = content.replace(original, replacement)
            digest = hashlib.sha256(content).hexdigest()
            bundle = {**bundle, "id": digest, "sha256": digest, "path": f"bundles/{digest}/www.js"}
            path = output / bundle["path"]
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)
        elif not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != bundle["sha256"]:
            content = bundle_bytes(bundle, revision)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)
        bundles.append(bundle)
    output.mkdir(parents=True, exist_ok=True)
    (output / "web-assets.json").write_text(
        json.dumps({"schemaVersion": 1, "bundles": bundles}) + "\n", encoding="utf-8",
    )


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tag", help="New release tag, for example v1.2.3")
    parser.add_argument("--pinned-release", action="append", default=[],
                        help="Keep this published release editor available outside the rolling window")
    parser.add_argument("--build-script", type=Path, default=BUILD_SCRIPT)
    parser.add_argument("--published-web-assets", type=Path, help="Stage compatible editor bundles for older releases")
    parser.add_argument(
        "--releases-json",
        type=Path,
        help="Saved GitHub release catalogue, for repeatable testing",
    )
    parser.add_argument(
        "--legacy-only",
        action="store_true",
        help="Update published compatibility versions without assigning the current source bundle to the tag",
    )
    args = parser.parse_args(argv)
    try:
        releases = (
            json.loads(args.releases_json.read_text(encoding="utf-8"))
            if args.releases_json
            else release_catalog()
        )
        if not isinstance(releases, list):
            raise PrepareReleaseWebAssetsError("release catalogue is not a list")
        changed = prepare(
            args.build_script,
            args.tag,
            releases,
            set_current_version=not args.legacy_only,
            pinned=tuple(args.pinned_release),
        )
        if args.published_web_assets is not None:
            versions = supported_versions(args.tag, releases, tuple(args.pinned_release))
            older_versions = [
                version for version in versions
                if version != "dev" and (args.legacy_only or version != args.tag)
            ]
            stage_published_bundles(args.published_web_assets, older_versions)
    except (OSError, ValueError, subprocess.CalledProcessError, PrepareReleaseWebAssetsError) as exc:
        print(f"::error::{exc}")
        return 1
    if changed:
        print(f"Added {args.tag} to the web asset compatibility list. Run scripts/build.py next.")
    else:
        print(f"{args.tag} is already present in the web asset compatibility list.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
