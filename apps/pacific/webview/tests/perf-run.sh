#!/bin/sh
# SPDX-FileCopyrightText: 2026 Marathon OS contributors
# SPDX-License-Identifier: Apache-2.0
#
# Loads one page in pacific-minibrowser several times with PACIFIC_TRACE_LOAD
# and keeps each run's log, its timings and what it ran on. Cold and warm
# runs go to separate directories and are never mixed in one sample set.
#
# It computes no statistics and holds no thresholds: samples.tsv is the raw
# data, and a missing timing is NA.
set -eu

usage() {
	cat >&2 <<'EOF'
usage: perf-run.sh -b BUILD -d DEVICE [-m cold|warm|both] [-r RUNS]
                   [-t SECONDS] [-o DIR] [-n] URL

  -b BUILD    what was built: OS image and engine build, e.g. a package
              version or commit. Required.
  -d DEVICE   what it ran on: model and hardware revision. Required.
  -m MODE     cold, warm or both (default both)
  -r RUNS     measured runs per mode (default 5)
  -t SECONDS  give up on a run after this long (default 90)
  -o DIR      where to write; must not exist (default pacific-perf-<UTC time>)
  -n          print the plan and the metadata, run nothing

PACIFIC_MINIBROWSER names the browser (default: pacific-minibrowser on PATH).
EOF
	exit 2
}

die() {
	status=$1
	shift
	echo "perf-run: $*" >&2
	exit "$status"
}

positive() {
	case "$2" in
	'' | *[!0-9]* | 0) die 2 "$1 must be a positive integer, got '$2'" ;;
	esac
}

browser=${PACIFIC_MINIBROWSER:-pacific-minibrowser}
build=
device=
mode=both
runs=5
timeout=90
out=
dry=0
while getopts b:d:m:r:t:o:nh opt; do
	case "$opt" in
	b) build=$OPTARG ;;
	d) device=$OPTARG ;;
	m) mode=$OPTARG ;;
	r) runs=$OPTARG ;;
	t) timeout=$OPTARG ;;
	o) out=$OPTARG ;;
	n) dry=1 ;;
	*) usage ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 1 ] || usage
url=$1

[ -n "$build" ] || die 2 "-b BUILD is required: timings without the build cannot be compared"
[ -n "$device" ] || die 2 "-d DEVICE is required: timings without the device cannot be compared"
case "$mode" in
cold | warm | both) ;;
*) die 2 "-m must be cold, warm or both, got '$mode'" ;;
esac
positive -r "$runs"
positive -t "$timeout"

for tool in date env grep head mkdir mktemp rm sed sort tr uname; do
	command -v "$tool" >/dev/null 2>&1 || die 127 "missing tool: $tool"
done
if command -v sha256sum >/dev/null 2>&1; then
	sha256() { sha256sum "$1" | sed 's/ .*//'; }
elif command -v shasum >/dev/null 2>&1; then
	sha256() { shasum -a 256 "$1" | sed 's/ .*//'; }
else
	die 127 "missing tool: sha256sum or shasum"
fi

browser_path=$(command -v "$browser" 2>/dev/null) || browser_path=
[ -n "$browser_path" ] || [ "$dry" -eq 1 ] || die 127 "browser not found: $browser"

first_line() {
	[ -r "$1" ] && head -n 1 "$1" | tr -d '\000' || echo unknown
}

metadata() {
	echo "runner=perf-run.sh"
	echo "timestamp_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
	echo "url=$url"
	echo "mode=$mode"
	echo "runs=$runs"
	echo "timeout_s=$timeout"
	echo "build=$build"
	echo "device=$device"
	if [ -n "$browser_path" ]; then
		echo "browser=$browser_path"
		echo "browser_sha256=$(sha256 "$browser_path")"
	else
		echo "browser=not found ($browser)"
	fi
	echo "uname=$(uname -a)"
	echo "os_release=$(sed -n 's/^PRETTY_NAME=//p' /etc/os-release 2>/dev/null | tr -d '"' | grep . || echo unknown)"
	echo "machine_model=$(first_line /sys/firmware/devicetree/base/model)"
	# The settings that change what is measured: GPU or CPU painting, frame
	# acknowledgement, Qt's scene graph.
	env | grep -E '^(PACIFIC_|WEBKIT_|LIBGL_|QSG_|QT_)' | sort | sed 's/^/env./' || true
	echo "cold=each run starts with empty PACIFIC_WEB_DATA and PACIFIC_WEB_CACHE"
	echo "warm=runs share one PACIFIC_WEB_DATA and PACIFIC_WEB_CACHE, filled by an unmeasured priming run"
	echo "not_cleared=the OS page cache, the DNS cache and Qt's own caches, in either mode"
}

if [ "$dry" -eq 1 ]; then
	metadata
	echo "would_run=PACIFIC_TRACE_LOAD=1 $browser --timeout $timeout --screenshot <run>.png $url"
	exit 0
fi

: "${out:=pacific-perf-$(date -u +%Y%m%dT%H%M%SZ)}"
mkdir "$out" || die 1 "cannot create $out (it must not exist)"
metadata >"$out/metadata.txt"
printf 'mode\trun\texit_status\tcommitted_ms\tfirst_frame_ms\tfinished_ms\n' >"$out/samples.tsv"

profile=
trap '[ -z "$profile" ] || rm -rf "$profile"' EXIT

# The first "<what> N ms" of the load trace in a run's log, or NA.
timing() {
	sed -n "s/^Pacific load .*: $1 \([0-9][0-9]*\) ms\$/\1/p" "$2" | head -n 1 | grep . || echo NA
}

# mode, label: one load against $profile. --screenshot is what makes the
# minibrowser quit once the page has loaded; without it, it runs until the
# timeout.
load() {
	log=$out/$1/$2.log
	status=0
	PACIFIC_TRACE_LOAD=1 PACIFIC_WEB_DATA=$profile/data PACIFIC_WEB_CACHE=$profile/cache \
		"$browser_path" --timeout "$timeout" --screenshot "$out/$1/$2.png" "$url" \
		>"$log" 2>&1 || status=$?
	finished=$(timing finished "$log")
	[ "$2" = prime ] || printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$1" "$2" "$status" \
		"$(timing committed "$log")" "$(timing 'first frame' "$log")" "$finished" >>"$out/samples.tsv"
	[ "$status" -eq 0 ] ||
		die 1 "$1 run $2 exited $status (1: the load failed, 2: timed out); see $log"
	[ "$finished" != NA ] ||
		die 1 "$1 run $2 has no load trace; was this browser built with PACIFIC_TRACE_LOAD? see $log"
}

measure() {
	mkdir "$out/$1"
	if [ "$1" = warm ]; then
		profile=$(mktemp -d)
		load warm prime
	fi
	run=1
	while [ "$run" -le "$runs" ]; do
		[ "$1" = warm ] || profile=$(mktemp -d)
		load "$1" "$run"
		[ "$1" = warm ] || rm -rf "$profile"
		run=$((run + 1))
	done
	rm -rf "$profile"
	profile=
}

[ "$mode" = warm ] || measure cold
[ "$mode" = cold ] || measure warm
echo "perf-run: samples in $out/samples.tsv, build and device in $out/metadata.txt"
