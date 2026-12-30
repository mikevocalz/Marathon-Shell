#!/usr/bin/env bash
# Host-only. Use the private firmware directory, a loader-placed R1 tree
# and the synthetic ext4 images from tests/make-wifi-fixtures.sh.
set -euo pipefail
umask 077
ulimit -c 0
if [[ $# -ne 4 ]]; then
  echo "Usage: bash tests/check-radio.sh OUTPUT FIRMWARE PLACED.dtb SYNTHETIC_FIXTURES" >&2
  exit 2
fi
mkdir -p "$1"
out=$(mktemp -d "$(cd "$1" && pwd)/radio.XXXXXXXX")
fw=$(cd "$2" && pwd)
tree=$(realpath "$3")
nv=$(cd "$4" && pwd)
test -s "$nv/64bit.img" && test -s "$nv/^64bit.img" || exit 2
ln -s "$fw" "$out/firmware"
ln -s "$nv" "$out/nvtest"
mkdir -p "$out/physical/storage" "$out/src/devices/qnx/radio"
export TMPDIR="$out"
cd "$(dirname "$0")/../src/devices/qnx/radio"
flags=(-std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -DR1_NVDATA_READ=1 -DR1_RADIO_FILE_TEST -D_GNU_SOURCE)
libs=(-lz -lfdt -lcrypto)
for prefix in "${FDT_PREFIX:-}" "${OPENSSL_PREFIX:-}"; do
    if [[ -n "$prefix" ]]; then flags+=(-I"$prefix/include" -L"$prefix/lib"); fi
done
phys=../../../../physical
sources=({stp-link,conn-link,bt-hci,bt-socket,board-files,board-radio,conn-power,conn-io,domain,resources,btif,stp,pda,discovery,scan-service,scan,capability,startup,axi,join,download,gen4m,firmware-set,stage,r1-wmt,calibration,nvdata}.c
         "$phys"/storage/{msdc,media}.c "$phys"/startup/{boot_record,radio-emi}.c)
objects=()
for src in "${sources[@]}"; do
    obj="$out/$(basename "$src" .c).o"
    "${CC:-cc}" "${flags[@]}" -Wno-unused-command-line-argument -c "$src" -o "$obj"
    objects+=("$obj")
done
check() {
    local source=$1 dir=$2
    shift 2
    local exe="$out/$(basename "$source" .c)"
    "${CC:-cc}" "${flags[@]}" "$source" "${objects[@]}" "${libs[@]}" -o "$exe"
    (cd "$dir" && "$exe" "$@")
}
for test in conn-link bt-hci axi data join channel btif capability download gen4m scan; do check "$test-test.c" "$out"; done
for test in calibration discovery firmware-set pda; do check "$test-test.c" "$fw"; done
check test.c "$fw"
check nvdata-test.c "$out/src/devices/qnx/radio"
check "$phys/storage/factory-test.c" "$out/physical/storage"
check conn-power-test.c "$out" "$tree"
check conn-io-test.c "$out" "$tree"
check "$phys/startup/radio-emi-test.c" "$out"
check board-radio-test.c "$fw" "$tree" "$nv/64bit.img"
