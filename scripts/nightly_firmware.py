"""Gate scheduled builds and prepare their private GitHub prerelease drafts."""

import argparse
import json
import os
import subprocess
from pathlib import Path

from firmware_release import run_gh

PREFIX = "v0.0.0-nightly."


def release_catalog(repo):
    # Keep only scheduling metadata. Firmware asset lists can be very large.
    lines = run_gh([
        "api", "--paginate", f"repos/{repo}/releases?per_page=100",
        "--jq", ".[] | {tag_name, draft, prerelease, target_commitish} | @json",
    ])
    return [json.loads(line) for line in lines.splitlines() if line]


def already_released(releases, tags, sha):
    # target_commitish can be a moving branch. Only trust an exact commit
    # for our own nightlies, or a tag that Git resolved to this revision.
    return any(
        not release["draft"] and (
            release["tag_name"] in tags
            or (release["tag_name"].startswith(PREFIX) and release["target_commitish"] == sha)
        )
        for release in releases
    )


def prepare_draft(repo, tag, sha, releases):
    for release in releases:
        if release["tag_name"] == tag:
            if not (release["draft"] and release["prerelease"] and release["target_commitish"] == sha):
                raise ValueError(f"Refusing to reuse unrelated release {tag}")
            return
    run_gh([
        "release", "create", tag, "--repo", repo, "--draft", "--prerelease",
        "--target", sha, "--title", f"Nightly {sha[:8]}",
        "--notes", "Awaiting firmware verification.",
    ])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--draft", action="store_true")
    args = parser.parse_args()
    repo = os.environ["GITHUB_REPOSITORY"]
    sha = os.environ["GITHUB_SHA"]
    tag = PREFIX + os.environ["GITHUB_RUN_ID"]
    if os.environ["GITHUB_REF"] != "refs/heads/main":
        raise ValueError("Nightlies can only run on main")
    releases = release_catalog(repo)
    tags = subprocess.check_output(["git", "tag", "--points-at", sha], text=True).splitlines()
    if args.draft:
        # Recheck after the matrix build, including reruns of just the publish job.
        if already_released(releases, tags, sha):
            raise ValueError("This commit has already been released")
        if subprocess.check_output(["git", "tag", "--list", tag], text=True).strip():
            raise ValueError(f"Refusing to overwrite existing tag {tag}")
        prepare_draft(repo, tag, sha, releases)
        return

    head = run_gh(["api", f"repos/{repo}/commits/main", "--jq", ".sha"]).strip()
    build = head == sha and not already_released(releases, tags, sha)
    if not build:
        print("Skipping nightly because this revision is already released or superseded.")
    with Path(os.environ["GITHUB_OUTPUT"]).open("a", encoding="utf-8") as output:
        print(f"build={str(build).lower()}", file=output)


if __name__ == "__main__":
    main()
