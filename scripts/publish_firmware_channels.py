#!/usr/bin/env python3
"""Stage the explicitly selected Stable, Latest, and migration releases for Pages."""

from __future__ import annotations

import argparse
import json
import re
from pathlib import Path
from shutil import copyfile
from tempfile import TemporaryDirectory
from urllib.parse import urljoin

from firmware_release import (
    FirmwareReleaseError,
    fetch_url,
    md5sum,
    run_gh,
    sha256sum,
)

TAG = re.compile(r"v\d+\.\d+\.\d+")
PREVIEW_TAG = re.compile(r"v\d+\.\d+\.\d+-beta\.\d+")


def write_json(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def read_json(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def fetch_release(repo: str, tag: str, branch: str, prerelease: bool, output: Path) -> dict:
    pattern = PREVIEW_TAG if prerelease else TAG
    if not pattern.fullmatch(tag):
        raise FirmwareReleaseError(f"{tag} is invalid for {branch}")
    if branch == "migration" and tuple(map(int, tag[1:].split("."))) < (2, 17, 2):
        raise FirmwareReleaseError("Legacy firmware requires the v2.17.2 migration build or a newer bridge")
    release = json.loads(run_gh([
        "release", "view", tag, "--repo", repo, "--json", "tagName,isDraft,isPrerelease",
    ]))
    if (release.get("tagName") != tag or release.get("isDraft") is not False or
            release.get("isPrerelease") is not prerelease):
        raise FirmwareReleaseError(f"{tag} must be published with prerelease={prerelease}")
    if branch != "migration":
        status = run_gh(["api", f"repos/{repo}/compare/{tag}...{branch}", "--jq", ".status"]).strip()
        if status not in {"identical", "ahead"}:
            raise FirmwareReleaseError(f"{tag} is not on the {branch} branch")
    source = run_gh(["api", f"repos/{repo}/commits/{tag}", "--jq", ".sha"]).strip()
    run_gh([
        "release", "download", tag, "--repo", repo, "--dir", str(output),
        "--pattern", "*.manifest.json", "--pattern", "*.ota.bin",
        "--pattern", "*.factory.bin", "--pattern", "release-manifest.json",
    ])
    contract = read_json(output / "release-manifest.json")
    if (contract.get("schemaVersion") != 1 or contract.get("releaseVersion") != tag or
            contract.get("sourceRevision") != source or
            contract.get("releaseContract", {}).get("firmwareReleaseChannelSchemaVersion") != 1):
        raise FirmwareReleaseError(f"{tag} failed release provenance verification")
    return contract["firmwareAssets"]


def stage_device(source: Path, destination: Path, slug: str, tag: str, hashes: dict) -> dict:
    ota_name = f"{slug}.ota.bin"
    manifest_name = f"{slug}.manifest.json"
    factory_name = f"{slug}.factory.bin"
    for filename in (manifest_name, ota_name, factory_name):
        path = source / filename
        if not path.is_file() or sha256sum(path) != hashes.get(filename):
            raise FirmwareReleaseError(f"{tag} has a missing or invalid {filename}")
    manifest = read_json(source / manifest_name)
    if manifest.get("version") != tag or len(manifest.get("builds", [])) != 1:
        raise FirmwareReleaseError(f"{tag} has an invalid manifest for {slug}")
    build = manifest["builds"][0]
    ota = build["ota"]
    if ota.get("path") != ota_name or ota.get("md5") != md5sum(source / ota_name):
        raise FirmwareReleaseError(f"{tag} has an invalid OTA reference for {slug}")
    if not build.get("parts") or any(part["path"] != factory_name for part in build["parts"]):
        raise FirmwareReleaseError(f"{tag} has an invalid factory reference for {slug}")

    assets = Path("versions") / tag
    (destination / assets).mkdir(parents=True, exist_ok=True)
    copyfile(source / factory_name, destination / assets / factory_name)
    copyfile(source / ota_name, destination / assets / ota_name)
    ota["path"] = (assets / ota_name).as_posix()
    for part in build["parts"]:
        part["path"] = (assets / factory_name).as_posix()
    write_json(destination / "manifest.json", manifest)
    del build["parts"]
    write_json(destination / "native.json", manifest)
    entry = {"version": tag, "release_url": ota.get("release_url", ""), "ota": ota}
    write_json(destination / "versions.json", {"device": slug, "versions": [entry]})
    return manifest


def stage(repo: str, root: Path, slugs: list[str], required_stable: list[str],
          stable: str, latest: str, migration: str) -> None:
    tags = {"stable": stable, "latest": latest, "migration": migration}
    if not any(tags.values()):
        # The site already uses the Stable installer URL while the first two
        # builds are under test. Continue offering the existing factory build.
        for slug in slugs:
            existing = root / slug / "manifest.json"
            if not existing.is_file():
                continue
            manifest = read_json(existing)
            for build in manifest["builds"]:
                for part in build.get("parts", []):
                    part["path"] = "../" + part["path"]
                if build.get("ota"):
                    build["ota"]["path"] = "../" + build["ota"]["path"]
            write_json(root / slug / "stable" / "manifest.json", manifest)
        return
    if not all(tags.values()) or len(set(tags.values())) != len(tags):
        raise FirmwareReleaseError("Set three distinct Stable, Latest and migration tags to activate channels")

    with TemporaryDirectory(prefix="espcontrol-channel-releases-") as scratch:
        expected = {}
        for channel, tag in tags.items():
            source = Path(scratch) / channel
            source.mkdir()
            hashes = fetch_release(repo, tag, channel, channel == "latest", source)
            available = []
            for slug in slugs:
                if f"{slug}.manifest.json" not in hashes:
                    if channel == "stable" and slug in required_stable:
                        raise FirmwareReleaseError(f"Stable build {tag} is missing {slug}")
                    if channel == "migration" and (root / slug / "native.json").is_file():
                        raise FirmwareReleaseError(f"Migration build {tag} is missing {slug}")
                    continue
                output = root / slug / channel
                manifest = stage_device(source, output, slug, tag, hashes)
                available.append(slug)
                if channel == "migration":
                    # Both URLs must point to the bridge. Older setup pages use
                    # the first index entry as the candidate for browser OTA.
                    ota = manifest["builds"][0]["ota"]
                    ota["path"] = "migration/" + ota["path"]
                    write_json(output.parent / "native.json", manifest)
                    entry = read_json(output / "versions.json")
                    entry["versions"][0]["ota"] = ota
                    write_json(output.parent / "native-versions.json", entry)
            if not available:
                raise FirmwareReleaseError(f"{tag} contains no firmware for supported devices")
            expected[channel] = {"tag": tag, "devices": available}
    write_json(root / "channels.json", expected)


def verify_public(base: str, expected: dict) -> None:
    from check_public_firmware import assert_url_non_empty

    for channel, config in expected.items():
        for slug in config["devices"]:
            root = f"{base.rstrip('/')}/firmware/{slug}/"
            manifest_url = urljoin(root, f"{channel}/native.json")
            manifest = json.loads(fetch_url(manifest_url))
            index = json.loads(fetch_url(urljoin(root, f"{channel}/versions.json")))
            if manifest.get("version") != config["tag"] or index["versions"][0]["version"] != config["tag"]:
                raise FirmwareReleaseError(f"{manifest_url} does not serve {config['tag']}")
            ota = manifest["builds"][0]["ota"]
            if index["versions"][0]["ota"] != ota:
                raise FirmwareReleaseError(f"{manifest_url} is inconsistent with its index")
            assert_url_non_empty(urljoin(manifest_url, ota["path"]))
            if channel == "migration":
                legacy = json.loads(fetch_url(urljoin(root, "native.json")))
                legacy_index = json.loads(fetch_url(urljoin(root, "native-versions.json")))
                legacy_ota = legacy["builds"][0]["ota"]
                if (legacy["version"] != config["tag"] or legacy_index["versions"][0]["version"] != config["tag"] or
                        legacy_index["versions"][0]["ota"] != legacy_ota or
                        urljoin(root, legacy_ota["path"]) != urljoin(manifest_url, ota["path"])):
                    raise FirmwareReleaseError(f"{root} does not serve the migration release to older firmware")
            elif channel == "stable":
                factory = json.loads(fetch_url(urljoin(root, "stable/manifest.json")))
                if factory["version"] != config["tag"] or not factory["builds"][0].get("parts"):
                    raise FirmwareReleaseError(f"{root} does not expose the Stable factory installer")
                for part in factory["builds"][0]["parts"]:
                    assert_url_non_empty(urljoin(root + "stable/manifest.json", part["path"]))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--directory", type=Path, required=True)
    parser.add_argument("--verify-url")
    parser.add_argument("--repo")
    parser.add_argument("--stable", default="")
    parser.add_argument("--latest", default="")
    parser.add_argument("--migration", default="")
    parser.add_argument("--slugs", nargs="+")
    parser.add_argument("--required-stable", nargs="*", default=[])
    args = parser.parse_args()
    try:
        if args.verify_url:
            from check_public_firmware import PublicFirmwareError

            channels = args.directory / "channels.json"
            if channels.exists():
                try:
                    verify_public(args.verify_url, read_json(channels))
                except PublicFirmwareError as error:
                    raise FirmwareReleaseError(str(error)) from error
        else:
            stage(args.repo, args.directory, args.slugs, args.required_stable,
                  args.stable, args.latest, args.migration)
    except (FirmwareReleaseError, OSError, ValueError, KeyError) as error:
        parser.exit(1, f"Firmware channels: {error}\n")


if __name__ == "__main__":
    main()
