#!/bin/sh
# Use the active QNX SDP and a matching cross-built Qt 6 kit.
set -eu
: "${QNX_HOST:?Source qnxsdp-env.sh}"
: "${QNX_TARGET:?Source qnxsdp-env.sh}"
: "${QNX_QT:?Set QNX_QT to the QNX Qt prefix}"
: "${QT_HOST_PATH:?Set QT_HOST_PATH to the matching host tools prefix}"
src=$(cd "$(dirname "$0")" && pwd)
out=${1:?Supply an output directory}
mkdir -p "$out"
out=$(cd "$out" && pwd)
stage=$(mktemp -d "$out/stage.XXXXXX")
build() {
    "$QNX_QT/bin/qt-cmake" -G Ninja -S "$1" -B "$out/$2" \
        -DCMAKE_BUILD_TYPE=Release -DQT_HOST_PATH="$QT_HOST_PATH" \
        -DCMAKE_SKIP_RPATH=ON -DCMAKE_INSTALL_PREFIX="$stage"
    cmake --build "$out/$2" --parallel "${JOBS:-2}"
    cmake --install "$out/$2"
}
build "$src" session
build "$src/../rabbit/r1/quickwindow" window
cp "$src/run-pi400.sh" "$stage/"
tar -czf "$out/Marathon-Screen-QNX.tar.gz" -C "$stage" bin qml run-pi400.sh
