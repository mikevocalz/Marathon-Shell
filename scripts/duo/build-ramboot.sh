#!/usr/bin/env bash
# Make what the Surface Duo (1st generation) boots from memory
# (devices/microsoft/epsilon/README.md):
#
#   build-ramboot.sh ROOT OUT_DIR
#       ROOT is a Marathon root for microsoft-epsilon: the ext4 image
#       scripts/build-image.sh leaves (needs root, to mount it) or a tree.
#       Writes OUT_DIR/boot.img, which carries the kernel, the device tree
#       and scripts/duo/init, OUT_DIR/root.squashfs, which boot.img accepts
#       over USB and no other, and SHA256SUMS.
#   build-ramboot.sh --shell ROOT OUT_DIR
#       Only boot.img, and it stays in a RAM shell: for driver work. ROOT
#       may be linux-surface-duo's package tree alone.
#
# scripts/duo/run-ramboot.sh boots them. Neither writes to the phone.
#
# Env:
#   SSH_KEY           a public key file; ssh root@172.16.42.1 then works
#                     until the root starts. --shell without one has only
#                     the serial console.
#   RAMBOOT_CMDLINE   added to the kernel command line
#   PODMAN            fetches Alpine's aarch64 busybox and dropbear
#                     (default podman)
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ALPINE=docker.io/library/alpine@sha256:deacde40308b959536d03736c06b3d40e090189155a25fe244ec5c606cf9dc2e
# The root stays in memory beside the system that runs from it: less than
# half of the 5.4 GiB the phone has left for Linux.
ROOT_MAX=$((2600 * 1024 * 1024))
PODMAN="${PODMAN:-podman}"

SHELL_ONLY=0
case "${1:-}" in
--shell) SHELL_ONLY=1; shift ;;
-h | --help) sed -n '2,/^set -e/p' "$0" | sed '$d; s/^# \{0,1\}//'; exit 0 ;;
esac
[ $# = 2 ] || { echo "usage: $0 [--shell] ROOT OUT_DIR" >&2; exit 64; }
ROOT=$1
OUT="$(realpath -m "$2")"
[ -e "$ROOT" ] || { echo "error: no $ROOT" >&2; exit 1; }
for tool in dtc cpio "$PODMAN" $([ "$SHELL_ONLY" = 1 ] || echo mksquashfs); do
    command -v "$tool" > /dev/null || { echo "error: $tool is needed" >&2; exit 1; }
done

mkdir -p "$OUT"
rm -f "$OUT"/{boot.img,root.squashfs,SHA256SUMS}
WORK="$(mktemp -d "$OUT/.work.XXXXXX")"
MOUNTED=
cleanup() {
    [ -z "$MOUNTED" ] || umount "$MOUNTED"
    rm -rf "$WORK"
}
trap cleanup EXIT

if [ -f "$ROOT" ]; then
    mkdir "$WORK/mnt"
    mount -o ro,loop,noload "$ROOT" "$WORK/mnt"
    MOUNTED=$WORK/mnt
    ROOT=$WORK/mnt
fi

# The package's /boot/linux.efi is compressed for EFI; ABL takes the Image.
# mkosi moves it from /boot beside its modules.
KERNEL=
for f in "$ROOT"/boot/vmlinuz "$ROOT"/usr/lib/modules/*-surface-duo/vmlinuz; do
    [ -f "$f" ] && [ "$(dd if="$f" bs=1 skip=56 count=3 2> /dev/null)" = ARM ] && { KERNEL=$f; break; }
done
DTB=$ROOT/boot/dtbs/qcom/sm8150-microsoft-surface-duo.dtb
[ -n "$KERNEL" ] && [ -f "$DTB" ] || { echo "error: $1 has no linux-surface-duo kernel and device tree" >&2; exit 1; }

CMDLINE=
# A kernel package's tree has none: the device package's, and the kernel's
# messages with it.
if ! compgen -G "$ROOT/usr/lib/kernel-cmdline.d/*.conf" > /dev/null; then
    CMDLINE="$(sed 's/#.*//' "$HERE/../../packaging/packages/device-microsoft-epsilon/kernel-cmdline.conf" |
        grep -vxE 'quiet|splash|loglevel=.*' | xargs) loglevel=7"
fi
for f in "$ROOT"/usr/lib/kernel-cmdline.d/*.conf; do
    [ -f "$f" ] && CMDLINE="$CMDLINE $(sed 's/#.*//' "$f" | xargs)"
