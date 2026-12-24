#!/bin/sh
# Runs the SailTube bundle on a Linux host with its real native objects and
# saves a picture of each step. Run it in a container started with
#   --add-host framatube.org:127.0.0.1 --add-host sepiasearch.org:127.0.0.1
# so the app's fixed HTTPS addresses reach the local server. Needs what
# run-tests.sh needs, OpenSSL, and a React Native QNX linux-host-renderer build
# with RNQNX_ENABLE_NITRO_QT_DISPATCHER=ON and its rnqnx_nitro_qt_test target built.
# Usage: run-app.sh <react-native-qnx> <framework build> <SailTube.hbc> <output dir>
set -eu
here=$(cd "$(dirname "$0")" && pwd)
framework=$(cd "$1" && pwd)
build=$(cd "$2" && pwd)
mkdir -p "$4/pictures"
out=$(cd "$4" && pwd)
bundle=$(cd "$(dirname "$3")" && pwd)/$(basename "$3")

sh "$here/make-media.sh" "$out/media"
ffmpeg -nostdin -loglevel error -y -f lavfi -i "testsrc2=s=320x180:d=0.1" -frames:v 1 "$out/media/thumb.jpg"
printf 'WEBVTT\n\n00:00.000 --> 00:06.000\nBonjour tout le monde\n' >"$out/media/fr.vtt"
python3 "$here/link-app.py" "$framework" "$build" "$out"

openssl req -x509 -newkey rsa:2048 -nodes -days 2 -keyout "$out/key.pem" -out "$out/cert.pem" -subj /CN=sailtube-test \
	-addext "subjectAltName=DNS:framatube.org,DNS:sepiasearch.org" 2>"$out/openssl.log"
cat "$out/key.pem" "$out/cert.pem" >"$out/server.pem"
python3 "$here/peertube-server.py" "$out/media" "$out/server.pem" 443 >"$out/server.log" 2>&1 &
server=$!
trap 'kill $server' EXIT
sleep 1
env -u http_proxy -u https_proxy -u HTTPS_PROXY SSL_CERT_FILE="$out/cert.pem" \
	QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$out/app-host" "$bundle" "$out/pictures"
