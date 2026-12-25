#!/bin/sh
# marathon-media-core links into apps on QNX, where zbus, async-io, polling,
# rustix, socket2 and inotify do not build: none has a target_os = "qnx"
# backend (QNX SDP 8.0.5 build of marathon-medialibd, 2026-12-25). Fail if
# any of them enters its dependency
# tree for the QNX target. Dependency resolution only: no QNX std needed.
#
#   sh scripts/ci/check-media-core-deps.sh
set -eu
cd "$(dirname "$0")/../../crates"
tree=$(cargo tree --locked -p marathon-media-core --target aarch64-unknown-qnx \
	-e normal,build --prefix none --format '{p}')
bad=$(printf '%s\n' "$tree" | awk '{print $1}' |
	grep -E -x 'zbus|zbus_.*|async-io|polling|rustix|socket2|inotify|inotify-sys' | sort -u || true)
if [ -n "$bad" ]; then
	echo "marathon-media-core pulls crates that do not build for QNX:" >&2
	printf '  %s\n' $bad >&2
	exit 1
fi
echo "marathon-media-core QNX dependency tree: $(printf '%s\n' "$tree" | sort -u | wc -l) crates, none QNX-incompatible"
