# MediaNav Firmware

Build and test a French touchscreen dashboard for Media Nav Evolution 9.1.3 in QEMU. The original Windows CE MicomManager starts the replacement `AppMain.exe` and supplies radio, lighting and trip data.

**Emulator only.** This project publishes dashboard sources. You need a private Windows CE fixture to boot them. There is no vehicle installer, full ROM, LG software or receiver identity in the repository.

![Home with Radio FM, Android Auto, the USB connection state and the last manager notification](docs/dashboard.png)

## Test on Linux

You need Git, GNU Make and a C11 compiler. The host checks run without a ROM, a CE toolchain or MediaNav Lab.

```sh
git clone https://github.com/guilhem/medianav-firmware.git
cd medianav-firmware
make test
```

The tests cover the dashboard, radio, trip display, USB player and video color conversion. The last line should be `PASS: all 16,777,216 YUV colours and flat I420 blocks`.

## Build and run the dashboard

Prepare the [cross-compiler and source dependencies](docs/build.md) on x86-64 Linux, then run

```sh
make -j4 overlay
(cd out && sha256sum -c SHA256SUMS)
```

All three files in `out/Storage Card/System/` should report `OK` for the dashboard, USB driver and public Google root. The [QEMU guide](docs/build.md#boot-in-qemu) explains how to supply the private fixture and run `make test-appmain`.

## What to try in QEMU

- **Android Auto** opens on USB connection. Use **Reprendre** to return to projection or **Relancer** after an interrupted session. Unplugging returns to Radio. Navigation runs only on the phone.
- **Radio** shows FM station names and RadioText. Try AM, station search, presets, source selection and mute with the [simulated tuner](docs/audio.md). Manager controls require a test marker on the disposable guest disk.
- **Médias** shows phone playback and call status or [plays audio from a USB stick](docs/audio.md#usb-music).
- **Réglages** includes sound, radio options, theme, clock, trip data and Eco scores. Automatic night mode follows the lights.

![Radio with a simulated RDS station at 103.2 MHz, RadioText and head unit volume controls](docs/radio.png)

The simulated phone uses a temporary certificate pin. Without a pin, RT verifies the phone against the Google root. The dashboard always reports restricted driving until a reliable parked signal is available. See [authentication and driving state](docs/build.md#phone-authentication-and-driving-state) for the exact behavior.

## Work on the firmware

| Area | Source |
| --- | --- |
| Home, radio, settings, media and rendering | [app](app) |
| AppMain window, manager notifications and USB lifecycle | [platform/wince](platform/wince) |
| Tuner, RDS and read-only trip data | [radio](radio) |
| USB track list and format checks | [media](media) |
| Android Auto sessions, audio and video | [projection](projection) and [CE audio patch](third_party/medianav-android-auto/ce-audio.patch) |

[MediaNav Lab](https://github.com/guilhem/medianav-lab/tree/d18eb222362c53f45b276e1f396d5074ec3af4ac) supplies the emulator and the [manager interface notes](https://github.com/guilhem/medianav-lab/blob/d18eb222362c53f45b276e1f396d5074ec3af4ac/docs/appmain.md). The receiver and Au1300 driver are maintained in [rt-androidauto-wince](https://github.com/guilhem/rt-androidauto-wince).

## Licensing

Original dashboard code uses the [MIT license](LICENSE). The RT build rules and linked RT components use [GPL-3.0-only](LICENSES/GPL-3.0-only.txt). See the [dependency list](docs/build.md#component-licenses) before redistributing a build.
