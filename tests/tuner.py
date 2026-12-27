# SPDX-License-Identifier: MIT
"""Simulate FM/AM stations and physical buttons on the local MICOM socket."""
from contextlib import contextmanager
from functools import partial, reduce
from operator import xor
from unittest.mock import patch

import appmain
import usb_music
from trust import stage_root
from dashboard_phone import DashboardPhone, check_phone
from aa_phone import SENSOR, fields
from aoa_peer import Phone
from boot import capture, rpc, tap, wait_ticks, wait_uart


class TunerPeer(appmain.Peer):
    def __init__(self, stream, profile):
        super().__init__(stream, profile)
        self.tunes = []
        self.seeks = []
        self.cancelled = False
        self.list_reads = set()
        registers = self.profile["registers"]
        config = bytearray.fromhex(registers["13:34"])
        config[0x2b] = 4  # Rear parking display, no video capture required.
        registers["13:34"] = config.hex()
        registers["4:21"] = b"Essai de la radio RDS.".hex()
        registers["4:22"] = b"Meteo en ville, circulation fluide.".hex()
        for i, (name, khz) in enumerate([(b"RIVAGE", 103200), (b"AURORE", 94700), (b"JARDIN", 88600)]):
            registers[f"3:{0x20+i}"] = khz.to_bytes(4, "little").hex()
            registers[f"3:{0x60+i}"] = name.hex()

    # Same framing as the lab peer. Manager 3 also needs a tuner response after ACK.
    def serve(self):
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
                    address = int.from_bytes(data, "little")
                    if route == 0x35 and 0x20 <= address < 0x20 + 36:
                        self.list_reads.add(address)
                    key = f"{route >> 4}:{address}"
                    value = bytes.fromhex(self.profile["registers"].get(key, ""))
                    self.notify(route | 8, code, value[:code].ljust(code, b"\0"))
                    continue
                if route == 0x11 and code in (0x0d, 0x0e, *range(0x30, 0x36)):
                    raise RuntimeError("Unexpected vehicle command")
                self.send(b"\xa6")
                if route == 0x11 and code == 0xff:
                    self.watchdog.set()
                elif route == 0x11 and code == 0:
                    self.boot.set()
                elif route == 0x31 and code in (0x32, 0x33, 0x34) and size == 4:
                    khz = int.from_bytes(data, "little")
                    self.tunes.append(khz)
                    if khz != 87550:  # Negative case: acknowledge but withhold completion.
                        self.profile["registers"]["3:16"] = data.hex()
                        self.notify(0x32, 0x40, data)
                elif route == 0x31 and (code, size) in ((1, 20), (2, 40)):
                    up = data[15 if code == 1 else 30]
                    self.seeks.append((code, up))
                    fm = code == 1 and data[14] == 4
                    khz = (103200 if up else 94700) if fm else (999 if up else 900)
                    frequency = khz.to_bytes(4, "little")
                    self.profile["registers"]["3:16"] = frequency.hex()
                    self.notify(0x32, 0x43, frequency)
                elif route == 0x31 and (code, size) in ((5, 20), (6, 40)):
                    self.notify(0x32, 0x49, b"\x05")
                elif route == 0x31 and code == 0xf5 and not size:
                    self.cancelled = True


class ReconnectPhone(Phone):
    @contextmanager
    def guest(self, command, directory, stream, *peers):
        with Phone("replug") as self.replug:
            with super().guest(command, directory, stream, *peers, self.replug) as vm:
                yield vm


