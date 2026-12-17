#!/bin/sh
# Validate only the isolated guest run documented in network/README.md.
# Never print network names or dump the supplicant log on failure.
set -eu
log=${1:?supply the guest slog2info capture}
for text in 'QWDI ctl ready' 'Added interface wlan0' 'QWDI_CMD_SCAN2) Exit(0)' \
    'QWDI_CMD_GET_SCAN_RESULTS_SIZE) Exit(0)' 'QWDI_CMD_GET_SCAN_RESULTS) Exit(0)' \
    'Event SCAN_RESULTS (3) received'; do
    grep -Fq "$text" "$log" || { echo "Missing $text" >&2; exit 1; }
done
for id in 01 02 03; do
    grep -F 'BSS: Add new id ' "$log" | grep -F "BSSID 02:00:00:00:00:$id " | grep -Fq 'freq 2437' ||
        { echo "Missing guest BSS $id" >&2; exit 1; }
done
if grep -Eq 'invalid event|QWDI (open|poll) failed|CTRL-EVENT-(SCAN-FAILED|CONNECTED)|DCMD_QWDI_CMD ret !=' "$log"; then
    echo "Unexpected driver result" >&2
    exit 1
fi
echo "PASS QNX 2.11 passive scan and three simulated BSS records"
grep -Fq 'PASS QWDI EAPOL guest RX and expired grant rejection' "$log" ||
    { echo "Missing EAPOL grant check" >&2; exit 1; }
# The two injected frames have different sources. Only the selected peer
# should be visible at the real supplicant's raw socket.
if [ "$(grep -Fc 'wlan0: RX EAPOL from ' "$log" || true)" != 1 ] ||
    ! grep -Fq 'wlan0: RX EAPOL from 02:00:00:00:00:01 ' "$log"; then
    echo "Unexpected EAPOL delivery" >&2
    exit 1
fi
echo "PASS QNX supplicant received only the selected simulated peer's EAPOL request"
