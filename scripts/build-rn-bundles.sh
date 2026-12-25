#!/usr/bin/env bash
# Build the Hermes bundles of Marathon's React Native apps (Photos and
# Camera) with each app's bundle.cjs, at the commits in
# apps/media-shared/tools/pins.env.
#
# Usage: scripts/build-rn-bundles.sh <output dir>
#
# The output holds MarathonPhotos.hbc, MarathonCamera.hbc and SHA256SUMS; pass
# it to the shell build as MARATHON_RN_BUNDLE_DIR. RN_WORK_DIR (default
# ~/.cache/marathon-build/react-native) keeps the react-native-qnx and
# NYC-Tron checkouts between runs. Needs Node 26 with corepack and git.
set -euo pipefail

mkdir -p "${1:?usage: $0 <output dir>}"
out=$(cd "$1" && pwd)
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
work="${RN_WORK_DIR:-$HOME/.cache/marathon-build/react-native}"
# shellcheck source=../apps/media-shared/tools/pins.env
. "$repo/apps/media-shared/tools/pins.env"

checkout() { # <url> <dir> <commit>
    if [ ! -d "$2/.git" ]; then
        git init -q "$2"
        git -C "$2" remote add origin "$1"
    fi
    git -C "$2" fetch -q --depth 1 origin "$3"
    git -C "$2" checkout -q --force "$3"
    [ "$(git -C "$2" rev-parse HEAD)" = "$3" ]
}

mkdir -p "$work" "$out"
rnqnx="$work/react-native-qnx"
tron="$work/nyc-tron-ui"
checkout https://github.com/mikevocalz/react-native-qnx.git "$rnqnx" "$RNQNX_COMMIT"
checkout https://github.com/mikevocalz/NYC-Tron-UI.git "$tron" "$NYC_TRON_COMMIT"

(cd "$rnqnx" && corepack "pnpm@$RNQNX_PNPM" install --frozen-lockfile)
(cd "$tron" && corepack "pnpm@$NYC_TRON_PNPM" install --frozen-lockfile && corepack "pnpm@$NYC_TRON_PNPM" build)
(cd "$repo/apps/media-shared" && npm ci --ignore-scripts --no-audit --no-fund)

stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
for app in photos-rn:MarathonPhotos camera-rn:MarathonCamera; do
    dir=${app%%:*}
    name=${app#*:}
    (cd "$repo/apps/$dir" && node bundle.cjs "$rnqnx" "$tron" "$stage/$dir")
    install -m644 "$stage/$dir/$name.hbc" "$out/$name.hbc"
done
(cd "$out" && sha256sum MarathonPhotos.hbc MarathonCamera.hbc > SHA256SUMS && cat SHA256SUMS)
