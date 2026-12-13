# Sourced by the tron-*.sh scripts. It picks the build of one CPU architecture.
# TRON_ARCH=arm64|amd64 overrides the default, which is the CPU of this machine.
# TRON_IMAGE overrides the Docker image.
case "${TRON_ARCH:-$(uname -m)}" in
  arm64|aarch64)
    tron_arch=arm64
    tron_build=build-tron-arm64
    tron_image=${TRON_IMAGE:-lithtech-tron-build:arm64}
    ;;
  amd64|x86_64)
    tron_arch=amd64
    tron_build=build-tron
    tron_image=${TRON_IMAGE:-lithtech-tron-build}
    ;;
  *)
    echo "TRON_ARCH must be arm64 or amd64, not ${TRON_ARCH:-$(uname -m)}" >&2
    exit 1
    ;;
esac
