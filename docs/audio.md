# Radio and media in QEMU

Run [the Windows CE scenario](build.md#boot-in-qemu) with the original 9.1.3 MicomManager. The [tuner test](../tests/tuner.py) creates `qemu-audio.lab` beside AppMain on a disposable disk. Only this fixture enables manager commands. The marker is a test switch and provides no hardware detection. Keep the overlay in the emulator.

## Radio and settings

- **Radio FM** opens the radio. **FM**, **AM**, **AUX** and **USB** select the input. After projection ends, the dashboard returns to Radio and requests FM if the manager reports no active source. Existing AUX or USB selections survive this return.
- **−** and **+** step through 87.50–108.00 MHz in 50 kHz increments. **<<** and **>>** seek a station. The manager handles AM stepping and seeking across its two ranges.
- **Mémoires** shows 12 presets per band. Tap **Mémoriser**, then a slot to store the current station. Tap a saved slot to recall it.
- **Liste** shows up to 36 scan results. Tap **Actualiser** to scan or **Arrêter** to cancel. FM names and RadioText come from manager updates.
- **Volume du poste** adjusts the manager level from 0 to 31. **Couper** writes zero. **Rétablir** recalls the last nonzero level. MicomManager handles physical volume, mute and power keys.
- **Réglages** exposes automatic volume, fader, balance, bass, midrange, treble, RDS, traffic announcements and regional mode. The tests verify manager readback. They cannot establish reception quality or amplifier response.

While **En cours...** is visible the dashboard waits for confirmation. **Non confirmé** appears after 2.5 seconds, or 10 seconds for a seek. Another tap is then possible. A late matching update clears the warning. No automatic retry is sent.

## Android Auto

When the connected phone releases video focus, **Médias** displays the reported track, artist, playback, battery and call status. Available actions depend on the keys the phone binds. **Navigation** sends the phone's navigation key and returns video focus. **Reprendre** returns to the current projected app. Phone output gain is separate from the manager volume.

While the phone is on screen, the steering wheel's previous and next keys seek radio stations if the tuner is active and the phone reports no playback. Otherwise, they control phone media when the phone has bound those keys.

![Phone media with playback controls, reported battery and a button to resume projection](phone.png)

**Réglages → Système** reports detection of the original Bluetooth service. This does not indicate a paired or connected phone. Android Auto call status comes from the projected session. Native Bluetooth pairing, hands-free audio and contacts still need verification.

## USB music

Connect a simulated stick instead of a phone. Under **Médias**, use **Titres** to select a track or **Lecture** to start. The player lists up to 128 MP3, WAV and WMA files at the root of `\MD`. It waits for the manager to confirm the USB input before playback. **Actualiser** rescans a stopped player. If the mount appears before its files, the player retries an empty listing after two seconds.

Switching sources or entering standby pauses USB playback. Selecting USB again or waking the radio resumes the track if it was playing. A manual pause stays in effect.

Removing the stick stops playback even if Windows CE keeps its folder open. Once the track list clears, you can plug in a phone. The [reconnection test](../tests/tuner.py) does this immediately and checks that Android Auto reports the driving restrictions again.

![CE playing the synthetic WMA track with repeat and shuffle enabled](usb.png)

[The USB test](../tests/usb_music.py) generates three stereo tones, navigates with touch and steering controls and checks pause, repeat, shuffle, file rejection, source changes and removal. It measures the 500, 750 and 1000 Hz tones with opposite channel polarities in QEMU's captured audio and verifies that the stick remains unchanged. The [format probe](../media/format.c) screens headers before Windows CE DirectShow opens a file. Decoder support still depends on the guest image.

## Manager interface

[AppMain](../platform/wince/micom_radio.c) posts message `0x8064` to the `MGRMCM` window. The high word of `wParam` is the code. The low word is `0x1504` for scalar requests in `lParam`, or `0x1500` for requests without a payload. [The command builder](../app/audio.c) limits the available operations. AppMain samples a read-only view of `MgrMcmShm` every 200 ms and on touch. A successful post only means the message was queued.

| Operation | Code | Payload | Manager state |
| --- | --- | --- | --- |
| Window ready for steering keys | `0xB7` | None | Key notifications |
| Source | `0x64` | 0 radio, 1 AUX, 2 USB | `0xAEC`, 9 means none |
| Band | `0x65` | 0 FM, 1 AM | `0x004` |
| Seek or AM step | `0x6A`, `0x6B` | 0 up, 1 down | Frequency at `0x008` |
| Start or cancel scan | `0x6D`, `0x6E` | None | Scan state and progress at `0xAE7–0xAE8` |
| Tune FM or recall | `0x6F` | kHz or slot 0–47 | Frequency and selection at `0xA93–0xA94` |
| Store preset | `0x70` | Slot 0–11 | Preset index and name in the band table |
| Main volume | `0x72` | 0–31 | `0xAEE` |
| Auto volume, fader, balance, bass, midrange, treble | `0x77–0x7C` | 0–5 for auto volume, 123–133 for other settings | `0xAF3–0xAF8` |
| RDS, traffic, regional | `0x81–0x83` | 0 or 1 | `0xA8C–0xA8E` |

The fixture emulates the tuner's completion and RDS notifications over a local socket. At 87.55 MHz it deliberately withholds completion to check the timeout and late recovery. Inspect `build/audio-timeout.ppm` and `build/audio-recovered.ppm`. AppMain sends no serial commands and never writes shared memory.
