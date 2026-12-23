#!/usr/bin/env bash
# Boot what build-ramboot.sh made in QEMU, without a phone: the image's own
# kernel, ramdisk and command line on QEMU's arm64 "virt" machine, with a
# virtual network card for the USB network. The console is this terminal.
#
#   qemu-ramboot.sh OUT_DIR [DISK]
#
# In another terminal, send the root as run-ramboot.sh does:
#
#   cat OUT_DIR/root.squashfs > /dev/tcp/127.0.0.1/4242
#
# DISK, a raw image, is a USB disk in it (sda), which must stay unwritten.
# The kernel has no virtual display here, and none of the phone's hardware.
#
# Env: MEMORY (default 3072 MiB), QEMU (default qemu-system-aarch64)
set -euo pipefail
[ $# -ge 1 ] || { echo "usage: $0 OUT_DIR [DISK]" >&2; exit 64; }
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
python3 -I - "$1/boot.img" "$WORK" << 'PY'
import gzip, struct, sys
image, out = open(sys.argv[1], "rb").read(), sys.argv[2]
header = struct.unpack_from("<8s10I16s512s32s1024sIQIIQ", image)
page, kernel, ramdisk = header[8], header[1], header[3]
at = page + -(-kernel // page) * page
open(out + "/kernel", "wb").write(gzip.decompress(image[page:page + kernel]))
open(out + "/ramdisk", "wb").write(image[at:at + ramdisk])
open(out + "/cmdline", "wb").write(header[12].rstrip(b"\0") + header[14].rstrip(b"\0"))
PY
DISK=()
# shellcheck disable=SC2054 # QEMU separates its options with commas
[ $# -lt 2 ] || DISK=(-device qemu-xhci -drive "if=none,id=disk,format=raw,file=$2" -device usb-storage,drive=disk)
"${QEMU:-qemu-system-aarch64}" -M virt -cpu cortex-a57 -smp 2 -m "${MEMORY:-3072}" -nographic -no-reboot \
    -kernel "$WORK/kernel" -initrd "$WORK/ramdisk" \
    -append "$(cat "$WORK/cmdline") console=ttyAMA0 marathon.net=eth0" \
    -netdev "user,id=usb,net=172.16.42.0/24,host=172.16.42.254,hostfwd=tcp:127.0.0.1:4242-172.16.42.1:4242,hostfwd=tcp:127.0.0.1:2222-172.16.42.1:22" \
    -device virtio-net-pci,netdev=usb "${DISK[@]}"
