#!/usr/bin/env bash
# Two 720-wide panels with a 60-pixel hinge. Single-root QEMU images.
set -euo pipefail
cd "$(dirname "$0")/../.."
export MARATHON_QEMU_WIDTH=1500 MARATHON_QEMU_HEIGHT=1440 MARATHON_QEMU_DUO=1
if [[ -z ${MARATHON_QEMU_DISPLAY:-} && -n ${DISPLAY:-}${WAYLAND_DISPLAY:-} ]]; then
    export MARATHON_QEMU_DISPLAY=gtk
fi
case ${1:---boot} in
    --boot) export FORCE_REBUILD=1 ;;
    --boot-only) ;;
    *) echo 'Usage: scripts/qemu/duo.sh [--boot|--boot-only]' >&2; exit 64 ;;
esac
echo 'Duo: F5 book, F6 tabletop, F7 crease, F8 single, F9/F10 narrower/wider hinge'
exec bash scripts/build-qemu-image.sh "${1:---boot}"
