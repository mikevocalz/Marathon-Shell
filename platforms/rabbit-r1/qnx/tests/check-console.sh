#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../physical"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
flags=(-std=c11 -Wall -Wextra -Werror -DR1_USB_MODEL -fsanitize=address,undefined)
cc "${flags[@]}" usb-restart{,-test}.c -o "$tmp/restart"
"$tmp/restart"
cc "${flags[@]}" -DR1_USB_CONSOLE usb-restart{,-test}.c usb-console.c -o "$tmp/console"
"$tmp/console"
python3 -B ../tests/console-test.py
cc "${flags[@]}" usb-link-test.c -o "$tmp/link"
"$tmp/link"
