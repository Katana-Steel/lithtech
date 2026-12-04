#!/usr/bin/env bash
# Usage: common/run.sh <spike-name> <command...>
# Runs a command in the pinned Playwright image. The page server runs inside the
# container on 127.0.0.1, so no port is published on the host.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
spikes="$(dirname "$here")"
name="$1"; shift
image=web-browser-spikes:1.65.1-2
docker image inspect "$image" >/dev/null 2>&1 || docker build -t "$image" "$here"
docker run --rm --init --name "web-browser-$name" \
  --shm-size=2g --cap-add=SYS_ADMIN \
  -v "$spikes:/spikes" \
  -v "web-browser-data:/data" \
  -w "/spikes/$name" \
  ${RUN_ENV:+-e "$RUN_ENV"} \
  "$image" "$@"
