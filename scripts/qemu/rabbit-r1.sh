#!/usr/bin/env bash
# Shell preview only. Never write a QEMU image to an R1.
set -euo pipefail
cd "$(dirname "$0")/../.."
export MARATHON_QEMU_R1=1
export MARATHON_QEMU_WIDTH=480 MARATHON_QEMU_HEIGHT=640
case ${1:-} in
    --portrait) shift ;;
    --landscape) export MARATHON_QEMU_WIDTH=640 MARATHON_QEMU_HEIGHT=480; shift ;;
esac
unset MARATHON_QEMU_DUO
if [[ -z ${MARATHON_QEMU_DISPLAY:-} && -n ${DISPLAY:-}${WAYLAND_DISPLAY:-} ]]; then
    export MARATHON_QEMU_DISPLAY=gtk
fi
case ${1:---boot} in
    --boot) export FORCE_REBUILD=1 ;;
    --boot-only) ;;
    *) echo 'Usage: scripts/qemu/rabbit-r1.sh [--portrait|--landscape] [--boot|--boot-only]' >&2; exit 64 ;;
esac
exec bash scripts/build-qemu-image.sh "${1:---boot}"
