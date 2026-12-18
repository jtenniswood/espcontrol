#!/usr/bin/env python3
"""Package a verified published release for one firmware channel."""

from __future__ import annotations

import argparse
import json
import re
from pathlib import Path
from shutil import copyfile
from tempfile import TemporaryDirectory

from firmware_release import (
    FirmwareReleaseError,
    RELEASE_MANIFEST_FILENAME,
    load_manifest,
    release_asset_hashes,
    require_source_revision,
    run_gh,
    verify_files,
)

CHANNELS = ("stable", "latest", "nightly")
TAG = re.compile(r"v[0-9]+\.[0-9]+\.[0-9]+(?:-[0-9A-Za-z]+(?:[.-][0-9A-Za-z]+)*)?")
SLUG = re.compile(r"[a-z0-9]+(?:-[a-z0-9]+)*")


def write_json(path: Path, data: dict) -> None:
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def stage_release(
    source: Path, output: Path, channel: str, tag: str, revision: str, release_date: str | None = None,
) -> list[str]:
    release_manifest = source / RELEASE_MANIFEST_FILENAME
    release = load_manifest(release_manifest)
    if (
        release.get("schemaVersion") != 1
        or release.get("releaseVersion") != tag
        or release.get("sourceRevision") != require_source_revision(revision)
    ):
        raise FirmwareReleaseError(f"{tag} release manifest does not match the selected tag and commit")

    slugs = release.get("webBundle", {}).get("deviceProfiles")
    if (
        not isinstance(slugs, list)
        or not slugs
        or any(not isinstance(slug, str) or not SLUG.fullmatch(slug) for slug in slugs)
        or len(set(slugs)) != len(slugs)
    ):
        raise FirmwareReleaseError(f"{tag} release manifest has an invalid device inventory")

    hashes = release.get("firmwareAssets", {})
    actual = release_asset_hashes(source, slugs)
    for filename, digest in actual.items():
        if hashes.get(filename) != digest:
            raise FirmwareReleaseError(f"{tag} checksum does not match for {filename}")

    manifests = {}
    for slug in slugs:
        manifest_path = source / f"{slug}.manifest.json"
        verify_files(slug, tag, manifest_path, source / f"{slug}.factory.bin", source / f"{slug}.ota.bin")
        manifest = load_manifest(manifest_path)
        if len(manifest["builds"]) != 1 or len(manifest["builds"][0]["parts"]) != 1:
            raise FirmwareReleaseError(f"{slug} must have one combined factory image")
        manifests[slug] = manifest

    output.mkdir(parents=True)
    for slug, manifest in manifests.items():
        directory = output / "firmware" / slug / channel
        assets = Path("versions") / tag
        (directory / assets).mkdir(parents=True)
        factory_name, ota_name = f"{slug}.factory.bin", f"{slug}.ota.bin"
        for name in (factory_name, ota_name):
            copyfile(source / name, directory / assets / name)
        build = manifest["builds"][0]
        build["parts"][0]["path"] = (assets / factory_name).as_posix()
        ota = build["ota"]
        ota["path"] = (assets / ota_name).as_posix()
        version_entry = {"version": tag, "release_url": ota["release_url"], "ota": ota}
        if channel == "nightly" and release_date:
            manifest["release_date"] = release_date
            version_entry["release_date"] = release_date
        write_json(directory / "manifest.json", manifest)
        del build["parts"]
        write_json(directory / "native.json", manifest)
        write_json(directory / "versions.json", {"device": slug, "versions": [version_entry]})
    copyfile(release_manifest, output / RELEASE_MANIFEST_FILENAME)
    return slugs


def prepare_channel(repo: str, channel: str, tag: str, output: Path) -> list[str]:
    if not TAG.fullmatch(tag):
        raise FirmwareReleaseError("Select a full release tag, such as v2.16.0 or v2.18.0-beta.1")
    release = json.loads(run_gh([
        "release", "view", tag, "--repo", repo, "--json", "tagName,isDraft,isPrerelease,publishedAt",
    ]))
    if release.get("tagName") != tag or release.get("isDraft") is not False:
        raise FirmwareReleaseError(f"{tag} must be a published release")
    nightly = tag.startswith("v0.0.0-nightly.")
    if nightly != (channel == "nightly") or (nightly and release.get("isPrerelease") is not True):
        raise FirmwareReleaseError("Nightly prereleases must use the dedicated nightly channel")
    if channel == "stable" and (release.get("isPrerelease") is not False or "-" in tag):
        raise FirmwareReleaseError("Stable requires a published full release")

    revision = run_gh(["api", f"repos/{repo}/commits/{tag}", "--jq", ".sha"])
    with TemporaryDirectory(prefix="espcontrol-firmware-channel-") as directory:
        run_gh([
            "release", "download", tag, "--repo", repo, "--dir", directory,
            "--pattern", RELEASE_MANIFEST_FILENAME, "--pattern", "*.manifest.json",
            "--pattern", "*.factory.bin", "--pattern", "*.ota.bin",
        ])
        published_at = release.get("publishedAt")
        release_date = published_at.split("T", 1)[0] if published_at and nightly else None
        return stage_release(Path(directory), output, channel, tag, revision, release_date)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", required=True)
    parser.add_argument("--channel", required=True, choices=CHANNELS)
    parser.add_argument("--tag", required=True)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    try:
        slugs = prepare_channel(args.repo, args.channel, args.tag, args.output)
    except (FirmwareReleaseError, OSError, ValueError) as error:
        parser.exit(1, f"Firmware channel staging failed: {error}\n")
    print(f"Staged {args.tag} for {args.channel} on {len(slugs)} models in {args.output}")


if __name__ == "__main__":
    main()
