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

The [RT build](../projection/rt.mk) checks both the WinCE port and its core submodule (`89fbfa50ce4685d6793c3234cec4c666046e85ba`), including the public Google root used by the receiver. The audio patch applies to a build copy of the Media Nav Android Auto source.

```sh
git clone https://github.com/guilhem/rt-androidauto-wince.git build/rt-androidauto-wince
git -C build/rt-androidauto-wince checkout --detach 389e112f919488a84b87a60e33794fb902c95e4f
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

The three entries in `out/SHA256SUMS` should report `OK`. The overlay contains the following files in `out/Storage Card/System/`.

| File | Build input |
| --- | --- |
| `AppMain.exe` | `build/rt/AppMain.exe`, the MIPS dashboard |
| `aausb.dll` | `build/rt/rtaausb.dll`, renamed for CE startup |
| `gal-root.pem` | The public Google Automotive Link root from `core/tests/data/gal-root.pem` in the pinned RT checkout |

## Package a private receiver identity

Run `make overlay` first, without credentials. It rejects unexpected files in `out/`. The optional [private packaging step](../tools/private_overlay.py) needs Python 3.10+, [cryptography](https://cryptography.io/en/latest/) 43 or newer and OpenSSL 3 or newer. Run `make test-private-overlay` with the pinned RT checkout to test disposable identities and rejection of the public RT test certificate. Set `PYTHON` to the interpreter path as needed.

Store one multiline **secret** named `MEDIANAV_UNIT_PEM` in a protected CI environment. Supply a receiver identity you are authorized to use. Put one PEM certificate first, followed by its matching unencrypted RSA private key (PKCS#1 or PKCS#8). Preserve the line breaks. Never pass the value on the command line.

Expose the secret only to the final step on a trusted revision. For [GitHub Actions](https://docs.github.com/en/actions/how-tos/write-workflows/choose-what-workflows-do/use-secrets), the step after the public build would be

```yaml
- name: Package private receiver
  env:
    MEDIANAV_UNIT_PEM: ${{ secrets.MEDIANAV_UNIT_PEM }}
  run: make private-overlay
```

Use a fresh workspace for each run. The step checks the public checksums, certificate dates, key match and CE size limits. It rejects the RT test identity and refuses to overwrite an existing `private/overlay/`. It writes exactly the three public files plus `unit.pem` and `unit.key` under `private/overlay/Storage Card/System/`. It omits `phone.pin`. A successful build cannot establish whether a phone accepts the identity.

**Treat the entire private overlay as a secret.** Anyone who can read the image can recover the key. Use a protected delivery channel and destroy the disposable workspace after use. Never run this step on untrusted pull requests or include the private output in logs, caches, public artifacts or releases. Publish only the public files listed above. To rotate the identity, replace the secret and rebuild in a fresh workspace.

## Phone authentication and driving state

The dashboard needs its own local `unit.pem` and `unit.key` beside `AppMain.exe`. These identify the receiver to the phone. Keep both out of Git and distributed overlays. The QEMU tests generate temporary identities. The build never copies a test receiver identity from RT.

[The receiver adapter](../projection/rt_session.c) chooses one way to verify the phone at startup.

| `phone.pin` | What happens |
| --- | --- |
| Absent | RT checks the Google root fingerprint, the phone's certificate chain, dates and organization. The guest needs a correct UTC clock. |
| Exactly 32 readable bytes | Only this raw SHA-256 fingerprint of the phone's leaf certificate is accepted. QEMU uses this mode with its synthetic phone. |
| Any other size, or an error opening or reading the file | Projection initialization fails. |

An authentication failure never switches methods. Check Windows CE time if the log says `certificate expired` or `certificate not yet valid`. These messages can also indicate a certificate outside its validity period.

The phone can subscribe to night mode (type 10) and driving restrictions (type 13). Each new receiver starts with `RTAA_DRIVING_RESTRICTED` (27). RT acknowledges a driving subscription and sends one report. Voice remains available. There is no validated parked signal. Trip averages, zero speed and the parking display never relax restrictions. Any future parked-state provider must return to 27 on missing or ambiguous data.

## Boot in QEMU

Use [MediaNav Lab at d18eb22](https://github.com/guilhem/medianav-lab/tree/d18eb222362c53f45b276e1f396d5074ec3af4ac) and its [private 9.1.3 fixture](https://github.com/guilhem/medianav-lab/blob/d18eb222362c53f45b276e1f396d5074ec3af4ac/docs/appmain.md#reproduce-the-boot). The host needs Python 3.10+, OpenSSL with `x509 -not_before` and `-not_after`, x264, FFmpeg with MP3 and WMA encoding, mtools and sfdisk. Set `IMAGE` to the local CE kernel and `SIM` to the private simulator directory. Use absolute paths. For the standard private workspace layout, run

```sh
make test-appmain LAB=../medianav-lab \
    IMAGE="$PWD/../medianav-lab/private/NK.bin" SIM="$PWD/../../work/micom/sim"
```

[The test adapter](../tests/emulator.py) stages the original manager, the dashboard and temporary credentials on disposable disks. No physical car, hardware USB port or Google-issued phone certificate is involved.

- [Trust checks](../tests/trust.py) reject a self-signed phone with valid dates, expired and future certificates, a mismatched pin, malformed pin files and a missing or substituted root. Without a receiver identity, Android Auto stays disabled while CE can still list USB music.
- [Phone checks](../tests/tuner.py) require a positive subscription acknowledgement and a single value of 27, including after a USB reconnect. The firmware owns this expectation independently of the lab's unrestricted test.
- The first successful projection boot checks that audio commands stay disabled. A separate boot enables [manager controls](audio.md) with a fixture-only marker and checks the simulated tuner and USB playback.

Look for `PASS: driving remains restricted (27) after a USB reconnection` and a successful Make exit. Make compares all three overlay files against their inputs. Inspect `build/appmain-*.ppm`, `build/audio-*.ppm` and `build/feature-*.ppm` for screenshots.

## Component licenses

| Component | License |
| --- | --- |
| Dashboard and Media Nav Android Auto integration | [MIT](../LICENSE) and [upstream MIT](../third_party/medianav-android-auto/LICENSE) |
| RT port, receiver, driver and RT build rules | [GPL-3.0-only](../LICENSES/GPL-3.0-only.txt) |
| [BearSSL](https://bearssl.org/) | MIT |
| [h264bsd](https://github.com/oneam/h264bsd/blob/42bcb5d753ad86d84903354bf3c68423c28adb7b/LICENSE.md) | Apache-2.0 and MIT |
| [Noto Sans bitmap masks](../third_party/font/SOURCE.md) | [SIL Open Font License 1.1](../third_party/font/LICENSE) |

The two compiled files include GPL components. Keep the corresponding sources and upstream notices with any binary distribution. This repository publishes sources only.
