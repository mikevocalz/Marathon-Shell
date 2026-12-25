#!/bin/sh
# Install the react-native-qnx-host apk in a clean Alpine container, then run
# Photos and Camera the way the launcher does: marathon-dev rn-plan calls
# react_native::plan() against the installed host and the installed bundles,
# and the host runs that exact argument vector on Qt's offscreen platform
# until the app's first frame is captured.
#
# Runs as root in alpine:3.25 with the repository at /src (read-only), the apk
# in /apk, the bundles in /bundles and an empty /evidence.
set -eu

host_dir=/usr/libexec/react-native-qnx
apps_dir=/usr/share/marathon-apps

apk add --no-cache --quiet --allow-untrusted /apk/react-native-qnx-host-[0-9]*.apk
apk add --no-cache --quiet cargo python3 py3-pillow font-dejavu
apk info -e react-native-qnx-host
ls -l "$host_dir" "$host_dir/lib" | tee /evidence/installed-host.txt
cp "$host_dir/rnqnx-runtime.json" /evidence/
cat "$host_dir/rnqnx-runtime.json"
echo

# The bundles must be the bytecode version the installed host runs; a copy of
# the runtime file with another version must fail the same check.
python3 -I /src/scripts/ci/check-rn-bytecode.py "$host_dir/rnqnx-runtime.json" \
    /bundles/MarathonPhotos.hbc /bundles/MarathonCamera.hbc | tee /evidence/bytecode.txt
python3 -I - "$host_dir/rnqnx-runtime.json" /tmp/other-runtime.json <<'EOF'
import json, sys
runtime = json.load(open(sys.argv[1]))
runtime["hermesBytecodeVersion"] += 1
json.dump(runtime, open(sys.argv[2], "w"))
EOF
if python3 -I /src/scripts/ci/check-rn-bytecode.py /tmp/other-runtime.json /bundles/MarathonPhotos.hbc; then
    echo "check-rn-bytecode.py accepted a bundle for another host version" >&2
    exit 1
fi

# Each app as apps/CMakeLists.txt add_react_native_app installs it: the
# manifest, the bundle and the assets directory.
for entry in photos-rn:MarathonPhotos camera-rn:MarathonCamera; do
    app=${entry%%:*}
    install -Dm644 "/src/apps/$app/manifest.json" "$apps_dir/$app/manifest.json"
    install -Dm644 "/bundles/${entry#*:}.hbc" "$apps_dir/$app/${entry#*:}.hbc"
    cp -R "/src/apps/$app/assets" "$apps_dir/$app/assets"
done

# Built in place: crates include files from outside crates/ (schemas/), and
# with --locked and the target outside /src nothing is written to the tree.
CARGO_TARGET_DIR=/tmp/target cargo build --quiet --release --locked \
    --manifest-path /src/crates/Cargo.toml -p marathon-apps --bin marathon-dev
dev=/tmp/target/release/marathon-dev

export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software
export XDG_RUNTIME_DIR=/tmp/xdg
mkdir -p -m 700 "$XDG_RUNTIME_DIR"
for app in photos-rn camera-rn; do
    "$dev" rn-plan "$app" | tee "/evidence/$app-plan.json"
    # The launcher's argument vector, unchanged, plus the capture options.
    python3 -I - "/evidence/$app-plan.json" "$host_dir/rnqnx-host" "$apps_dir/$app" > "/tmp/$app.argv" <<'EOF'
import json, os, sys
plan = json.load(open(sys.argv[1]))
assert plan["program"] == sys.argv[2], plan["program"]
args = plan["arguments"]
bundle = args[args.index("--bundle") + 1]
assert os.path.dirname(bundle) == sys.argv[3], bundle
for value in [plan["program"], *args]:
    print(value)
EOF
    set --
    while IFS= read -r value; do set -- "$@" "$value"; done < "/tmp/$app.argv"
    status=0
    timeout 180 "$@" --screenshot "/evidence/$app.png" --screenshot-settle-ms 3000 \
        > "/evidence/$app-host.log" 2>&1 || status=$?
    cat "/evidence/$app-host.log"
    [ "$status" -eq 0 ] || { echo "$app: host exited $status" >&2; exit 1; }
    grep -F "RNQNX_PLAYGROUND_SCREENSHOT /evidence/$app.png" "/evidence/$app-host.log"
    if grep -E 'RNQNX_PLAYGROUND_(BUNDLE|RENDER|PREFLIGHT)_FAILED' "/evidence/$app-host.log"; then
        exit 1
    fi
    # A first frame with content: more than a flat background colour.
    python3 -I - "/evidence/$app.png" <<'EOF'
import sys
from PIL import Image
image = Image.open(sys.argv[1]).convert("RGB")
colours = image.getcolors(maxcolors=1 << 24)
print(f"{sys.argv[1]}: {image.width}x{image.height}, {len(colours)} colours")
sys.exit(0 if len(colours) > 1 else 1)
EOF
done
cd /evidence && sha256sum ./*.png ./*.json > SHA256SUMS
