# MediaNav Firmware

This repository contains the Windows CE dashboard sources for Media Nav Evolution 9.1.3. It builds a replacement `AppMain.exe` and the USB driver used for wired Android Auto. The original MicomManager starts the dashboard and supplies the radio and lighting state.

**Emulator only.** The build produces two application files. A complete ROM, LG components, credentials and a vehicle installer are outside this repository.

![The French dashboard running in QEMU with FM radio, Android Auto, 22 degrees Celsius and the automatic night theme](docs/dashboard.png)

With the simulated phone, connecting USB starts projection. Disconnecting returns to the Radio screen. The dashboard follows the headlights and forwards day and night changes to the phone.

## Test the sources on Linux

You need Git, GNU Make and a C11 compiler. The host tests run without a ROM, a CE toolchain or MediaNav Lab.

```sh
git clone https://github.com/guilhem/medianav-firmware.git
cd medianav-firmware
make test
```

The dashboard and radio checks exit silently on success. The final test prints `PASS: all 16,777,216 YUV colours and flat I420 blocks`.

## Build for Windows CE

Prepare the [cross-compiler and source dependencies](docs/build.md) on x86-64 Linux, then run

```sh
make -j4 overlay
(cd out && sha256sum -c SHA256SUMS)
```

Both files under `out/Storage Card/System/` should report `OK`. The [optional QEMU check](docs/build.md#boot-in-qemu) exercises these binaries with the private simulator and a separate MediaNav Lab checkout.

## Try the radio in QEMU

The second [QEMU boot](docs/build.md#boot-in-qemu) opens **Radio**, taps **FM**, **AUX** and **USB**, changes the head unit volume and tunes FM in 50 kHz steps. The first boot checks that the default overlay keeps these controls disabled.

![The Radio screen in QEMU showing FM at 87.65 MHz and volume 15 of 31](docs/radio.png)

The dashboard displays [the values reported by MicomManager](docs/audio.md). RDS stays read-only. USB selects the manager's media input. Android Auto keeps its own volume control. The emulator checks manager state and simulated tuning without testing speaker output.

## Work on the firmware

| Area | Source |
| --- | --- |
| Home screen, touch controls and rendering | [app](app) |
| AppMain window, manager notifications and USB lifecycle | [platform/wince](platform/wince) |
| Tuner, RDS and shared-memory flags | [radio](radio) |
| Android Auto session, audio integration and video | [projection](projection) and [CE audio patch](third_party/medianav-android-auto/ce-audio.patch) |

Development of the dashboard continues here from [MediaNav Lab at 0267e7d](https://github.com/guilhem/medianav-lab/tree/0267e7dd583c1326ccf948bd272f1a7b927cbef1). The lab provides the emulator and the [manager interface notes](https://github.com/guilhem/medianav-lab/blob/0267e7dd583c1326ccf948bd272f1a7b927cbef1/docs/appmain.md). The receiver and Au1300 driver are maintained in [rt-androidauto-wince](https://github.com/guilhem/rt-androidauto-wince).

## Licensing

Original dashboard code uses the [MIT license](LICENSE). The RT build rules and linked RT components use [GPL-3.0-only](LICENSES/GPL-3.0-only.txt). See the [dependency list](docs/build.md#component-licenses) before redistributing a build.
