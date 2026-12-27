# Radio and head unit volume in QEMU

Run the [two-boot scenario](build.md#boot-in-qemu) with the original Media Nav Evolution 9.1.3 MicomManager. Only the second disposable guest disk contains the `qemu-audio.lab` marker beside AppMain. The dashboard checks it at startup. This file is a test switch, not a hardware detector. Keep the overlay in the emulator.

## Using the controls

- **Radio FM** on Home and the **Radio** tab request FM. On Android Auto disconnect, entering the Radio page requests FM if the manager has no source selected. An active AUX or USB selection survives this return. If Radio was already open behind projection and the source was lost, tap **FM** to select it again.
- **FM**, **AUX** and **USB** select the manager input. USB refers to media playback. Choosing it does not start Android Auto or provide a media player.
- **Fréquence − / +** steps through 87.50–108.00 MHz in 50 kHz increments, wrapping at either end. The buttons require a valid FM frequency. RDS station names and text come from the manager when available.
- **Volume du poste** adjusts the manager's main preset between 0 and 31. Applying a volume change can clear mute. Phone volume remains separate.

During **En cours...** the buttons ignore further commands. The screen uses the last observed values. After 2.5 seconds without a matching update it shows **Non confirmé** and allows another tap. A late matching update clears the warning. There is no automatic retry.

## Manager interface

[AppMain](../platform/wince/micom_radio.c) posts message `0x8064` to the `MGRMCM` window with `wParam = (code << 16) | 0x1504` and a scalar in `lParam`. [The request builder](../app/audio.c) limits the available operations. AppMain samples a read-only view of `MgrMcmShm` every 200 ms and on touch. A successful post only means the message was queued.

| Operation | Code | Value | Manager state |
| --- | --- | --- | --- |
| Source | `0x64` | 0 radio, 1 AUX, 2 USB | Byte at `0xAEC`, 9 means none |
| Return from AM to FM | `0x65` | 0 | Band byte at `0x004` |
| Tune FM | `0x6F` | Target in kHz | Little-endian 32-bit frequency at `0x008` |
| Main volume | `0x72` | 0–31 | Byte at `0xAEE` |

The source and volume fields can change before the manager applies an audio route or amplifier level. They establish the manager's selection only. Host tests cover returning to FM from AM while radio is selected. The QEMU scenario starts in FM. Switching from AUX or USB with AM remembered requires two posts and remains unverified.

## What the simulator checks

[The tuner fixture](../tests/tuner.py) uses the lab's local socket. It observes a manager request on route `0x31`, code `0x32`, acknowledges it, then sends a tune completion on route `0x32`, code `0x40` with the same four-byte frequency. AppMain never writes to the serial interface or shared memory.

The test checks volume 15 → 16 → 15, FM → AUX → USB → FM and 87.60 → 87.65 → 87.60 MHz. For 87.55 MHz it delays completion, checks that a second tap sends nothing and verifies the timeout at 87.60 MHz. It then releases the completion, tunes back to 87.60 MHz, compares the screen with the original FM screen and checks the manager watchdog. See `build/audio-timeout.ppm` and `build/audio-recovered.ppm`.
