#!/proc/boot/ksh
# Invoked once by the interface owner. Only the guest image contains vtnet.
set -eu
export PATH=/proc/boot
case "${1-}" in
    wlan0) ;;
    vtnet0) test -f /proc/boot/devs-vtnet_mmio.so || exit 2 ;;
    *) exit 2 ;;
esac
ifconfig "$1" up
# dhcpcd needs advisory file locks, which /dev/shmem cannot provide.
# This is the private io-blk RAM disk. Never provision a disk supplied
# by a caller, an existing device, or the R1's eMMC.
if ! test -f /netstate/.dhcp-ready; then
    if test -e /dev/ram0; then
        echo "Network RAM disk already in use" >&2
        exit 1
    fi
    devb-ram ram capacity=1 blk ramdisk=6m,cache=512k,vnode=128 &
    waitfor /dev/ram0 5
    mkqnx6fs -q -R 0700 /dev/ram0
    mount -t qnx6 /dev/ram0 /netstate
    : > /netstate/.dhcp-ready
fi
exec dhcpcd -4 -B -f /etc/dhcpcd.conf -c /proc/boot/lease-dns "$1"
