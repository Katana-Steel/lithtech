#!/bin/bash
# Builds the native Linux version (Tron, DXVK) in the lithtech-tron-build image, to check that the
# web changes keep it compiling. The build tree lives in the Docker volume web-engine-linux-build.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
docker run --rm --name "web-engine-linux-$$" --platform linux/amd64 -v "$ROOT":/src -v web-engine-linux-build:/build \
  -w /src lithtech-tron-build bash -c '
    set -e
    [ -f /build/CMakeCache.txt ] || cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DBUILD_NOLF2=OFF -DBUILD_TRON=ON -DJSON_BuildTests=OFF >/dev/null
    ninja -C /build -k 0'
