#!/usr/bin/env bash
# Host-only checks. No R1 access and no I/O outside the output directory.
set -euo pipefail
if [[ $# -ne 3 ]]; then
  echo "Usage: bash tests/check-board.sh OUTPUT R1.dtb aw87xxx_acf.bin" >&2
  exit 2
fi
mkdir -p "$1"
out=$(cd "$1" && pwd)
tree=$(realpath "$2")
amp=$(realpath "$3")
cd "$(dirname "$0")/.."
root=$PWD
flags=(-std=c11 -Wall -Wextra -Werror -pthread -fsanitize=address,undefined
       -I"$out" -DR1_SIDEKEY_TEST -DR1_AUDIO_PMIC -DR1_POWER_SAMPLES -DR1_CAM_BUS_MODEL)
if [[ -n "${FDT_PREFIX:-}" ]]; then
    flags+=(-I"$FDT_PREFIX/include" -L"$FDT_PREFIX/lib")
fi
driver=src/devices/qnx
python3 "$driver/audio/profile.py" "$amp" >"$out/profile.inc"
cc "${flags[@]}" physical/{sidekey,audio-pmic-test}.c -o "$out/pmic"
"$out/pmic"
for fault in busy id bad timeout; do "$out/pmic" "$fault"; done
cc -std=c11 -pthread -DR1_SIDEKEY_TEST -DR1_AUDIO_PMIC physical/{sidekey,sidekey-test}.c -o "$out/buttons"
"$out/buttons"
for fault in between map disabled uninit busy stale wrong-id timeout bad-data; do "$out/buttons" "$fault"; done
cd "$driver"
cc "${flags[@]}" radio/{scan-test,scan,scan-service,axi}.c -o "$out/scan"
"$out/scan"
cc "${flags[@]}" audio/{afe-test,afe,sound}.c -o "$out/afe"
"$out/afe"
cc "${flags[@]}" audio/{service-test,service,codec,afe,sound}.c -o "$out/alert"
"$out/alert"
board=(audio/{board-audio,service,codec,afe,sound,amp,amp-bus}.c camera/bus.c "$root/physical/sidekey.c")
cc "${flags[@]}" audio/board-audio-test.c "${board[@]}" -lfdt -o "$out/board"
"$out/board" "$tree"
cc "${flags[@]}" -DR1_WORKER_TEST -DR1_NETWORK_CLIENT_TEST workers-test.c workers.c \
    "${board[@]}" camera/{channel,publisher}.c radio/{scan-service,scan,axi}.c -lfdt -o "$out/workers"
"$out/workers" "$tree"
