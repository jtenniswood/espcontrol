#!/usr/bin/env bash
set -euo pipefail

case "${1:-}" in
  --self-test)
    temp=$(mktemp -d)
    trap 'rm -rf "$temp"' EXIT
    export HOME="$temp/home"
    unset npm_config_cache NPM_CONFIG_CACHE
    cache="$HOME/.cache/espcontrol-actions/npm"
    mkdir -p "$cache/_cacache/content-v2" "$temp/shared"
    dd if=/dev/zero of="$cache/_cacache/content-v2/old" bs=1024 count=2048 2>/dev/null
    touch -t 202401010000 "$cache/_cacache/content-v2/old"
    touch "$cache/_cacache/content-v2/fresh" "$temp/shared/keep"
    ln -s "$temp/shared" "$cache/_cacache/content-v2/linked"
    ESPCONTROL_NPM_CACHE_MAX_MB=1 bash "$0"
    test ! -e "$cache/_cacache/content-v2/old"
    test -f "$cache/_cacache/content-v2/fresh"
    test -f "$temp/shared/keep"

    # An externally managed cache is left to its owner.
    touch -t 202401010000 "$cache/_cacache/content-v2/fresh"
    npm_config_cache="$temp/shared" ESPCONTROL_NPM_CACHE_MAX_MB=0 bash "$0"
    test -f "$cache/_cacache/content-v2/fresh"
    test -f "$temp/shared/keep"

    # A symlink in the private cache path must never redirect pruning.
    mv "$cache" "$temp/former-cache"
    ln -s "$temp/shared" "$cache"
    ESPCONTROL_NPM_CACHE_MAX_MB=0 bash "$0"
    test -f "$temp/shared/keep"
    echo "Cache pruning self-tests passed."
    exit
    ;;
  --npm-ci|'') ;;
  *)
    echo "Usage: $0 [--npm-ci|--self-test]" >&2
    exit 2
    ;;
esac

install=${1:-}
# Use the runner's shared cache directly and leave its retention to the host.
if [ -n "${npm_config_cache:-${NPM_CONFIG_CACHE:-}}" ]; then
  if [ "$install" = --npm-ci ]; then
    npm ci --prefer-offline --cache "${npm_config_cache:-${NPM_CONFIG_CACHE}}"
  fi
  exit 0
fi

cache="$HOME/.cache/espcontrol-actions/npm"
# A mounted .cache is fine. Only traverse the dedicated EspControl subtree.
if [ -L "${cache%/*}" ] || [ -L "$cache" ]; then
  echo "Skipping pruning of the redirected EspControl npm cache."
  if [ "$install" = --npm-ci ]; then
    npm ci --prefer-offline --cache "$cache"
  fi
  exit 0
fi
mkdir -p "$cache"

# Keep fallback npm clients and maintenance mutually exclusive. Use Python's
# flock so the same code also runs in local macOS tests.
python3 - "$cache" "${ESPCONTROL_NPM_CACHE_MAX_MB:-512}" "$install" <<'PY'
import fcntl
import os
from pathlib import Path
import stat
import subprocess
import sys
import time

cache = Path(sys.argv[1])
limit = int(sys.argv[2]) * 1024 * 1024
install = sys.argv[3] == "--npm-ci"

# Lock the directory itself, so pruning can never remove the lock file.
fd = os.open(cache, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
fcntl.flock(fd, fcntl.LOCK_EX)
if install:
    subprocess.run(["npm", "ci", "--prefer-offline", "--cache", str(cache)], check=True)

cutoff = time.time() - 86400
total = 0
candidates = []
for directory, _, names in os.walk(cache):
    for name in names:
        path = Path(directory, name)
        try:
            info = path.lstat()
        except FileNotFoundError:
            continue
        if not stat.S_ISREG(info.st_mode):
            continue
        total += info.st_size
        if info.st_mtime < cutoff:
            candidates.append((info.st_mtime, path, info))

for _, path, previous in sorted(candidates):
    if total <= limit:
        break
    try:
        current = path.lstat()
        if (current.st_ino, current.st_dev, current.st_mtime_ns) == (
            previous.st_ino, previous.st_dev, previous.st_mtime_ns
        ):
            path.unlink()
            total -= previous.st_size
    except FileNotFoundError:
        continue

print(f"EspControl npm cache: {total // 1024} KiB after pruning entries older than one day.")
PY
