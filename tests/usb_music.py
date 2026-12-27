# SPDX-License-Identifier: MIT
"""Observe synthetic stereo tones through the original CE media filters."""
import struct
import subprocess
import wave

import appmain
from boot import capture, insert_stick, make_stick, rpc, tap, wait_ticks, wait_uart
from guest_io import sha256

SIGNALS = {"A-Vert.wav": 500, "B-Orange.mp3": 750, "C-Indigo.wma": 1000}


def signal(path, hz):
    # A seekable file gives both RIFF and ASF their final length fields.
    tone = f"0.3*sin(2*PI*{hz}*t)"
    subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                    f"aevalsrc={tone}|-{tone}:s=48000:d=12", str(path)], check=True)
    return path.read_bytes()


def exercise(vm, directory, peer):
    log = directory / "uart.log"
    stick = make_stick(directory)

    def put(name, data):
        appmain.emmc.tool(stick, "mcopy", "-i", stick.name, "-", "::/" + name, data=data)

    put("HANDOFF.TXT", b"LAB-USB\n")
    for name in reversed(SIGNALS):
        put(name, signal(directory / name, SIGNALS[name]))
    put("D-Invalid.wav", b"invalid")
    digest = sha256(stick)
    insert_stick(vm, stick)
    wait_uart(log, b"LAB projection storage OK", vm=vm)
    wait_uart(log, b"USB tracks=4 track=-1 state=0 error=0", vm=vm)

    def action(x, y, expected=None):
        start = log.stat().st_size
        tap(vm, x, y)
        if expected:
            wait_uart(log, expected, start=start, vm=vm)
        wait_ticks(vm, 320)
        return log.read_bytes()[start:]

    action(490, 424)
    action(365, 112)
    first = b"USB tracks=4 track=0 state=1 error=0"
    second = b"USB tracks=4 track=1 state=1 error=0"
    events = action(122, 173, first)
    if not 0 <= events.find(b"audio source=2 volume=15") < events.index(first):
        raise RuntimeError("Playback started before the manager confirmed the USB source")
    action(245, 331, b"track=0 state=2 error=0")
    action(245, 331, first)
    start = log.stat().st_size
    peer.notify(2, 0x20, b"\x0b")
    wait_uart(log, second, vm=vm, start=start)
    wait_ticks(vm, 820)
    action(419, 331, b"track=2 state=1 error=0")
    action(640, 268, b"repeat=1 shuffle=0")
    action(640, 195, b"repeat=1 shuffle=1")
    (appmain.BUILD / "feature-usb.ppm").write_bytes(capture(vm, directory))
    if b"error=5" in action(650, 332, b"track=2 state=0 error=0"):
        raise RuntimeError("The dashboard polled a closing audio graph")
    action(365, 112)
    action(492, 231, b"track=3 state=0 error=3")
    action(365, 112)
    action(122, 173, first)
    paused = b"track=0 state=2 error=0"
    action(307, 432, paused)  # Switch to FM.
    action(404, 117, first)  # Select USB again, without pressing Play.
    for expected in (paused, first):
        start = log.stat().st_size
        peer.notify(2, 0x20, b"\0")
        wait_uart(log, expected, start=start, vm=vm)
        wait_ticks(vm, 320)
    action(493, 428)
    action(240, 330, paused)
    action(307, 432, b"audio source=0 volume=15")
    if first in action(404, 117, b"audio source=2 volume=15"):
        raise RuntimeError("The dashboard resumed a track paused by the listener")
    action(493, 428)
    action(240, 330, first)
    start = log.stat().st_size
    rpc(vm, "device_del", id="lab-usb")
    wait_uart(log, b"USB tracks=0 track=-1 state=0 error=1", start=start, vm=vm)
    if sha256(stick) != digest:
        raise RuntimeError("USB storage was changed")
    print("PASS: CE USB enumeration, routing, playback, pause, steering, modes, invalid track and removal")


def check_output(path):
    heard = dict.fromkeys(SIGNALS.values(), 0)
    with wave.open(str(path), "rb") as stream:
        if stream.getparams()[:3] != (2, 2, 48000):
            raise RuntimeError("Expected 48 kHz stereo S16LE output")
        while len(data := stream.readframes(4800)) == 4800 * 4:
            # Compression changes amplitude. Check opposite phases and count
            # positive crossings above a small noise floor over 100 ms.
            level = residual = cycles = 0
            positive = False
            for left, right in struct.iter_unpack("<hh", data):
                level += abs(left)
                residual += abs(left + right)
                if left > 500 and not positive:
                    cycles += 1
                    positive = True
                elif left < -500:
                    positive = False
            if level < 4800 * 500 or residual > level // 5:
                continue
            for hz in heard:
                if abs(cycles * 10 - hz) <= 10:
                    heard[hz] += 1
    if min(heard.values()) < 2:
        raise RuntimeError(f"Missing USB stereo output, 100 ms windows per signal {heard}")
    print("PASS: WAV, MP3 and WMA tones at 500, 750 and 1000 Hz on opposite stereo channels")
