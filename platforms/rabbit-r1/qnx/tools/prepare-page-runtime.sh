#!/usr/bin/env bash
# Fetch source only. Run in a fresh directory on the build drive.
set -euo pipefail
out=${1:?Pass a new source directory on the QNX build volume}
mkdir "$out"
cd "$out"
git clone --depth=1 --branch v0.18.0 https://github.com/quickjs-ng/quickjs.git quickjs
test "$(git -C quickjs rev-parse HEAD)" = d7215b0ad3fc2c562e8317fd9bca058fd4863804
curl --fail --location --retry 2 https://registry.npmjs.org/linkedom/-/linkedom-0.18.15.tgz -o linkedom.tgz
echo '8497b257d8d2960b38639345452c1f91ae191b236d075441941e900a93ca3c3a  linkedom.tgz' | shasum -a 256 -c -
mkdir linkedom
tar xzf linkedom.tgz --strip-components=1 -C linkedom package/worker.js package/LICENSE
