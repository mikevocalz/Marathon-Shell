#!/usr/bin/env bash
# Builds marathon-media-core and tools/qnx-probe for QNX 8 aarch64
# (aarch64-unknown-qnx) with the SDP's qcc. Not run in CI: CI has no SDP.
# Records and results: docs/qnx/media-core-build.md.
#
#   scripts/qnx/build-media-core.sh [sdp|bundled]
#
#   sdp      (default) the probe links the SDP's libsqlite3.so.1
#   bundled  the probe compiles SQLite from source with qcc (size comparison)
#
# Inputs (environment):
#   QNX_TARGET    sdp only: the SDP's target tree as qcc sees it, e.g.
#                 /work/qnx800/target/qnx; SQLite comes from
#                 $QNX_TARGET/aarch64le/usr/lib and $QNX_TARGET/usr/include
#   QNX_TOOLS     directory with qcc and ntoaarch64-ar: the SDP's own host tools,
#                 or wrappers that run them. Optional when QX_CONTAINER is set.
#   QX_CONTAINER  on a host without SDP tools (macOS): a Linux x86_64 container
#                 with the SDP at /work/qnx800 and a licence in /root/.qnx/license.
#                 The script writes shims into $QNX_BUILD_DIR/bin that call
#                 scripts/qnx/qx, and sets QX_ROOTS unless it is already set.
#   QNX_BUILD_DIR scratch: target dirs, TMPDIR, shims (default: build/qnx, ignored)
#   CARGO_HOME    as usual; must sit under QX_ROOTS when qx is used, because
#                 the bundled variant compiles sqlite3.c from the registry
#
# Needs a nightly-capable rustc with rust-src: std is built from source
# (RUSTC_BOOTSTRAP=1 -Zbuild-std), as Rust ships no std for this tier 3 target.
set -euo pipefail

variant=${1:-sdp}
case $variant in sdp | bundled) ;; *)
	echo "usage: $0 [sdp|bundled]" >&2
	exit 2
	;;
esac

repo=$(cd "$(dirname "$0")/../.." && pwd)
if [[ $variant == sdp ]]; then
	: "${QNX_TARGET:?set QNX_TARGET to the SDP target tree as qcc sees it}"
fi
build=${QNX_BUILD_DIR:-$repo/build/qnx}
mkdir -p "$build/tmp"
build=$(cd "$build" && pwd)
export TMPDIR=$build/tmp
export CARGO_HOME=${CARGO_HOME:-$HOME/.cargo}

if [[ -z ${QNX_TOOLS:-} ]]; then
	: "${QX_CONTAINER:?set QNX_TOOLS, or QX_CONTAINER to use scripts/qnx/qx}"
	QNX_TOOLS=$build/bin
	mkdir -p "$QNX_TOOLS"
	for t in qcc ntoaarch64-ar ntoaarch64-readelf ntoaarch64-strip; do
		printf '#!/usr/bin/env bash\nexec %q %s "$@"\n' "$repo/scripts/qnx/qx" "$t" >"$QNX_TOOLS/$t"
		chmod +x "$QNX_TOOLS/$t"
	done
	export QX_CONTAINER
	export QX_ROOTS=${QX_ROOTS:-$repo:$build:$CARGO_HOME:$(rustc --print sysroot)}
fi

target=aarch64-unknown-qnx
export RUSTC_BOOTSTRAP=1
export CC_aarch64_unknown_qnx=$QNX_TOOLS/qcc
export CXX_aarch64_unknown_qnx=$QNX_TOOLS/qcc
export AR_aarch64_unknown_qnx=$QNX_TOOLS/ntoaarch64-ar
export CARGO_TARGET_AARCH64_UNKNOWN_QNX_LINKER=$QNX_TOOLS/qcc
if [[ $variant == sdp ]]; then
	export SQLITE3_LIB_DIR=$QNX_TARGET/aarch64le/usr/lib
	export SQLITE3_INCLUDE_DIR=$QNX_TARGET/usr/include
	features=()
else
	unset SQLITE3_LIB_DIR SQLITE3_INCLUDE_DIR
	features=(--features bundled)
fi

# 1. The library as it ships: the C ABI crate (marathon-media-core-capi)
#    needs panic = "unwind", so media-core is built with the workspace's
#    release-unwind profile, the same panic strategy the probe links with.
#    Normal dependencies only (no tempfile, no rustix). This compiles the
#    rlib; nothing links it here.
json=$build/workspace-$variant.json
CARGO_TARGET_DIR=$build/workspace cargo build --locked --profile release-unwind \
	--manifest-path "$repo/crates/Cargo.toml" -p marathon-media-core \
	-Zbuild-std=std,panic_unwind --target "$target" \
	--message-format=json-render-diagnostics >"$json"

# 2. The probe executable, linked by qcc. Its own workspace and lockfile.
CARGO_TARGET_DIR=$build/probe-$variant cargo build --locked --release \
	--manifest-path "$repo/tools/qnx-probe/Cargo.toml" ${features[@]+"${features[@]}"} \
	-Zbuild-std=std,panic_unwind --target "$target"

# The rlib this build produced, as named in cargo's artifact message (the
# copy cargo places beside deps/). A glob over deps/ could also match
# libmarathon_media_core-*.rlib files left by older builds.
rlibs=()
while IFS= read -r f; do rlibs+=("$f"); done < <(
	grep '"reason":"compiler-artifact"' "$json" |
		grep -o '"[^"]*/libmarathon_media_core[^"/]*\.rlib"' | tr -d '"' | sort -u
)
if ((${#rlibs[@]} != 1)); then
	echo "expected one media-core rlib from this build, got ${#rlibs[@]}: ${rlibs[*]-}" >&2
	exit 1
fi
rlib=${rlibs[0]}
probe=$build/probe-$variant/$target/release/mcg-qnx-probe
echo "media-core rlib: $rlib"
echo "probe ($variant): $probe"
shasum -a 256 "$rlib" "$probe"