done
# The root keeps its own /etc rather than the base confext and is no GPT
# partition; systemd must not look for one on the phone's disk.
for o in systemd.gpt_auto=0 systemd.confext=0 systemd.sysext=0 systemd.mask=systemd-repart.service; do
    case " $CMDLINE " in *" $o "*) ;; *) CMDLINE="$CMDLINE $o" ;; esac
done
[ -z "${RAMBOOT_CMDLINE:-}" ] || CMDLINE="$CMDLINE $RAMBOOT_CMDLINE"

if [ "$SHELL_ONLY" = 0 ]; then
    # /boot is in boot.img. mksquashfs keeps file capabilities.
    mksquashfs "$ROOT" "$OUT/root.squashfs" -comp zstd -Xcompression-level 15 -b 256K -noappend -no-progress \
        -wildcards -e 'boot/*' 'proc/*' 'sys/*' 'dev/*' 'run/*' 'tmp/*' lost+found > /dev/null
    SIZE=$(stat -c %s "$OUT/root.squashfs")
    [ "$SIZE" -le "$ROOT_MAX" ] || {
        echo "error: the root is $((SIZE / 1048576)) MiB packed, over the $((ROOT_MAX / 1048576)) MiB that leaves the phone room to run" >&2
        exit 1
    }
    SUM=$(sha256sum < "$OUT/root.squashfs" | cut -d' ' -f1)
    CMDLINE="$CMDLINE marathon.root_size=$SIZE marathon.root_sha256=$SUM"
fi

RD=$WORK/ramdisk
mkdir -p "$RD"
"$PODMAN" run --rm --network=host --security-opt label=disable -v "$RD:/rd" \
    ${SSL_CERT_FILE:+-v "$SSL_CERT_FILE:/etc/ssl/cert.pem:ro" -v "$SSL_CERT_FILE:/etc/ssl/certs/ca-certificates.crt:ro"} \
    ${HTTPS_PROXY:+-e "https_proxy=$HTTPS_PROXY"} "$ALPINE" sh -euc '
mkdir -p /r/etc/apk/keys
cp /etc/apk/repositories /r/etc/apk/
cp /usr/share/apk/keys/aarch64/* /r/etc/apk/keys/
apk --arch aarch64 --root /r --initdb --no-scripts --no-cache -q add busybox-static busybox-extras dropbear
mkdir -p /rd/bin /rd/sbin /rd/lib /rd/usr/bin /rd/usr/sbin /rd/usr/lib
cp /r/bin/busybox.static /rd/bin/busybox
cp /r/bin/busybox-extras /rd/bin/
ln -s busybox /rd/bin/sh
ln -s ../bin/busybox-extras /rd/sbin/udhcpd
cp /r/usr/sbin/dropbear /rd/usr/sbin/
cp -P /r/lib/ld-musl-aarch64.so.1 /rd/lib/
cp -P /r/usr/lib/*.so.* /rd/usr/lib/
grep -A1 -E "^P:(busybox-static|busybox-extras|dropbear)$" /r/lib/apk/db/installed 2>/dev/null ||
    grep -A1 -E "^P:(busybox-static|busybox-extras|dropbear)$" /r/usr/lib/apk/db/installed
chown -R '"$(id -u):$(id -g)"' /rd'
install -m755 "$HERE/init" "$RD/init"
mkdir -p "$RD/etc" "$RD/root/.ssh"
echo 'root:x:0:0:root:/root:/bin/sh' > "$RD/etc/passwd"
echo 'root:x:0:' > "$RD/etc/group"
echo /bin/sh > "$RD/etc/shells"
chmod 700 "$RD/root" "$RD/root/.ssh"
if [ -n "${SSH_KEY:-}" ]; then
    grep -qE '^(ssh|ecdsa|sk)-' "$SSH_KEY" || { echo "error: $SSH_KEY is no public key" >&2; exit 1; }
    install -m600 "$SSH_KEY" "$RD/root/.ssh/authorized_keys"
fi
find "$RD" -exec touch -hd @0 {} +
(cd "$RD" && find . | LC_ALL=C sort | cpio --quiet -o -H newc -R 0:0 --reproducible) | gzip -9n > "$WORK/ramdisk.cpio.gz"

python3 "$HERE/make-boot-image.py" "$KERNEL" "$DTB" "$WORK/ramdisk.cpio.gz" "$OUT/boot.img" --cmdline "${CMDLINE# }"
(cd "$OUT" && if [ -f root.squashfs ]; then sha256sum boot.img root.squashfs; else sha256sum boot.img; fi > SHA256SUMS)
cat "$OUT/SHA256SUMS"
