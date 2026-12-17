#!/usr/bin/env bash
set -euo pipefail
: "${QNX_TARGET:?Source the QNX SDP 8 environment first}"
here=$(cd "$(dirname "$0")" && pwd)
cd "${1:?Path to Chromium tree}"
out="$PWD/v8/out/r1"
probe="$out/renderer-probe"
parser=third_party/blink/renderer/core/html/parser
mkdir -p "$probe"
python3 "$here/entity-headers.py" "$probe"
python3 third_party/blink/renderer/build/scripts/make_html_entity_table.py \
  -o "$probe/table.cc" "$parser/html_entity_names.csv"
flags=(-Vgcc_ntoaarch64le -std=gnu++20 -D_QNX_SOURCE -O2 -I"$probe" -I. -Iv8 -Iv8/include)
q++ "${flags[@]}" -c "$parser/html_entity_search.cc" -o "$probe/search.o"
q++ "${flags[@]}" -c "$probe/table.cc" -o "$probe/table.o"
q++ "${flags[@]}" -c "$here/check-platform.cc" -o "$probe/check.o"
cd "$out"
q++ -Vgcc_ntoaarch64le -Wl,--gc-sections renderer-probe/{check,search,table}.o \
  obj/libv8_libbase.a -lm -lsocket -o renderer-probe/check-platform
ntoaarch64-readelf -h renderer-probe/check-platform |grep -E 'Class:|Machine:'
