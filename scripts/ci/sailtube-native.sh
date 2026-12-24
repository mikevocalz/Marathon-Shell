#!/bin/sh
# Builds and runs SailTube's native tests and the R1 audio service test inside
# alpine:edge. .github/workflows/sailtube-qnx-integration.yml runs this. To
# reproduce locally:
#
#   podman run --rm -v "$PWD:/src:ro" docker.io/library/alpine:edge \
#     /src/scripts/ci/sailtube-native.sh
set -eu

apk add --no-cache build-base cmake samurai python3 ffmpeg font-dejavu \
	qt6-qtbase-dev qt6-qtdeclarative-dev qt6-qtmultimedia-dev qt6-qtmultimedia-ffmpeg

/src/apps/sailtube/native/tests/run-tests.sh /tmp/engine

cd /src/platforms/rabbit-r1/qnx/src/devices/qnx
cc -std=gnu11 -Wall -Wextra -Werror audio/service-test.c audio/service.c audio/codec.c audio/afe.c \
	audio/sound.c -o /tmp/audio-service-test
/tmp/audio-service-test
