#!/usr/bin/env bash
# Host register, GPIO and camera service tests. No physical access.
set -euo pipefail
umask 077
ulimit -c 0
if [[ $# -ne 2 ]]; then
    echo 'Usage: bash tests/check-camera.sh OUTPUT R1.dtb' >&2
    exit 2
fi
mkdir -p "$1"
out=$(mktemp -d "$(cd "$1" && pwd)/camera.XXXXXXXX")
tree=$(realpath "$2")
export TMPDIR="$out"
cd "$(dirname "$0")/../src/devices/qnx/camera"
flags=(-I. -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined)
if [[ -n "${FDT_PREFIX:-}" ]]; then flags+=(-I"$FDT_PREFIX/include" -L"$FDT_PREFIX/lib"); fi
build() {
    local name=$1
    shift
    "${CC:-cc}" "${flags[@]}" "$@" -lm -o "$out/$name"
}
build board -DR1_CAMSV_MODEL -DR1_BOARD_MODEL -DR1_CAMSV_IRQ_MODEL -DR1_DMA_MODEL \
    -DR1_BOARD_SWIVEL_MODEL board-test.c board.c capture.c dma.c irq.c preview.c motor.c ../power/thermal.c
for i in {0..13};do "$out/board" "$i"; done
echo 'PASS 14 HI846 scenarios including initial home, fresh thermal sample, parking failure, refused lease and interrupted movement'
build lens motor.c motor-test.c
"$out/lens"
build pins -DR1_GPIO_MODEL motor-gpio.c motor.c motor-gpio-test.c -lfdt
"$out/pins" "$tree"
build preview preview-test.c preview.c
"$out/preview"
build capture -DR1_CAMSV_MODEL capture-test.c capture.c preview.c
"$out/capture"
build channel channel-test.c channel.c
"$out/channel"
build worker worker-test.c channel.c
"$out/worker"
build publisher -DR1_WORKER_TEST publisher-test.c
"$out/publisher"
echo 'PASS RAW10, capture, cancellation, single-use board ownership and shared frame retirement'
