#!/bin/sh
# Builds and runs the native tests on a Linux host. Needs Qt 6.8 or later with
# Multimedia and its FFmpeg plugin, ffmpeg with libx264, CMake, Ninja and Python 3.
# Usage: run-tests.sh <build dir>
set -eu
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
build=$(cd "$1" && pwd)
sh "$here/make-media.sh" "$build/media"
cmake -S "$here" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build "$build"
python3 -u -m http.server --bind 127.0.0.1 --directory "$build/media" 0 >"$build/server.log" 2>&1 &
server=$!
trap 'kill $server' EXIT
until port=$(sed -n 's/.*port \([0-9]*\).*/\1/p' "$build/server.log") && [ -n "$port" ]; do sleep 0.1; done
SAILTUBE_MEDIA="http://127.0.0.1:$port" QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
	"$build/engine-test"
