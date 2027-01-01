# Media Nav Firmware

Media Nav Firmware is a replacement dashboard for Renault and Dacia Media Nav Evolution 9.1.3. It brings radio, USB music, Bluetooth calls and wired Android Auto together in a Windows CE emulator. A separate temporary preview keeps the LG interface running.

**For a real head unit, keep LG in place.** Use the browser demo without connecting anything to the vehicle. See the [owner checklist for updates, power loss and a blank screen](docs/9.1.3-safety.md).

**[Try the live demo](https://medianav-clio.ultimex.chatgpt.site)** · [Identify a ZIP](#identify-a-zip) · [Run the tests](#run-the-firmware-tests-on-linux) · [Emulator guide](https://github.com/guilhem/medianav-lab/tree/main/docs/firmware)

[![Open the demo. The home screen shows FM radio, Android Auto and a vehicle status strip.](assets/readme/dashboard.png)](https://medianav-clio.ultimex.chatgpt.site)

*The 800 × 480 home screen running in QEMU with simulated vehicle data.*

## Choose the dashboard language

The dashboard starts in French. Tap **Réglages** at the bottom right, then choose **Français**, **English**, **Español**, **Italiano** or **Deutsch** in the top row. Labels change immediately. The full lab dashboard remembers your choice after a restart. The preview and public overlay keep it for the session.

Android Auto uses the phone's language. Station names and track titles stay as supplied by the source.

## Try it in your browser

Open the demo and tap **Véhicule → Éco-conduite** to see a sample driving score. Switch between **Jour** and **Nuit**, then select **Titres USB** from the **Situation** menu to browse tracks. The browser uses simulated data and plays no audio.

In the emulator, connecting the simulated phone opens Android Auto. Disconnecting it brings you back to the radio. Navigation comes from the phone. The dashboard can follow the headlights to switch themes automatically.

## Identify a ZIP

> [!WARNING]
> **Keep both ZIPs off the vehicle.** An interrupted installation can leave a black screen. In a simulated fault, `Restore.exe` reported success while making part of the Windows CE startup file unreadable. [Read the alpha safety notice](docs/9.1.3-alpha-notice.md) before any recovery attempt. Never copy an overlay onto the radio's system partition.

**The [first alpha](https://github.com/guilhem/medianav-firmware/releases/tag/v0.1.0-alpha.1) contains `Install.exe` and `Restore.exe`.** The [preview releases](https://github.com/guilhem/medianav-firmware/releases) reuse both ZIP filenames. Neither ZIP installs the [permanent dashboard](docs/9.1.3-install.md). Check the contents before testing on a disposable emulator disk.

| Preview package | Use in the emulator |
| --- | --- |
| **Update** · `medianav-9.1.3.zip` | `Update.exe` opens a temporary preview beside LG. `RestoreLG.exe` asks the matching preview to close and checks five LG files. No receiver key or USB driver. |
| **Full** · `medianav-9.1.3-full.zip` | The same preview, an unchanged LG system tree and a separate `Lab/` payload for full dashboard tests. The test package contains a recoverable public test key. |

The [launcher](platform/wince/setup.c) and its window run from the same virtual USB file. They leave the LG startup files in place and create no session file. LG keeps control of the radio, Bluetooth and USB. The preview displays shared radio and vehicle data. Android Auto and saved preferences are available only in the full lab tests.

Tap **LG** at the top right to return. The [session watchdog](platform/wince/session.c) requests a stop after 30 seconds, including confirmation, even when the preview keeps drawing but ignores touch. This requires a working clock and operating system. If Windows CE cannot stop a frozen preview, the launcher or watchdog can try once to bring LG forward after the reversing camera clears. The screen may stay blocked. After a simulated power cut, the original LG startup path remains selected.

**No disk repair.** [RestoreLG](platform/wince/restore.c) reports the stop and the file checks separately. It cannot repair an earlier installation or confirm that the filesystem is sound. Older local kits with `Try.exe` used a temporary copy and lack these safeguards. Neither ZIP is an `upgrade.lgu` or a device backup.

## Run the firmware tests on Linux

Install Git, GNU Make and GCC or Clang with C11 support. Clone the two repositories side by side and run the host checks from the lab checkout.

```sh
git clone https://github.com/guilhem/medianav-firmware.git
git clone https://github.com/guilhem/medianav-lab.git
cd medianav-lab
make test-firmware
```

The suite checks touch controls, radio, stored preferences and USB media without a Windows CE image or cross-compiler. A successful run ends with `PASS: all 16,777,216 YUV colours and flat I420 blocks`.

## Build or boot the dashboard

On x86-64 Linux, follow the [toolchain and dependency setup](https://github.com/guilhem/medianav-lab/blob/main/docs/firmware/build.md#prepare-the-toolchain), then run these commands from the firmware checkout.

```sh
make overlay
(cd out && sha256sum -c SHA256SUMS)
```

For a disposable emulator disk, expect three `OK` results for `AppMain.exe`, `aausb.dll` and `gal-root.pem`. This public overlay omits LG binaries and receiver credentials. It disables audio and Bluetooth commands to the original services and keeps preferences only until the dashboard closes.

To exercise the original services, follow the [QEMU guide](https://github.com/guilhem/medianav-lab/blob/main/docs/firmware/build.md#boot-in-qemu). The lab builds a separate test executable and needs a private Windows CE image and MICOM simulator. The [RT receiver](https://github.com/guilhem/rt-androidauto) and [Windows CE transport and USB driver](https://github.com/guilhem/rt-androidauto-wince) handle the phone connection.

The original dashboard source is [MIT licensed](LICENSE). The linked RT components use [GPL-3.0-only](LICENSES/GPL-3.0-only.txt). See the [component licenses](https://github.com/guilhem/medianav-lab/blob/main/docs/firmware/build.md#component-licenses) before redistributing binaries.
