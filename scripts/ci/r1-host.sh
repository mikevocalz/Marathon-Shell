#!/bin/sh
# Build and test the Rabbit R1 QNX shell (platforms/rabbit-r1/qnx) as a Linux
# host build inside alpine:edge, then capture the F1 form-factor frames.
# .github/workflows/ci.yml runs this on an arm64 runner, which also exercises
# the AArch64 MMKV CRC32 and AES assembly paths. To reproduce locally:
#
#   podman run --rm -v "$PWD:/src:ro" -v "$PWD/r1-review:/r1-review" \
#     docker.io/library/alpine:edge /src/scripts/ci/r1-host.sh
set -eu

apk add --no-cache build-base cmake samurai git python3 zlib-dev fontconfig font-dejavu \
	qt6-qtbase-dev qt6-qtdeclarative-dev

adduser -D ci
cp -a /src /home/ci/src
chown -R ci:ci /home/ci/src
mkdir -p /r1-review
chown ci:ci /r1-review

exec su ci -c 'set -eu
cd /home/ci/src
export QT_QPA_PLATFORM=offscreen
cmake -S platforms/rabbit-r1/qnx -B build-r1 -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build-r1
ctest --test-dir build-r1 --no-tests=error --output-on-failure
python3 tools/native-ui-consistency/capture_native.py --profile F1 \
	--r1-screen build-r1/src/devices/qnx/marathon-screen --output /r1-review'
