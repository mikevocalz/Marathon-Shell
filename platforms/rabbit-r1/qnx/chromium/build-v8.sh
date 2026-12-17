#!/usr/bin/env bash
set -euo pipefail
: "${QNX_HOST:?Source the QNX SDP 8 environment on Linux x86_64}"
here=$(cd "$(dirname "$0")" && pwd)
cd "${1:?Root prepared with prepare-v8.sh}"
export TMPDIR="$PWD/tmp"
(
    cd berry/v8
    ../../gn/gn gen out/r1
    ninja -C out/r1 -j"${JOBS:-4}" v8_libbase clang_x64_v8_arm64/torque
)
bash "$here/check-platform.sh" "$PWD/berry"
ninja -C berry/v8/out/r1 -j"${JOBS:-4}" v8_monolith
