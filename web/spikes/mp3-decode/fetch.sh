#!/bin/bash
# Downloads the pinned decoder sources into out/src and checks their hashes.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out/src && cd out/src
MPG123=mpg123-1.33.7.tar.bz2
MINIMP3_SHA=142823796ab8efa55e1bf11406028f3be77ecceb
[ -f $MPG123 ] || curl -sSLO https://www.mpg123.de/download/$MPG123
[ -f minimp3.h ] || curl -sSL -o minimp3.h https://raw.githubusercontent.com/lieff/minimp3/$MINIMP3_SHA/minimp3.h
shasum -a 256 -c - <<SUMS
31d0e35a4ca567ec9b5ebda6c3062bb4435d6d3eacd6ef0d95cadd7854dc03ee  $MPG123
f9592be69e8b94044e9da6f45f993c9708000abae38cf6f44b70c699de55b509  minimp3.h
SUMS