def check_controls(vm, directory, peer, phone, context):
    def check_keys(session, enabled, subscribe=False):
        # The dashboard advertises lights and driving restrictions. The lab expects unrestricted driving.
        if subscribe:
            session.open_channel(SENSOR)
            session.send(SENSOR, 0x8001, b"\x08\x0a\x10\x64")
            if fields(session.expect(SENSOR, 0x8002)).get(1) != 0:
                raise RuntimeError("The head unit rejected the night sensor")
        night(session, enabled)
        if subscribe:
            session.send(SENSOR, 0x8001, b"\x08\x0d\x10\x64")
            if fields(session.expect(SENSOR, 0x8002)).get(1) != 0:
                raise RuntimeError("The head unit rejected the driving sensor")
            report = fields(session.expect(SENSOR, 0x8003))
            if fields(report.get(13, b"")).get(1) != 27:
                raise RuntimeError("Expected restricted driving (27)")
            session.ping()  # A duplicate sensor event before the reply fails the exchange.
            print("PASS: driving subscription acknowledged, one restricted report (27)", flush=True)
        elif not enabled and isinstance(peer, TunerPeer):
            check_phone(vm, directory, peer, session)

    def reconnect():
        start = log.stat().st_size
        rpc(vm, "device_add", **phone.replug.device())
        wait_uart(log, b"LAB projection session start", start=start, timeout=60, vm=vm)
        session = DashboardPhone(phone.replug, context)
        session.connect()
        check_keys(session, False, subscribe=True)
        rpc(vm, "device_del", id="peer")
        end = wait_uart(log, session.detached, start=start, vm=vm)
        wait_uart(log, b"LAB AAU attach peer", start=end, timeout=30, vm=vm)
        print("PASS: driving remains restricted (27) after a USB reconnection")

    night = appmain.expect_night
    with patch.object(appmain, "expect_night", check_keys), patch.object(appmain, "Session", DashboardPhone):
        boot(vm, directory, peer, phone, context)
    log = directory / "uart.log"
    if not isinstance(peer, TunerPeer):
        for x, y in ((294, 117), (704, 337), (431, 337)):
            tap(vm, x, y)
        wait_ticks(vm, 500)
        if b"LAB AppMain request " in log.read_bytes():
            raise RuntimeError("Manager control enabled without the QEMU marker")
        print("PASS: audio commands disabled without the QEMU marker")
        reconnect()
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
    change(294, 117, 0x64, 1, state(1, 15, 87600), "aux")
    change(404, 117, 0x64, 2, state(2, 15, 87600), "usb")
    change(74, 117, 0x64, 0, state(0, 15, 87600), "fm")
    change(431, 337, 0x6f, 87650, state(0, 15, 87650), "up")
    change(92, 337, 0x6f, 87600, state(0, 15, 87600), "down")
    change(92, 337, 0x6f, 87550, state(0, 15, 87600, -1), "timeout")
    if peer.tunes[-3:] != [87650, 87600, 87550]:
        raise RuntimeError(f"Unexpected tuner requests {peer.tunes}")
    start = log.stat().st_size
    peer.notify(0x32, 0x40, (87550).to_bytes(4, "little"))
    wait_uart(log, state(0, 15, 87550), vm=vm, start=start)
    wait_ticks(vm, 300)
    change(431, 337, 0x6f, 87600, state(0, 15, 87600), "recovered")
    # The clock in the top bar can advance during this check.
    body = 800 * 3 * (480 - 80)
    if (appmain.BUILD / "audio-recovered.ppm").read_bytes()[-body:] != (appmain.BUILD / "audio-fm.ppm").read_bytes()[-body:]:
        raise RuntimeError("Radio screen did not return to the original FM state")
    features(vm, directory, peer, phone, context)
    usb_music.exercise(vm, directory, peer)
    reconnect()  # Plug in as soon as the player lets go, without a phone mode-switch delay.
    peer.watchdog.clear()
    if not peer.watchdog.wait(30):
        raise TimeoutError("Manager watchdog missing after tuner timeout")
    print("PASS: manager sources, volume, FM steps and late tuner completion")


boot = appmain.exercise
make_disk = appmain.emmc.from_folders


def audio_disk(directory, root):
    stage_root(root / "Storage Card/System")
    (root / "Storage Card/System/qemu-audio.lab").touch()
    return make_disk(directory, root)


def run(image, sim, directory, controls):
    with patch.object(appmain, "exercise", check_controls), patch.object(appmain, "Phone", ReconnectPhone):
        if not controls:
            return appmain.run(image, sim, directory)
        wav = directory / "output.wav"
        command = partial(appmain.board_command, audio="wav,path=" + str(wav).replace(",", ",,"))
        with (patch.object(appmain, "Peer", TunerPeer), patch.object(appmain.emmc, "from_folders", audio_disk),
              patch.object(appmain, "board_command", command)):
            appmain.run(image, sim, directory)
        usb_music.check_output(wav)


