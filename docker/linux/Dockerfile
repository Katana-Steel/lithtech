FROM debian:trixie

ARG DXVK_NATIVE_TAG=native-1.9.2b
# Node.js for the tools (tools/test, web/run): the release of docker/appimage, 2026-11-10.
ARG NODE_VERSION=24.22.3
ARG NODE_SHA256_X64=4f2b175a6d53a5c617a80dba2676238a0688cef28c6da4eba35c7d844e66fcfb
ARG NODE_SHA256_ARM64=6e51a2ada00f0011cc266f65d98922b403d7ad88f809ca2aa615a5fe1ce6e86c

RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build meson pkg-config git ca-certificates python3 ccache curl xz-utils \
      glslang-tools libvulkan-dev mesa-vulkan-drivers vulkan-tools \
      libsdl2-dev libsdl2-image-dev libsdl2-mixer-dev libopenal-dev libmpg123-dev libfreetype-dev \
      xvfb xauth x11-utils imagemagick gdb xdotool ffmpeg \
    && rm -rf /var/lib/apt/lists/*

# novnc also installs the Debian nodejs. /usr/local/bin comes first in PATH, so node is this release.
RUN case "$(uname -m)" in \
      x86_64) arch=x64; sum=$NODE_SHA256_X64 ;; \
      aarch64) arch=arm64; sum=$NODE_SHA256_ARM64 ;; \
    esac \
    && curl -fsSL -o /tmp/node.tar.xz "https://nodejs.org/dist/v$NODE_VERSION/node-v$NODE_VERSION-linux-$arch.tar.xz" \
    && echo "$sum  /tmp/node.tar.xz" | sha256sum -c - \
    && tar -xJf /tmp/node.tar.xz -C /usr/local --strip-components=1 --exclude='*/include' --exclude='*/share' \
    && rm /tmp/node.tar.xz \
    && node --version

COPY dxvk-native-*.patch /tmp/

RUN git clone --depth 1 --branch ${DXVK_NATIVE_TAG} https://github.com/Joshua-Ashton/dxvk-native /tmp/dxvk-native \
    && cd /tmp/dxvk-native \
    && git apply /tmp/dxvk-native-*.patch \
    && CXXFLAGS="-include cstdint" meson setup --buildtype release --prefix /usr/local -Dbuild_id=false build \
    && ninja -C build install \
    && mkdir -p /usr/local/include/dxvk-native \
    && cp -r include/* /usr/local/include/dxvk-native/ \
    && rm -rf /tmp/dxvk-native /tmp/dxvk-native-*.patch \
    && ldconfig

# dxvk-native 1.9.2b installs no pkg-config file. The engine CMake needs one.
RUN mkdir -p /usr/local/lib/pkgconfig && printf '%s\n' \
      'prefix=/usr/local' \
      'includedir=${prefix}/include/dxvk-native' \
      "libdir=\${prefix}/lib/$(gcc -print-multiarch)" \
      'Name: dxvk-d3d9' \
      'Description: DXVK native Direct3D 9' \
      'Version: 1.9.2' \
      'Cflags: -I${includedir}/native/directx -I${includedir}/native/windows -I${includedir}/native/wsi -I${includedir}/native' \
      'Libs: -L${libdir} -ldxvk_d3d9' \
      > /usr/local/lib/pkgconfig/dxvk-d3d9.pc

ENV PKG_CONFIG_PATH=/usr/local/lib/pkgconfig:/usr/local/lib/x86_64-linux-gnu/pkgconfig:/usr/local/lib/aarch64-linux-gnu/pkgconfig:/usr/local/share/pkgconfig:/usr/share/pkgconfig

# Remote play from a browser: x11vnc shares the Xvfb display, noVNC serves it over HTTP.
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      x11vnc novnc websockify \
    && rm -rf /var/lib/apt/lists/*

# Remote play sound: the game plays into a PulseAudio null sink, and ffmpeg streams its monitor over HTTP.
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      pulseaudio pulseaudio-utils \
    && rm -rf /var/lib/apt/lists/*

# Startup movies: FFmpeg with the Bink decoders only (LGPL, shared libraries) in /opt/ffmpeg-bink.
COPY ffmpeg-bink.sh /tmp/
RUN /tmp/ffmpeg-bink.sh /opt/ffmpeg-bink /tmp/ffmpeg-bink-build \
    && rm -rf /tmp/ffmpeg-bink-build /tmp/ffmpeg-bink.sh
