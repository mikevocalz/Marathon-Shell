#!/usr/bin/env bash
# run-probe-qemu.sh PROBE
# Boots QNX 8 under QEMU (aarch64 "virt") with the QNX build of tools/qnx-probe
# and runs it once. Not run in CI: CI has no SDP. See
# docs/qnx/media-core-build.md.
#
#   PROBE           mcg-qnx-probe built by scripts/qnx/build-media-core.sh
#
# Inputs (environment):
#   QX_CONTAINER    Linux x86_64 container with the SDP at /work/qnx800 and a
#                   licence in /root/.qnx/license (the one qx uses); runs mkifs
#   QEMU_CONTAINER  container with qemu-system-aarch64 and timeout, e.g.
#                   alpine with `apk add qemu-system-aarch64`
#   QEMU_TIMEOUT    seconds before QEMU is killed (default 600)
#   LOG             console log written here (default probe-qemu.log in the
#                   current directory)
#
# Files go into the containers through docker exec and tar, as with qx, so
# neither container needs a bind mount. Works with bsdtar (macOS) or GNU tar
# on the host. Exits 0 only if QEMU exits 0 (the image shut down before the
# timeout) and the console shows MCG_QNX_PROBE_OK and MCG_QNX_PROBE_EXIT 0.
set -euo pipefail

probe=${1:?usage: $0 PROBE}
[[ -f $probe ]] || { echo "no such file: $probe" >&2; exit 2; }
sdp=${QX_CONTAINER:?set QX_CONTAINER to the SDP container}
qemu=${QEMU_CONTAINER:?set QEMU_CONTAINER to a container with qemu-system-aarch64}
timeout_s=${QEMU_TIMEOUT:-600}
log=${LOG:-$PWD/probe-qemu.log}
here=$(cd "$(dirname "$0")" && pwd)

stage=$(mktemp -d)
work=/tmp/mcg-qnx-probe-qemu.$$
cleanup() {
    rm -rf "$stage"
    docker exec "$sdp" rm -rf "$work" || true
    docker exec "$qemu" rm -rf "$work" || true
}
trap cleanup EXIT

cp "$probe" "$stage/mcg-qnx-probe"
cp "$here/run-probe.sh" "$here/probe-qemu.build" "$stage/"

# 1. Image, built by the SDP's mkifs.
# bsdtar on macOS would add xattr and AppleDouble entries; GNU tar adds
# neither and rejects --no-mac-metadata.
tar_flags=()
if tar --version 2>/dev/null | grep -q bsdtar; then
    tar_flags=(--no-xattrs --no-mac-metadata)
fi
COPYFILE_DISABLE=1 tar ${tar_flags[@]+"${tar_flags[@]}"} -C "$stage" -cf - . |
    docker exec -i "$sdp" bash -c "mkdir -p $work && tar --warning=no-unknown-keyword -C $work -xf - &&
        source /work/qnx800/qnxsdp-env.sh >/dev/null && cd $work && mkifs probe-qemu.build probe.ifs"

# 2. Boot it. -no-reboot turns the shutdown at the end of run-probe.sh into a
# QEMU exit. The machine and CPU match the SDP's QEMU target for aarch64 v8.
docker exec "$sdp" cat "$work/probe.ifs" |
    docker exec -i "$qemu" sh -c "mkdir -p $work && cat > $work/probe.ifs"
qemu_version=$(docker exec "$qemu" qemu-system-aarch64 --version)
echo "${qemu_version%%$'\n'*}"
set +e
docker exec "$qemu" timeout "$timeout_s" qemu-system-aarch64 \
    -machine virt -cpu cortex-a57 -smp 2 -m 1G \
    -nographic -no-reboot -serial mon:stdio \
    -kernel "$work/probe.ifs" </dev/null | tr -d '\r' >"$log"
qemu_rc=${PIPESTATUS[0]}
set -e

cat "$log"
echo "qemu exit: $qemu_rc, console log: $log"
((qemu_rc == 0)) && grep -q '^MCG_QNX_PROBE_OK ' "$log" && grep -q '^MCG_QNX_PROBE_EXIT 0$' "$log"
