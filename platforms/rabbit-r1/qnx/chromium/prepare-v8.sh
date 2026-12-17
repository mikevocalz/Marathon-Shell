#!/usr/bin/env bash
# Run on the build volume. Only the standalone engine and early ABI test
# dependencies are selected. This is not a complete Chromium checkout.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
mkdir "${1:?Pass a new build directory}"
cd "$1"
mkdir gn tmp
berry=c564cf29ec74e01fbafcabba31a1fc5b51741a4b
v8=6372efd0ead5d2da7296c9aa02c9bebce4ae7ff4
clang=llvmorg-18-init-9505-g10664813-1
git init -q berry
git -C berry remote add origin https://github.com/sw7ft/chromium-for-bb10.git
git -C berry fetch --filter=blob:none --depth=1 origin "$berry"
git -C berry sparse-checkout init --no-cone
git -C berry sparse-checkout set --no-cone '/build/' '/buildtools/' '/base/' '/testing/' \
    '/tools/clang/' '/third_party/abseil-cpp/' '/third_party/zlib/' '/third_party/fdlibm/' \
    '/third_party/jinja2/' '/third_party/markupsafe/' '/third_party/blink/renderer/core/html/parser/' \
    '/third_party/blink/renderer/build/scripts/' '/DEPS' '/LICENSE'
git -C berry checkout --detach "$berry"
test "$(git -C berry rev-parse HEAD:v8)" = "$v8"
git -C berry apply --check "$here/berry-arm64.patch"
git -C berry apply "$here/berry-arm64.patch"
curl -fLsS --retry 2 "https://codeload.github.com/v8/v8/tar.gz/$v8" -o v8.tar.gz
curl -fLsS --retry 2 'https://codeload.github.com/google/googletest/tar.gz/af29db7ec28d6df1c7f0f745186884091e602e07' -o googletest.tar.gz
curl -fLsS --retry 2 'https://chrome-infra-packages.appspot.com/dl/gn/gn/linux-amd64/+/git_revision:e4702d7409069c4f12d45ea7b7f0890717ca3f4b' -o gn/gn.zip
curl -fLsS --retry 2 "https://commondatastorage.googleapis.com/chromium-browser-clang/Linux_x64/clang-$clang.tar.xz" -o clang18.tar.xz
shasum -a 256 -c "$here/archived.sha256"
unzip -oq gn/gn.zip -d gn
mkdir -p berry/v8
tar -xzf v8.tar.gz --strip-components=1 -C berry/v8
(
    cd berry/v8
    patch -p1 -f <"$here/v8-arm64.patch"
    cp -R ../build standalone-build
    ln -s standalone-build build
    printf '%s\n' 'build_with_chromium = false' >build/config/gclient_args.gni
    for f in buildtools base testing; do ln -s "../$f" "$f"; done
    for f in third_party/{abseil-cpp,zlib,jinja2,markupsafe,fdlibm} tools/clang; do
        ln -s "../../$f" "$f"
    done
    mkdir -p third_party/googletest/src third_party/llvm-build/Release+Asserts out/r1
    tar -xzf ../../googletest.tar.gz --strip-components=1 -C third_party/googletest/src
    tar -xJf ../../clang18.tar.xz -C third_party/llvm-build/Release+Asserts
    echo "$clang" >third_party/llvm-build/Release+Asserts/cr_build_revision
    cp "$here/v8-args.gn" out/r1/args.gn
)
