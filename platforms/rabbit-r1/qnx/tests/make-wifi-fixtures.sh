#!/usr/bin/env bash
# Synthetic eMMC contents only. Never open an existing output or a block device.
set -euo pipefail
umask 077
if [[ $# -ne 1 ]]; then echo "Usage: bash tests/make-wifi-fixtures.sh NEW_DIRECTORY" >&2; exit 2; fi
mkdir -m 700 -- "$1"
cd "$1"
mkdir -p fs/APCFG/APRDEB
python3 - <<'PY'
from pathlib import Path
data = bytearray(2050)
data[0:2] = bytes([1, 8])
data[4:12] = b'REDACTED'
data[197] = data[240] = 1
data[2049] = 75
Path('fs/APCFG/APRDEB/WIFI').write_bytes(data)
Path('fs/APCFG/APRDEB/BT_Addr').write_bytes(bytes.fromhex('021122334455') + bytes(58))
PY
for layout in 64bit '^64bit'; do
    truncate -s 16M "$layout.img"
    mke2fs -q -t ext4 -b 4096 -O "$layout" -d fs "$layout.img"
done
