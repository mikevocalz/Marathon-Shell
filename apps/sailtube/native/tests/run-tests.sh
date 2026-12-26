#!/bin/sh
# Builds and runs the native tests on a Linux host. Needs Qt 6.8 or later with
# Multimedia and its FFmpeg plugin, ffmpeg with libx264, CMake, Ninja and Python 3.
# Usage: run-tests.sh <build dir>
set -eu
here=$(cd "$(dirname "$0")" && pwd)
cmake -S "$here" -B "$1" -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build "$1"
ctest --test-dir "$1" --verbose --no-tests=error
