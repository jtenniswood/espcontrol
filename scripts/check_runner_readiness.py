#!/usr/bin/env python3
"""Check the current trusted RUNNER contract, without Docker mutations.

Check runner01 storage and cleanup settings and runner02 work volume and
rootless Docker configuration. Physical host placement and post-job cleanup
are outside the scope of this check.
"""
import argparse
import json
import os
from pathlib import Path
import platform
import stat
import subprocess
import tempfile


RUNNER02_HOOK = Path("/opt/espcontrol-hooks/trusted-job.sh")
RUNNER02_WORK_ROOT = Path("/runner-work/work")


class ContractError(RuntimeError):
    """A failed check with a log-safe message supplied by this script."""


def require(condition, message):
    if not condition:
        raise ContractError(message)


def command(args):
    # Do not relay arbitrary command output/errors: jobs must not expose secrets.
    result = subprocess.run(args, capture_output=True, text=True, timeout=30, check=False)
    require(result.returncode == 0, "Required read-only command failed: " + args[0])
    return result.stdout.strip()


def is_socket(path):
    try:
        return stat.S_ISSOCK(Path(path).stat().st_mode)
    except OSError:
        return False


def filesystem(path):
    rows = json.loads(command(["findmnt", "--json", "--bytes", "--output",
                              "FSTYPE,SOURCE,SIZE,MAJ:MIN", "--target", str(path)]))["filesystems"]
    require(len(rows) == 1, "Expected one filesystem")
    fs = rows[0]
    require(fs["fstype"] == "ext4", "Workspace/temp must be disk-backed ext4")
    require(fs["source"].startswith("/dev/loop"), "Expected a dedicated loop filesystem")
    require(20_000_000_000 <= int(fs["size"]) <= 21_474_836_480,
            "Workspace/temp filesystem is outside the 20 GiB contract")
    return fs["maj:min"]


def verify(repository, runner):
    env = os.environ
    require(env.get("GITHUB_REPOSITORY") == repository, "Wrong repository")
    require(env.get("ACTUAL_RUNNER_NAME") == runner, "Wrong runner instance")
    require(env.get("ACTUAL_RUNNER_OS") == platform.system() == "Linux", "Expected Linux")
    require(env.get("ACTUAL_RUNNER_ARCH") == "X64" and platform.machine() == "x86_64", "Expected X64")
    # GitHub matches the registered instance label via runs-on. The runner01
    # environment contains the base labels from Compose, without GitHub aliases.
    project = repository.split("/")[1]
    runner02 = runner in {f"{project}-runner02-a", f"{project}-runner02-b"}
    required_labels = {project, "runner"}
    if runner02:
        required_labels.add(runner)
    configured_labels = set(env.get("RUNNER_LABELS", "").split(","))
    require(required_labels <= configured_labels, "Missing required runner labels")
    require("ACCESS_TOKEN" not in env, "Registration bootstrap token must be absent from jobs")
    work = Path(env["GITHUB_WORKSPACE"]).resolve(strict=True)
    checkout = Path(env.get("READINESS_CHECKOUT", work)).resolve(strict=True)
    require(checkout == work or work in checkout.parents, "Checkout must be inside the workspace")
    temp = Path(env["RUNNER_TEMP"]).resolve(strict=True)
    require(Path(command(["git", "-C", str(checkout), "rev-parse", "--show-toplevel"])).resolve() == checkout,
            "Checkout root mismatch")
    require(command(["git", "-C", str(checkout), "rev-parse", "HEAD"]) == env["GITHUB_SHA"],
            "Checkout revision mismatch")
    if runner02:
        hook = RUNNER02_HOOK
        require(env.get("ACTIONS_RUNNER_HOOK_JOB_STARTED") == str(hook), "Expected runner02 trusted job hook")
        require(hook.is_file() and os.access(hook, os.X_OK), "Trusted job hook must be executable")
        require(RUNNER02_WORK_ROOT in work.parents and RUNNER02_WORK_ROOT in temp.parents,
                "Workspace and temp must use the runner02 work volume")
        socket = "/runner-docker/docker.sock"
    else:
        for key, value in [("RUNNER_CLEANUP_WORKSPACE", "true"), ("RUNNER_CLEANUP_TMP", "true"),
                           ("RUNNER_CLEANUP_DOCKER", "false")]:
            require(env.get(key) == value, "Unexpected cleanup contract: " + key)
        hook = Path(env["ACTIONS_RUNNER_HOOK_JOB_COMPLETED"])
        require(hook.is_file() and os.access(hook, os.X_OK), "Cleanup hook must be executable")
        require(filesystem(work) == filesystem(temp), "Work and temp must share one capped device")
        socket = "/var/run/docker.sock"
    # Only write small uniquely named files, and remove only those same files.
    for directory in [work, temp]:
        with tempfile.NamedTemporaryFile(prefix=".runner-readiness-", dir=directory) as probe:
            probe.write(b"runner-readiness\n")
            probe.flush()
            probe.seek(0)
            require(probe.read() == b"runner-readiness\n", "Probe read-back failed")
    endpoint = f"unix://{socket}"
    require(env.get("DOCKER_HOST") == endpoint, "Unexpected Docker endpoint")
    require(is_socket(socket), "Expected Docker socket is unavailable")
    docker = ["docker", "--host", endpoint]
    require(bool(command(docker + ["version", "--format", "{{.Server.Version}}"])),
            "Docker server is unavailable")
    if runner02:
        security = json.loads(command(docker + ["info", "--format", "{{json .SecurityOptions}}"]))
        require("name=rootless" in (security or []), "Runner02 Docker daemon must be rootless")
        print("PASS: runner02 identity, checkout, work volume, trusted-job hook and rootless Docker")
    else:
        print("PASS: runner01 identity, checkout, bounded work/temp, cleanup configuration and Docker")
        print("The runner01 host Docker socket grants host-root access.")
    print("Bootstrap token absent. This check does not prove isolation or post-job cleanup.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repository", required=True)
    parser.add_argument("--runner", required=True)
    args = parser.parse_args()
    try:
        verify(args.repository, args.runner)
    except ContractError as error:
        raise SystemExit(f"FAIL: {error}") from None
    except (KeyError, ValueError, OSError, subprocess.TimeoutExpired):
        # Deliberately avoid arbitrary exception text or environment values.
        raise SystemExit("FAIL: runner readiness contract not satisfied; inspect the nonsecret checks") from None
