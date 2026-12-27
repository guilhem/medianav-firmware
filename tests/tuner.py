# SPDX-License-Identifier: MIT
"""Simulate the FM tuner on the lab's private MICOM socket."""
from functools import reduce
from operator import xor
from unittest.mock import patch

import appmain
from boot import capture, tap, wait_ticks, wait_uart


class TunerPeer(appmain.Peer):
    # Same framing as the lab peer. Manager 3 also needs a tuner response after ACK.
    def serve(self):
        self.tunes = []
        with self.stream.makefile("rb") as wire:
            while header := wire.read(4):
                if len(header) != 4 or header[0] != 0xaa or header[3] > 64:
                    raise ValueError("Invalid MICOM frame")
                _, route, code, size = header
                body = wire.read(size + 1)
                if len(body) != size + 1 or reduce(xor, header + body):
                    raise ValueError("Invalid MICOM length or checksum")
                data = body[:-1]
                if route & 15 == 5:
                    if size != 4 or code > 64:
                        raise ValueError("Invalid register read")
                    key = f"{route >> 4}:{int.from_bytes(data, 'little')}"
                    value = bytes.fromhex(self.profile["registers"].get(key, ""))
                    self.notify(route | 8, code, value[:code].ljust(code, b"\0"))
                    continue
                self.send(b"\xa6")
                if route == 0x11 and code == 0xff:
                    self.watchdog.set()
                elif route == 0x11 and code == 0:
                    self.boot.set()
                elif route == 0x31 and code == 0x32 and size == 4:
                    khz = int.from_bytes(data, "little")
                    self.tunes.append(khz)
                    if khz != 87550:  # Negative case: acknowledge but withhold completion.
                        self.notify(0x32, 0x40, data)


def check_controls(vm, directory, peer, phone, context):
    boot(vm, directory, peer, phone, context)
    log = directory / "uart.log"
    if not isinstance(peer, TunerPeer):
        for x, y in ((400, 124), (704, 337), (375, 337)):
            tap(vm, x, y)
        wait_ticks(vm, 500)
        if b"LAB AppMain request " in log.read_bytes():
            raise RuntimeError("Manager control enabled without the QEMU marker")
        print("PASS: audio commands disabled without the QEMU marker")
        return

    def state(source, volume, khz, status=0):
        return f"LAB AppMain audio source={source} volume={volume} band=0 khz={khz} status={status}".encode()

    def change(x, y, code, value, expected, label):
        start = log.stat().st_size
        before = capture(vm, directory)
        tap(vm, x, y)
        posted = f"LAB AppMain request w={code:04X}1504 value={value} status=1".encode()
        offset = wait_uart(log, posted, vm=vm, start=start)
        if label == "timeout":
            tap(vm, 704, 337)  # Ignore another command while waiting for the tuner.
        end = wait_uart(log, expected, vm=vm, start=offset)
        if b"LAB AppMain request " in log.read_bytes()[offset:end]:
            raise RuntimeError(f"Overlapping audio requests during {label}")
        wait_ticks(vm, 300)
        after = capture(vm, directory)
        if before == after:
            raise RuntimeError(f"No visible response to {label}")
        (appmain.BUILD / f"audio-{label}.ppm").write_bytes(after)

    wait_uart(log, state(0, 15, 87600), vm=vm)
    change(704, 337, 0x72, 16, state(0, 16, 87600), "louder")
    change(585, 337, 0x72, 15, state(0, 15, 87600), "quieter")
    change(400, 124, 0x64, 1, state(1, 15, 87600), "aux")
    change(655, 124, 0x64, 2, state(2, 15, 87600), "usb")
    change(145, 124, 0x64, 0, state(0, 15, 87600), "fm")
    change(375, 337, 0x6f, 87650, state(0, 15, 87650), "up")
    change(146, 337, 0x6f, 87600, state(0, 15, 87600), "down")
    change(146, 337, 0x6f, 87550, state(0, 15, 87600, -1), "timeout")
    if peer.tunes[-3:] != [87650, 87600, 87550]:
        raise RuntimeError(f"Unexpected tuner requests {peer.tunes}")
    start = log.stat().st_size
    peer.notify(0x32, 0x40, (87550).to_bytes(4, "little"))
    wait_uart(log, state(0, 15, 87550), vm=vm, start=start)
    wait_ticks(vm, 300)
    change(375, 337, 0x6f, 87600, state(0, 15, 87600), "recovered")
    if (appmain.BUILD / "audio-recovered.ppm").read_bytes() != (appmain.BUILD / "audio-fm.ppm").read_bytes():
        raise RuntimeError("Radio screen did not return to the original FM state")
    peer.watchdog.clear()
    if not peer.watchdog.wait(30):
        raise TimeoutError("Manager watchdog missing after tuner timeout")
    print("PASS: manager sources, volume, FM steps and late tuner completion")


boot = appmain.exercise
make_disk = appmain.emmc.from_folders


def audio_disk(directory, root):
    (root / "Storage Card/System/qemu-audio.lab").touch()
    return make_disk(directory, root)


def run(image, sim, directory, controls):
    with patch.object(appmain, "exercise", check_controls):
        if not controls:
            return appmain.run(image, sim, directory)
        with patch.object(appmain, "Peer", TunerPeer), patch.object(appmain.emmc, "from_folders", audio_disk):
            appmain.run(image, sim, directory)
