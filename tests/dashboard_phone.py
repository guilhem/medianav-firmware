# SPDX-License-Identifier: MIT
"""Firmware checks on top of the lab's simulated phone and service discovery."""
import appmain
from aa_phone import CONTROL, PHONE_KEYS, PLAYBACK, SENSOR, Session, _pairs, fields
from boot import button, capture, release, tap, wait_ticks, wait_uart
from projection import test_touch

PHONE = 10


class DashboardPhone(Session):
    def expect(self, channel, msg_id, *args, **kwargs):
        data = super().expect(channel, msg_id, *args, **kwargs)
        if (channel, msg_id) == (CONTROL, 6):
            # The lab checks the exact set of eight base services. Check the
            # extra phone-status channel separately, then give it the base set.
            services = [value for n, value in _pairs(data) if n == 1]
            sensors = [fields(service).get(2, b"") for service in services if fields(service).get(1) == SENSOR]
            if len(sensors) != 1 or sorted(fields(v)[1] for n, v in _pairs(sensors[0]) if n == 1) != [10, 13]:
                raise RuntimeError("Expected only night and driving sensors")
            extra = [value for value in services if fields(value).get(1) == PHONE]
            if len(extra) != 1 or fields(extra[0]) != {1: PHONE, 10: b""}:
                raise RuntimeError("Missing or invalid phone status service")
            data = data.replace(bytes([10, len(extra[0])]) + extra[0], b"", 1)
        return data


def check_phone(vm, directory, peer, session):
    log = directory / "uart.log"
    button(vm, (410, 245))
    action, x, y = session.read_touch()
    if action != 0:
        raise RuntimeError("Expected a touch down before standby")
    peer.notify(2, 0x20, b"\x00")
    wait_uart(log, b"00700300 l=00000000", vm=vm)
    if session.read_touch() != (1, x, y):
        raise RuntimeError("Standby did not release the projected touch")
    release(vm)
    peer.notify(2, 0x20, b"\x00")
    wait_uart(log, b"00710300 l=00000000", vm=vm)
    wait_ticks(vm, 300)
    test_touch(vm, session, 340, 220)
    print("PASS: standby releases a held touch and projection accepts a new gesture", flush=True)
    session.bind_keys(PHONE_KEYS)
    wait_uart(log, b"LAB projection bindings=15", vm=vm)
    for raw, code in ((11, 87), (10, 88)):
        peer.notify(2, 0x20, bytes([raw]))
        session.expect_key(code)
    print("PASS: projected steering keys reach the phone with press and release", flush=True)

    def screen(name):
        session.ping()
        wait_ticks(vm, 340)
        frame = capture(vm, directory)
        (appmain.BUILD / f"feature-{name}.ppm").write_bytes(frame)
        return frame.split(b"\n", 3)[3]

    session.open_channel(PLAYBACK)
    session.open_channel(PHONE)
    session.focus(False)
    wait_ticks(vm, 280)
    tap(vm, 490, 424)
    session.send(PLAYBACK, 0x8001, b"\x08\x02")
    blank = screen("no-metadata")
    session.send(PLAYBACK, 0x8003, b"\x0a\x0cStudio matin\x12\x0cRadio Rivage")
    session.send(CONTROL, 23, b"\x08\x4e")
    track = screen("phone")
    session.send(PHONE, 0x8001, b"\x0a\x04\x08\x04\x10\x00")
    call = screen("incoming")
    row = 800 * 3
    if blank[170 * row:230 * row] == track[170 * row:230 * row] or track[:80 * row] == call[:80 * row]:
        raise RuntimeError("Missing phone metadata or incoming call status")
    session.send(PHONE, 0x8001)
    if screen("idle")[:80 * row] != track[:80 * row]:
        raise RuntimeError("The call indicator did not clear")
    tap(vm, 233, 311)
    session.expect_key(85)
    tap(vm, 536, 46)
    session.expect_focus(True, unsolicited=True)
    session.send_video(appmain.pictures(directory)[0][0])
    print("PASS: native phone media, incoming call, call end and return to projection", flush=True)
