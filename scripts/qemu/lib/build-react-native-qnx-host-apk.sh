#!/usr/bin/env bash
# Build packaging/packages/react-native-qnx-host into mkosi.packages/.
#
# The host links Qt, so it is built in the Alpine release whose Qt the image
# ships (ALPINE_IMAGE, default alpine:3.25, the release ci.yml builds the
# shell in). CONTAINER_ENGINE picks podman (default) or docker; CI uses docker.
# MKOSI_PKG_DIR overrides where the apk lands.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DURANIUM_DIR="${DURANIUM_DIR:-${HOME}/.cache/marathon-build/duranium}"
MARATHON_IMAGE_DIR="${MARATHON_IMAGE_DIR:-$(cd "$SCRIPT_DIR/../../.." && pwd)/packaging}"
APORT_DIR="$MARATHON_IMAGE_DIR/packages/react-native-qnx-host"
MKOSI_PKG_DIR="${MKOSI_PKG_DIR:-$DURANIUM_DIR/mkosi.packages}"
ENGINE="${CONTAINER_ENGINE:-podman}"
IMAGE="${ALPINE_IMAGE:-docker.io/library/alpine:3.25}"

[ -f "$APORT_DIR/APKBUILD" ] || { echo "error: no aport at $APORT_DIR" >&2; exit 1; }
mkdir -p "$MKOSI_PKG_DIR"
echo "+-- building react-native-qnx-host in $IMAGE --+"

# Hermes, folly and the React Native graph outgrow a tmpfs; MARATHON_APK_WORK_DIR
# puts the build on a disk.
WORK_MOUNT_ARGS=()
if [ -n "${MARATHON_APK_WORK_DIR:-}" ]; then
    mkdir -p "$MARATHON_APK_WORK_DIR"
    WORK_MOUNT_ARGS=(-v "$MARATHON_APK_WORK_DIR:/work:z")
fi
JOB_ENV_ARGS=()
if [ -n "${CMAKE_BUILD_PARALLEL_LEVEL:-}" ]; then
    JOB_ENV_ARGS=(-e "CMAKE_BUILD_PARALLEL_LEVEL=$CMAKE_BUILD_PARALLEL_LEVEL")
fi

"$ENGINE" run --rm -i \
    "${WORK_MOUNT_ARGS[@]}" \
    "${JOB_ENV_ARGS[@]}" \
    -v "$APORT_DIR:/aport-src:z,ro" \
    -v "$MKOSI_PKG_DIR:/out:z" \
    "$IMAGE" sh -s <<'CSCRIPT'
set -eu
apk add --no-cache --quiet abuild build-base
mkdir -p /root/.abuild
abuild-keygen -a -n -q
KEY_PRIV=$(ls /root/.abuild/*.rsa | head -1)
cp "${KEY_PRIV}.pub" /etc/apk/keys/
printf 'PACKAGER_PRIVKEY=%s\nREPODEST=/root/packages\n' "$KEY_PRIV" > /etc/abuild.conf

mkdir -p /work/aports/react-native-qnx-host
cp -R /aport-src/. /work/aports/react-native-qnx-host/
cd /work/aports/react-native-qnx-host
abuild -r -F
cp /root/packages/aports/*/react-native-qnx-host-*.apk /out/
CSCRIPT

ls -l "$MKOSI_PKG_DIR"/react-native-qnx-host-*.apk
