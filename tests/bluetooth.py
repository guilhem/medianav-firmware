# SPDX-License-Identifier: MIT
"""Compare the service indicator with and without the original Bluetooth process."""
from pathlib import Path
import shutil
import sys
import tempfile
from unittest.mock import patch

import appmain
from boot import capture, tap, wait_ticks, wait_uart


def observe(image, sim, qemu, present):
    original_disk = appmain.emmc.from_folders
    original_board = appmain.board_command
    expected = f"LAB AppMain Bluetooth service={int(present)}".encode()
    name = "started" if present else "absent"
    row = None

    def stage(directory, root):
        source = sim.parent / "root/upgrade/Storage Card/System"
        target = root / "Storage Card/System"
        if present:
            shutil.copyfile(source / "Blue.exe", target / "Blue.exe")
        shutil.copyfile(source / "QtCore4.dll", target / "QtCore4.dll")
        for folder in ("Img", "Snd", "font"):
            shutil.copytree(source / folder, target / folder)
        return original_disk(directory, root)

    def exercise(vm, directory, peer, _phone, _context):
        nonlocal row
        log = directory / "uart.log"
        if not peer.boot.wait(60):
            raise TimeoutError("Missing manager startup request")
        peer.notify(2, 0, bytes.fromhex(peer.profile["boot"]))
        wait_uart(log, appmain.READY, timeout=60, vm=vm)
        wait_uart(log, expected, timeout=60, vm=vm)
        wait_ticks(vm, 500)
        tap(vm, 684, 424)
        wait_ticks(vm, 300)
        tap(vm, 687, 308)
        peer.watchdog.clear()
        if not peer.watchdog.wait(30):
            raise TimeoutError("Manager watchdog missing during the Bluetooth check")
        wait_ticks(vm, 500)
        last = [line for line in log.read_bytes().splitlines() if line.startswith(b"LAB AppMain Bluetooth ")]
        if last[-1] != expected:
            raise RuntimeError("Bluetooth service state changed unexpectedly")
        screen = capture(vm, directory)
        (appmain.BUILD / f"feature-bluetooth-{name}.ppm").write_bytes(screen)
        row = screen.split(b"\n", 3)[3][336 * 2400:382 * 2400]

    def board(_qemu, *args):
        return original_board(qemu, *args)

    with (tempfile.TemporaryDirectory(prefix="bt-", dir=appmain.BUILD) as tmp,
          patch.object(appmain.emmc, "from_folders", stage),
          patch.object(appmain, "board_command", board),
          patch.object(appmain, "exercise", exercise)):
        appmain.run(image, sim, Path(tmp))
    return row


if __name__ == "__main__":
    appmain.install_exit_handlers()
    appmain.BUILD = Path(__file__).resolve().parents[1] / "build"
    inputs = [Path(arg).resolve() for arg in sys.argv[1:]]
    if observe(*inputs, False) == observe(*inputs, True):
        raise RuntimeError("Expected the Bluetooth service row to change")
    print("PASS: original Bluetooth service detected with a negative control and a visible status change")
