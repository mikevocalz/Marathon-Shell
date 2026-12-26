#!/bin/sh
# Pacific's load trace runner against a stub pacific-minibrowser.
# Usage: test-perf-run.sh <path to perf-run.sh>
set -eu

script=$1
STUB=$(mktemp -d)
export STUB
trap 'rm -rf "$STUB"' EXIT

# Reports whether its HTTP cache was empty, leaves something in it, and
# prints a load trace as the web view does.
cat >"$STUB/pacific-minibrowser" <<'STUBEOF'
#!/bin/sh
if [ -e "$PACIFIC_WEB_CACHE/entry" ]; then echo warm; else echo cold; fi >>"$STUB/cache.log"
mkdir -p "$PACIFIC_WEB_CACHE"
: >"$PACIFIC_WEB_CACHE/entry"
[ -n "${PACIFIC_TRACE_LOAD:-}" ] || exit 9
echo "Pacific load 10:00:00.000 view 0x1: start $4" >&2
echo "Pacific load 10:00:00.040 view 0x1: committed 40 ms" >&2
echo "Pacific load 10:00:00.055 view 0x1: first frame 55 ms" >&2
echo "Pacific load 10:00:00.090 view 0x1: finished 90 ms" >&2
exit "${STUB_EXIT:-0}"
STUBEOF
chmod +x "$STUB/pacific-minibrowser"
PACIFIC_MINIBROWSER=$STUB/pacific-minibrowser
export PACIFIC_MINIBROWSER

fail() {
	echo "FAIL: $*" >&2
	exit 1
}

run() {
	sh "$script" "$@" >/dev/null 2>&1
}

run -b image-1 -d bench -r 2 -o "$STUB/out" http://fixture.test/ || fail "a good run exited non-zero"
tab=$(printf '\t')
expected="mode${tab}run${tab}exit_status${tab}committed_ms${tab}first_frame_ms${tab}finished_ms
cold${tab}1${tab}0${tab}40${tab}55${tab}90
cold${tab}2${tab}0${tab}40${tab}55${tab}90
warm${tab}1${tab}0${tab}40${tab}55${tab}90
warm${tab}2${tab}0${tab}40${tab}55${tab}90"
[ "$(cat "$STUB/out/samples.tsv")" = "$expected" ] || fail "samples.tsv: $(cat "$STUB/out/samples.tsv")"
# Two cold runs, the priming run on an empty cache, then two warm runs.
[ "$(tr '\n' ' ' <"$STUB/cache.log")" = "cold cold cold warm warm " ] ||
	fail "cold and warm runs shared a cache: $(tr '\n' ' ' <"$STUB/cache.log")"
grep -qx 'build=image-1' "$STUB/out/metadata.txt" || fail "the build is not in metadata.txt"
grep -qx 'device=bench' "$STUB/out/metadata.txt" || fail "the device is not in metadata.txt"

status=0
run -d bench http://fixture.test/ || status=$?
[ "$status" -eq 2 ] || fail "ran without -b BUILD (exit $status)"

status=0
STUB_EXIT=2 run -b image-1 -d bench -m cold -o "$STUB/timeout" http://fixture.test/ || status=$?
[ "$status" -eq 1 ] || fail "a timed-out run exited $status"
grep -q "^cold${tab}1${tab}2${tab}" "$STUB/timeout/samples.tsv" || fail "the failed run's exit status is not recorded"

status=0
PACIFIC_MINIBROWSER=$STUB/absent run -b image-1 -d bench -o "$STUB/absent-out" http://fixture.test/ || status=$?
[ "$status" -eq 127 ] || fail "a missing browser exited $status"

: >"$STUB/cache.log"
run -n -b image-1 -d bench http://fixture.test/ || fail "the dry run exited non-zero"
[ ! -s "$STUB/cache.log" ] || fail "the dry run started the browser"

echo "PASS"
