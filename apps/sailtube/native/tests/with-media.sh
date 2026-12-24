#!/bin/sh
# Generates the test media, serves it on a free local port, and runs a test
# with its address in SAILTUBE_MEDIA.
# Usage: with-media.sh <media dir> <test>
set -eu
here=$(cd "$(dirname "$0")" && pwd)
sh "$here/make-media.sh" "$1"
python3 -u -m http.server --bind 127.0.0.1 --directory "$1" 0 >"$1/server.log" 2>&1 &
server=$!
trap 'kill $server' EXIT
until port=$(sed -n 's/.*port \([0-9]*\).*/\1/p' "$1/server.log") && [ -n "$port" ]; do sleep 0.1; done
SAILTUBE_MEDIA="http://127.0.0.1:$port" QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$2"
