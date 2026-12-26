#!/usr/bin/env bash
# An early match in a large file used to close grep's pipe under pipefail.
set -euo pipefail
source "$1"
unset MARATHON_HOST
MARATHON_DEVICES_FILE=$(mktemp)
trap 'rm -f "$MARATHON_DEVICES_FILE"' EXIT
{
    echo '  #phone ignored root@comment'
    echo 'phone q25 user@first'
    echo 'phone duplicate user@second'
    awk 'BEGIN { for (i = 0; i < 50000; i++) print "other" i, "q25 user@other" }'
} > "$MARATHON_DEVICES_FILE"

MARATHON_DEVICE=phone
marathon::device::resolve
[[ "$MARATHON_HOST" == user@first && "$MARATHON_DEVICE_KIND" == q25 ]]
unset MARATHON_HOST
MARATHON_DEVICE='#phone'
marathon::device::resolve
[[ "$MARATHON_HOST" == root@marathon.local ]]
