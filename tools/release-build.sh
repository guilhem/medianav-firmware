#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

mkdir build
export STOCK="$PWD/private/stock"
tar -xf "$STOCK/retro.tar.xz" -C build
curl -fsS --retry 3 https://www.bearssl.org/bearssl-0.6.tar.gz -o build/bearssl.tar.gz
echo '6705bba1714961b41a728dfc5debbe348d2966c117649392f8c8139efc83ff14  build/bearssl.tar.gz' | sha256sum -c
tar -xf build/bearssl.tar.gz -C build

checkout() {
    git init -q "build/$1"
    git -C "build/$1" fetch -q --depth=1 "https://github.com/$2.git" "$3"
    git -C "build/$1" checkout -q --detach FETCH_HEAD
}

checkout wince-sdk clang-retro/wince-sdk 1696452417a0cf06e7e84e0819863e31e58b3868
checkout medianav-android-auto EllieCZSK/medianav-android-auto 2104a4322d5b96d3e65e9abd85e091792e55397d
checkout h264bsd oneam/h264bsd 42bcb5d753ad86d84903354bf3c68423c28adb7b
checkout rt-androidauto-wince guilhem/rt-androidauto-wince "$(awk '/^RT_REVISION :=/ {print $3}' projection/rt.mk)"
git -C build/rt-androidauto-wince submodule update --init --depth=1 core

make -j4 overlay build/rt/installed.exe build/rt/Update.exe build/rt/RestoreLG.exe
(cd out && sha256sum -c SHA256SUMS)
