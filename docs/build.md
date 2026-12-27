# Build the Windows CE dashboard

Use an x86-64 Linux host with glibc 2.38 or newer, Git, GNU Make 4.3+, GNU coreutils, sed, patch, tar, xz, gzip and curl. Work from the firmware repository root. All build inputs below are public. No kernel image or simulator is needed for compilation.

## Prepare the toolchain

Place `clang-retro-core-linux-x86_64.tar.xz` from the [tested Clang Retro build](https://github.com/clang-retro/toolchain/actions/runs/51939178160) in `build/`. The [nightly release](https://github.com/clang-retro/toolchain/releases/tag/nightly) moves. Check the digest before extracting the archive. Stop if it differs.

```sh
mkdir -p build
echo '4bf0aca6c57662a44ac8e36958e016716b05eb74b84ce7f7d05f94d451d1341a  build/clang-retro-core-linux-x86_64.tar.xz' | sha256sum -c - &&
    tar -xf build/clang-retro-core-linux-x86_64.tar.xz -C build
git clone https://github.com/clang-retro/wince-sdk.git build/wince-sdk
git -C build/wince-sdk checkout --detach 1696452417a0cf06e7e84e0819863e31e58b3868
```

## Prepare the external projects

The [RT build](../projection/rt.mk) checks the WinCE port and receiver revisions. The audio patch applies to a build copy of the Media Nav Android Auto source.

```sh
git clone https://github.com/guilhem/rt-androidauto-wince.git build/rt-androidauto-wince
git -C build/rt-androidauto-wince checkout --detach f74a1aa1eecc63dd8ccae6c6a5e230302f898ce6
git -C build/rt-androidauto-wince submodule update --init core

git clone https://github.com/EllieCZSK/medianav-android-auto.git build/medianav-android-auto
git -C build/medianav-android-auto checkout --detach 2104a4322d5b96d3e65e9abd85e091792e55397d

git clone --filter=blob:none --sparse https://github.com/oneam/h264bsd.git build/h264bsd
git -C build/h264bsd checkout --detach 42bcb5d753ad86d84903354bf3c68423c28adb7b
git -C build/h264bsd sparse-checkout set src

curl -fL https://bearssl.org/bearssl-0.6.tar.gz -o build/bearssl-0.6.tar.gz
echo '6705bba1714961b41a728dfc5debbe348d2966c117649392f8c8139efc83ff14  build/bearssl-0.6.tar.gz' | sha256sum -c - &&
    tar -xf build/bearssl-0.6.tar.gz -C build
```

To reuse existing sources, set `RETRO`, `WINCE_SDK`, `RT`, `AA`, `H264BSD` and `BEARSSL` to the corresponding absolute directories before invoking Make.

```sh
make -j4 overlay
(cd out && sha256sum -c SHA256SUMS)
```

The MIPS build writes `build/rt/AppMain.exe` and `build/rt/rtaausb.dll`. The overlay copies them into `out/Storage Card/System/` as `AppMain.exe` and `aausb.dll`, the name expected by the startup code. The checksum file lists only those two outputs.

## Boot in QEMU

Only this integration check uses [MediaNav Lab](https://github.com/guilhem/medianav-lab/tree/0267e7dd583c1326ccf948bd272f1a7b927cbef1). Use a checkout at that revision, Python 3.10+, OpenSSL, x264, mtools, sfdisk and the [private 9.1.3 fixture](https://github.com/guilhem/medianav-lab/blob/0267e7dd583c1326ccf948bd272f1a7b927cbef1/docs/appmain.md#reproduce-the-boot). Set `IMAGE` to the local CE kernel and `SIM` to the private simulator directory. Use absolute paths. For the standard private workspace layout, run

```sh
make test-appmain LAB=../medianav-lab \
    IMAGE="$PWD/../medianav-lab/private/NK.bin" SIM="$PWD/../../work/micom/sim"
```

The [test adapter](../tests/emulator.py) points the lab scenario at this repository's build directory. It stages the manager, temporary credentials and the firmware binaries on a disposable disk. It boots twice with the same binaries. Look for `PASS: AppMain boot` on both runs and these additional results from the [audio scenario](audio.md).

1. `PASS: audio commands disabled without the QEMU marker` verifies that the standard overlay stays read-only.
2. `PASS: manager sources, volume, FM steps and late tuner completion` verifies control on a new guest disk with the test marker and a simulated tuner.

A successful Make exit also verifies both overlay files against the binaries used by QEMU. Inspect `build/appmain-*.ppm` and `build/audio-*.ppm` for screenshots. No physical car or phone is involved.

## Component licenses

| Component | License |
| --- | --- |
| Dashboard and Media Nav Android Auto integration | [MIT](../LICENSE) and [upstream MIT](../third_party/medianav-android-auto/LICENSE) |
| RT port, receiver, driver and RT build rules | [GPL-3.0-only](../LICENSES/GPL-3.0-only.txt) |
| [BearSSL](https://bearssl.org/) | MIT |
| [h264bsd](https://github.com/oneam/h264bsd/blob/42bcb5d753ad86d84903354bf3c68423c28adb7b/LICENSE.md) | Apache-2.0 and MIT |
| [Noto Sans bitmap masks](../third_party/font/SOURCE.md) | [SIL Open Font License 1.1](../third_party/font/LICENSE) |

The two compiled files include GPL components. Keep the corresponding sources and upstream notices with any binary distribution. This repository publishes sources only.
