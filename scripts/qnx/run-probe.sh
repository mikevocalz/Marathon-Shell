# Runs inside the QNX image built from scripts/qnx/probe-qemu.build (ksh).
# /proc/boot is read-only and /dev/shmem has no directories (mkdir fails with
# ENOSYS), so the probe's temp_dir() goes on a 32 MiB QNX6 filesystem on a
# RAM disk. devb-ram exits at start unless slogger2 is running. Rust std
# reads /dev/urandom, which the random service provides.
slogger2
waitfor /dev/slog2 10
random
waitfor /dev/urandom 10
devb-ram ram capacity=65536 blk cache=1m
waitfor /dev/hd0 30
mkqnx6fs -q /dev/hd0
# devb-ram has no cache SYNC; fs-qnx6 refuses it (E30) unless told sync is optional.
mount -t qnx6 -o sync=optional /dev/hd0 /tmp
export TMPDIR=/tmp
uname -a
echo "MCG_QNX_PROBE_START"
/proc/boot/mcg-qnx-probe
rc=$?
echo "MCG_QNX_PROBE_EXIT $rc"
if [ $rc -ne 0 ]; then
    slog2info
fi
shutdown -f -q
