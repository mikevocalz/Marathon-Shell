#!/bin/sh
# SPDX-FileCopyrightText: 2026 Marathon OS contributors
# SPDX-License-Identifier: Apache-2.0
#
# Capture Pacific's native navigation trace on host or device.
# Usage: PACIFIC_MINIBROWSER=/path/to/pacific-minibrowser sh perf-run.sh URL [runs] [output]
set -eu

browser=${PACIFIC_MINIBROWSER:-pacific-minibrowser}
url=${1:?usage: perf-run.sh URL [runs] [output]}
runs=${2:-5}
output=${3:-pacific-browser-perf.log}

case "$runs" in
    ''|*[!0-9]*) echo "runs must be a positive integer" >&2; exit 2 ;;
esac
[ "$runs" -gt 0 ] || { echo "runs must be greater than zero" >&2; exit 2; }
command -v "$browser" >/dev/null 2>&1 || {
    echo "pacific-minibrowser not found: $browser" >&2
    exit 127
}

{
    echo "shuri-pacific-perf"
    echo "timestamp_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "url=$url"
    echo "runs=$runs"
    echo "browser=$browser"
    echo "system=$(uname -a)"
} > "$output"

run=1
while [ "$run" -le "$runs" ]; do
    {
        echo "=== run $run/$runs ==="
        if PACIFIC_TRACE_LOAD=1 "$browser" --timeout 90 "$url"; then
            echo "exit_status=0"
        else
            status=$?
            echo "exit_status=$status"
            exit "$status"
        fi
    } >> "$output" 2>&1 || {
        echo "performance run $run failed; see $output" >&2
        exit 1
    }
    run=$((run + 1))
done

echo "Trace written to $output"
