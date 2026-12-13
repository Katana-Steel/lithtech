#!/bin/bash
# Usage: ffmpeg-bink.sh [--wasm] <prefix> [<work dir>]
# Builds the Bink movie decoder of the engine from the FFmpeg source: libavformat, libavcodec and
# libavutil, with only the Bink demuxer and the Bink video and audio decoders.
# The result is LGPL 2.1 or later: no --enable-gpl, no --enable-nonfree, shared libraries only.
# The Dockerfile and cmake/macos-deps.cmake use this script.
# --wasm (in the emsdk image, web/scripts/container-build.sh): one Emscripten side module,
# <prefix>/lib/libffmpeg-bink.so, which the browser engine loads as a separate file.
set -euo pipefail

wasm=0
if [ "${1:-}" = --wasm ]; then
  wasm=1
  shift
fi

version=9.1
sha256=1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433
prefix=$1
work=${2:-$(mktemp -d)}

mkdir -p "$work"
cd "$work"
tarball=ffmpeg-$version.tar.xz
if [ ! -f "$tarball" ]; then
  curl -fsSL -o "$tarball.part" "https://ffmpeg.org/releases/$tarball"
  mv "$tarball.part" "$tarball"
fi
if command -v sha256sum >/dev/null; then
  echo "$sha256  $tarball" | sha256sum -c -
else
  echo "$sha256  $tarball" | shasum -a 256 -c -
fi
rm -rf "ffmpeg-$version"
tar xf "$tarball"
cd "ffmpeg-$version"

if [ $wasm = 1 ]; then
  emconfigure ./configure --prefix="$prefix" \
    --enable-cross-compile --target-os=none --arch=x86_32 --cc=emcc --cxx=em++ --ar=emar --ranlib=emranlib \
    --nm=llvm-nm --disable-asm --disable-inline-asm --disable-stripping --disable-pthreads \
    --enable-static --disable-shared --extra-cflags="-fPIC -O3" \
    --disable-everything --disable-autodetect \
    --disable-programs --disable-doc --disable-network --disable-debug \
    --disable-avdevice --disable-avfilter --disable-swscale --disable-swresample \
    --enable-demuxer=bink --enable-decoder=bink,binkaudio_rdft,binkaudio_dct
  emmake make -j"$(nproc)"
  emmake make install
  emcc -O3 -sSIDE_MODULE=1 -o "$prefix/lib/libffmpeg-bink.so" \
    -Wl,--whole-archive "$prefix/lib/libavformat.a" "$prefix/lib/libavcodec.a" "$prefix/lib/libavutil.a" -Wl,--no-whole-archive
  rm "$prefix"/lib/libav*.a
  rm -rf "$prefix/lib/pkgconfig"
  mkdir -p "$prefix/share/ffmpeg"
  cp COPYING.LGPLv2.1 "$prefix/share/ffmpeg/COPYING.LGPLv2.1"
  exit 0
fi

extra=()
case "$(uname -s)" in
  Darwin) extra+=(--install-name-dir=@rpath) ;;
esac
# x86 builds need nasm for the hand-written assembly. Bink at 640x480 does not need it.
case "$(uname -m)" in
  x86_64|i?86) extra+=(--disable-x86asm) ;;
esac

./configure --prefix="$prefix" \
  --enable-shared --disable-static \
  --disable-everything --disable-autodetect \
  --disable-programs --disable-doc --disable-network --disable-debug \
  --disable-avdevice --disable-avfilter --disable-swscale --disable-swresample \
  --enable-demuxer=bink --enable-decoder=bink,binkaudio_rdft,binkaudio_dct \
  "${extra[@]}"
make -j"$(getconf _NPROCESSORS_ONLN)"
make install
mkdir -p "$prefix/share/ffmpeg"
cp COPYING.LGPLv2.1 "$prefix/share/ffmpeg/COPYING.LGPLv2.1"
