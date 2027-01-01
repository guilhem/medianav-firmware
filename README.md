# Media Nav Firmware

Media Nav Firmware is a replacement dashboard for Renault and Dacia Media Nav Evolution 9.1.3. It runs from internal storage after installation, leaving the USB port available. The public build omits Android Auto receiver credentials.

**[Download the install and restore kits](https://github.com/guilhem/medianav-firmware/releases)** and read the [installation guide](docs/9.1.3-install.md) first. Hardware recovery remains unverified. A power cut during startup file replacement can leave a black screen.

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

Keep both ZIPs from the same release with their `SHA256SUMS`. Run `sha256sum -c SHA256SUMS` in the download directory and check that both report `OK`.

| Archive | Purpose |
| --- | --- |
| `medianav-9.1.3-install.zip` | Install the permanent dashboard or apply a compatible signed update. |
| `medianav-9.1.3-restore.zip` | Bring back the original LG interface. This requires a readable LG copy and working storage. |

The old Update and Full archives are test fixtures. Avoid the [first alpha's installer and recovery tool](docs/9.1.3-alpha-notice.md). Neither the old previews nor a restore stick can recover a full device backup.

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