def features(vm, directory, peer, phone, context):
    log = directory / "uart.log"

    def record(label):
        wait_ticks(vm, 370)
        image = capture(vm, directory)
        (appmain.BUILD / f"feature-{label}.ppm").write_bytes(image)
        return image[-800 * 3 * 400:]

    def act(event, expected=None, *, key=False):
        start = log.stat().st_size
        if key:
            peer.notify(2, 0x20, bytes([event]))
        elif len(event) == 2:
            tap(vm, *event)
        else:
            peer.notify(*event)
        if expected:
            wait_uart(log, expected, vm=vm, start=start)
        wait_ticks(vm, 340)
        return log.read_bytes()[start:]

    def key(raw, expected):
        return act(raw, expected, key=True)

    def visit(x, y):
        act((684, 424))
        act((x, y))

    for raw, expected in ((2, b"volume=16"), (3, b"volume=15"), (6, b"00740300 l=00000001"),
                          (6, b"00740300 l=00000000")):
        if b"LAB AppMain request " in key(raw, expected):
            raise RuntimeError("AppMain repeated a volume or mute action already handled by MicomManager")
    act((690, 226), b"volume=0 band=0 khz=87600 status=0")
    act((690, 226), b"volume=15 band=0 khz=87600 status=0")
    key(11, b"khz=103200 status=0")
    act((0x32, 0x55, b"RIVAGE  "), b"ps=1 text=0")
    act((0x32, 0x57, b"\0"), b"ps=1 text=1")
    rds = record("rds")
    act((0x32, 0x57, b"\x01"), b"ps=1 text=1")
    if record("text") == rds:
        raise RuntimeError("Second RadioText page was not visible")
    act((0x32, 0x59, b""), b"ps=0 text=0")
    act((540, 112))
    act((650, 114))
    act((80, 175), b"tuner preset=0")
    record("presets")
    act((70, 110))
    key(10, b"khz=94700 status=0")
    act((540, 112))
    act((80, 175), b"khz=103200 status=0")
    if peer.seeks != [(1, 1), (1, 0)]:
        raise RuntimeError(f"Unexpected seeks {peer.seeks}")
    print("PASS: physical volume and mute, steering keys, RDS updates, preset store and recall")

    key(7, b"00750300 l=00000005")
    act((552, 112), b"scan=1 progress=5")
    act((0x32, 0x44, (103200).to_bytes(4, "little")), b"khz=88600 status=0")
    if len(peer.list_reads) != 36:
        raise RuntimeError("Manager did not read all scan slots")
    record("stations")
    act((371, 194), b"khz=94700 status=0")
    act((700, 117))
    act((552, 112), b"scan=1 progress=5")
    act((552, 112), b"scan=0 progress=0")
    if not peer.cancelled:
        raise RuntimeError("No scan cancellation at the tuner")
    act((86, 110))
    key(8, b"band=1 khz=900 status=0")
    act((431, 337), b"band=1 khz=901 status=0")
    act((320, 335), b"band=1 khz=999 status=0")
    record("am")
    act((290, 110), b"source=1 volume=15 band=1 khz=999 status=0")
    act((75, 115), b"source=0 volume=15 band=0 khz=94700 status=0")
    if peer.seeks[-1] != (2, 1):
        raise RuntimeError("Expected a multi-range AM seek")
    print("PASS: station list, scan and cancellation, AM tuning and AUX to FM handoff")

    for column, changes in [(113, (1, 2, 0)), (304, (3, 4, 5)), (495, (6, 7, 8))]:
        visit(column, 159)
        for row, index in enumerate(changes):
            values = [0, 128, 128, 128, 128, 128, 1, 0, 1]
            original = values[index]
            for value in (1 - original if index >= 6 else original + 1, original):
                values[index] = value
                tones = ",".join(map(str, values[1:6]))
                options = ",".join(map(str, values[6:]))
                expected = f"settings auto={values[0]} tone={tones} rds={options}".encode()
                x = 660 if index >= 6 else 488 if value == original else 712
                act((x, 178 + 82 * row), expected)
        record(f"settings-{column}")
    print("PASS: audio, tone, RDS, traffic and regional setting readback")

    visit(304, 309)
    trip = (63 << 48) | (12345 << 31) | (777 << 16) | (482 << 4)
    act((0x12, 0x82, trip.to_bytes(8, "big")), b"trip distance=12345 avg=63 total=777 speed=482")
    record("trip")
    act((676, 112))
    # Supply scores before the simulated trip starts. Waiting until after
    # movement would include the initial zeros in the manager's average.
    peer.notify(0x12, 0x83, bytes([160, 140, 120, 5]))
    act((0x12, 0x80, (5000).to_bytes(2, "big")), b"score=75")
    record("eco")
    act((676, 112))
    act((0x12, 0x82, bytes.fromhex("7fff00007ffffff0")), b"trip distance=-1 avg=-1 total=-1 speed=-1")
    act((306, 424))
    key(0, b"00700300 l=00000000")
    record("standby")
    if b"LAB AppMain request " in key(11, None):
        raise RuntimeError("A station was requested during standby")
    key(0, b"00710300 l=00000000")
    print("PASS: trip, Eco, missing data and physical standby/wake")

    previous = record("before-parking")
    for mode in (0xa0, 0):
        visible = 1 if mode else 0
        data = bytes([0, 8, 0, 0, 0, mode, 0, 0])
        messages = act((0x12, 0x8b, data), f"camera visible={visible}".encode())
        if f"006F0300 l={visible:08X}".encode() not in messages:
            raise RuntimeError("Missing parking notification")
        if mode and b"LAB AppMain request " in key(11, None):
            raise RuntimeError("Dashboard changed station during parking display")
    if record("after-parking") != previous:
        raise RuntimeError("Radio screen was not restored after parking")
    print("PASS: original parking window became visible and released the radio")
