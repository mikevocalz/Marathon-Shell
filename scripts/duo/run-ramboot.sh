#!/usr/bin/env bash
# Boot Marathon on a Surface Duo (1st generation) from memory, from the
# files scripts/duo/build-ramboot.sh made
# (devices/microsoft/epsilon/README.md):
#
#   run-ramboot.sh [--product NAME] OUT_DIR
#
# The phone must be unlocked already and in its bootloader (volume down and
# power), alone on USB. This boots boot.img in memory and sends root.squashfs
# over the USB network when there is one. It has no flash, erase, lock or
# unlock command, and stock Android is there again after a restart.
#
# The bootloader boots an image only straight after slot a was selected in
# the same session; the selection is not kept across a restart. The slot from
# before is printed, for a check with `fastboot getvar current-slot`.
#
#   --product NAME   what `fastboot getvar product` says on this phone, when
#                    it is not a name known here
#
# Env: FASTBOOT (default fastboot), ANDROID_SERIAL as for fastboot,
#      PHONE and PORT (default 172.16.42.1 and 4242), WAIT (seconds, 120)
set -euo pipefail
FASTBOOT="${FASTBOOT:-fastboot}" PHONE="${PHONE:-172.16.42.1}" PORT="${PORT:-4242}" WAIT="${WAIT:-120}"

PRODUCT=
while [ $# -gt 0 ]; do
    case $1 in
    --product) PRODUCT=${2:?--product NAME}; shift ;;
    -h | --help) sed -n '2,/^set -e/p' "$0" | sed '$d; s/^# \{0,1\}//'; exit 0 ;;
    -*) echo "unknown option $1" >&2; exit 64 ;;
    *) break ;;
    esac
    shift
done
[ $# = 1 ] || { echo "usage: $0 [--product NAME] OUT_DIR" >&2; exit 64; }
cd "$1"
[ -f boot.img ] && [ -f SHA256SUMS ] || { echo "error: $1 has no boot.img and SHA256SUMS" >&2; exit 1; }
sha256sum --quiet -c SHA256SUMS
command -v "$FASTBOOT" > /dev/null || { echo "error: $FASTBOOT is needed (Android platform tools)" >&2; exit 1; }

phones=$("$FASTBOOT" devices | grep -c . || true)
if [ "$phones" != 1 ] && [ -z "${ANDROID_SERIAL:-}" ]; then
    echo "error: $phones phones in fastboot, not one; set ANDROID_SERIAL to choose" >&2
    exit 1
fi
getvar() { timeout 15 "$FASTBOOT" getvar "$1" 2>&1 | sed -n "s/^$1: *//p" | tr -d '\r' | head -n 1; }
product=$(getvar product)
case $product in
surfaceduo | duo | epsilon | Epsilon | EPSILON) ;;
"$PRODUCT") [ -n "$product" ] || { echo "error: the phone does not answer" >&2; exit 1; } ;;
*)
    echo "error: this phone is '$product'. The image is for the first Surface Duo (epsilon) only." >&2
    echo "       If it is one, run this again with --product '$product'." >&2
    exit 1
    ;;
esac
[ "$(getvar unlocked)" = yes ] || {
    echo "error: the bootloader is locked. Unlocking erases the phone; back up first and do that yourself." >&2
    exit 1
}
slot=$(getvar current-slot)
echo "phone: $product, slot before: $slot"

"$FASTBOOT" --set-active=a
"$FASTBOOT" boot boot.img || {
    echo "error: the phone did not boot the image. Slot a is selected in this fastboot session (it was $slot)." >&2
    echo "       Turn the phone off and on; do not use 'fastboot continue'. Back in the bootloader," >&2
    echo "       'fastboot getvar current-slot' should say $slot again." >&2
    exit 1
}

[ -f root.squashfs ] || { echo "started the RAM shell; with a key in the image: ssh root@$PHONE"; exit 0; }
echo "waiting for the phone at $PHONE"
end=$((SECONDS + WAIT))
until timeout 3 bash -c "exec 3<> /dev/tcp/$PHONE/22" 2> /dev/null || ping -c 1 -W 1 "$PHONE" > /dev/null 2>&1; do
    [ $SECONDS -lt $end ] || {
        echo "error: no answer from $PHONE in $WAIT s. The computer's USB network needs an address from the phone (DHCP)." >&2
        exit 1
    }
    sleep 1
done
echo "sending the root ($(($(stat -c %s root.squashfs) / 1048576)) MiB)"
# A connection to the port is the transfer, so nothing may probe it first.
until bash -c "exec 3> /dev/tcp/$PHONE/$PORT && cat root.squashfs >&3"; do
    [ $SECONDS -lt $end ] || { echo "error: the phone does not take the root on port $PORT" >&2; exit 1; }
    sleep 1
done
echo "sent. The phone checks it and starts Marathon; then the cable can go."
echo "Restart the phone to be back in Android."
