#!/bin/sh
# Builds marathon-media-core-capi (dev profile: panic = unwind, with the
# mmc_test_panic hook) and runs tests/harness.cpp against the static
# library under ASan and UBSan. Needs glibc: Alpine's musl has no ASan
# runtime, so CI runs this in docker.io/library/rust:1-trixie.
# Locally: docker run --rm -v "$PWD:/src:ro" rust:1-trixie /src/scripts/ci/media-core-capi-sanitizers.sh
set -eu

apt-get update -qq
apt-get install -y -qq --no-install-recommends libsqlite3-dev g++ >/dev/null

export CARGO_TARGET_DIR=/tmp/target
cargo build --manifest-path /src/crates/Cargo.toml --locked \
	-p marathon-media-core-capi --features testing

crate=/src/crates/marathon-media-core-capi
g++ -std=c++17 -g -O1 -Wall -Wextra -Werror \
	-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
	-DMMC_TESTING -I "$crate/include" "$crate/tests/harness.cpp" \
	"$CARGO_TARGET_DIR/debug/libmarathon_media_core_capi.a" \
	-lsqlite3 -lpthread -ldl -lm -o /tmp/harness

scratch=$(mktemp -d)
ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 UBSAN_OPTIONS=print_stacktrace=1 \
	/tmp/harness "$scratch"
