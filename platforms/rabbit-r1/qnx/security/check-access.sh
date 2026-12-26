#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -std=gnu11 -Wall -Wextra -Werror -DR1_PROBE_TEST access_probe.c -o "$tmp/test"
touch "$tmp/allowed" "$tmp/denied"
chmod 755 "$tmp"
chmod 644 "$tmp/allowed"
chmod 000 "$tmp/denied"
if [ "$(id -u)" = 0 ]; then
    runuser -u nobody -- "$tmp/test" "$tmp/allowed" "$tmp/denied" "$tmp/missing"
else
    "$tmp/test" "$tmp/allowed" "$tmp/denied" "$tmp/missing"
fi
