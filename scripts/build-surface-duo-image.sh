#!/usr/bin/env bash
# Build Marathon for the first Surface Duo, to run from memory
# (devices/microsoft/epsilon/README.md).
#
# Output, in $DUO_IMAGE_OUT (default $MARATHON_BUILD_DIR/surface-duo):
#   boot.img         what the phone's bootloader starts with fastboot boot
#   root.squashfs    Marathon, which boot.img takes over USB
#   SHA256SUMS
# scripts/duo/run-ramboot.sh boots them. There is no flash image and nothing
# here writes to a phone.
#
# Arguments go to scripts/build-image.sh.
#
# Env:
#   MARATHON_BUILD_DIR   as for scripts/build-image.sh
#   SSH_KEY, PODMAN      as for scripts/duo/build-ramboot.sh
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${MARATHON_BUILD_DIR:-$HOME/.cache/marathon-build}"
DEST="${DUO_IMAGE_OUT:-$BUILD_DIR/surface-duo}"

bash "$SCRIPT_DIR/build-image.sh" microsoft-epsilon "$@"
case " $* " in *" --packages-only "*) exit 0 ;; esac

VERSION="$(cat "$BUILD_DIR/duranium/mkosi.version")"
IMAGE="$BUILD_DIR/duranium/mkosi.output/microsoft-epsilon_marathon_edge/microsoft-epsilon_marathon_edge_$VERSION"
set -- "$IMAGE".root-*.raw
[ $# -eq 1 ] && [ -f "$1" ] || { echo "error: the build left no root image at $IMAGE.root-*.raw" >&2; exit 1; }
# Mounting the root needs root.
if [ "$(id -u)" = 0 ]; then as_root=; else as_root="sudo --preserve-env=SSH_KEY,PODMAN,RAMBOOT_CMDLINE"; fi
$as_root bash "$SCRIPT_DIR/duo/build-ramboot.sh" "$1" "$DEST"
# The disk image only wraps the same partition in a GPT.
rm -f "$IMAGE.raw"
