#!/usr/bin/env bash
set -euo pipefail

scripts=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
if [ "${1:-}" = --self-test ]; then
  bash "$scripts/prune_actions_cache.sh" --self-test
  exit
fi

df -h "${GITHUB_WORKSPACE:-$PWD}" "$HOME"
bash "$scripts/prune_actions_cache.sh"

read -r -a docker_command <<< "${DOCKER:-docker}"
if "${docker_command[@]}" info >/dev/null 2>&1; then
  # Coordinate with image pulls and other cleanup jobs. Keep tagged toolchain
  # images, shared volumes, and running or stopped containers intact.
  lock_file=${ESPCONTROL_DOCKER_LOCK_FILE:-/tmp/espcontrol-esphome-image.lock}
  flock "$lock_file" "${docker_command[@]}" image prune -f --filter until=168h
  "${docker_command[@]}" system df
fi
df -h "${GITHUB_WORKSPACE:-$PWD}" "$HOME"
