# SPDX-License-Identifier: MIT
"""Exercise the two exclusive phone trust policies in the CE receiver."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import shutil
import ssl
import subprocess
from unittest.mock import patch

import aa_phone
import appmain
from boot import insert_stick, make_stick, rpc, wait_uart
from dashboard_phone import DashboardPhone


def stage_root(system):
    root = appmain.BUILD.parent / "out/Storage Card/System/gal-root.pem"
    shutil.copyfile(root, system / root.name)


def reject_phone(image, sim, directory, case):
    make_identity = appmain.make_identity
    make_certificate = aa_phone.certificate
    wrong_pin = case == "wrong pin"
    invalid_files = case in ("short pin", "long pin", "pin directory", "missing root", "missing identity")
    validity = {
        "untrusted": ("19700101000001Z", "20991231235959Z"),
        "expired": ("19700101000001Z", "19710101000000Z"),
        "future": ("20980101000000Z", "20991231235959Z"),
    }

    def certificate(folder, name):
        cert, key = make_certificate(folder, name)
        if name == "phone" and case in validity:
            # Vary only the simulated phone. Never change the guest clock or the trust anchor.
            start, end = validity[case]
            pem = subprocess.check_output(["openssl", "x509", "-in", cert, "-signkey", key,
                                           "-not_before", start, "-not_after", end])
            cert.write_bytes(pem)
        return cert, key

    def identity(system, *, pin):
        if case != "missing root":
            stage_root(system)
        if case == "missing identity":
            return None
        context = make_identity(system, pin=pin if wrong_pin else None)
        if wrong_pin:
            pin.write_bytes(bytes(32))
        elif case == "wrong root":
            shutil.copyfile(system / "unit.pem", system / "gal-root.pem")
        elif case == "pin directory":
            pin.mkdir()
        elif case in ("short pin", "long pin"):
            pin.write_bytes(bytes(31 if case == "short pin" else 33))
        return context

    def exercise(vm, folder, peer, phone, context):
        log = folder / "uart.log"
        if not peer.boot.wait(60):
            raise TimeoutError("Missing manager startup request")
        peer.notify(2, 0, bytes.fromhex(peer.profile["boot"]))
        if invalid_files:
            # The lab treats every FAIL marker, including the expected one, as an exception.
            try:
                wait_uart(log, b"LAB AAU attach peer\n", timeout=60, vm=vm)
            except RuntimeError:
                data = log.read_bytes()
                if b"LAB projection FAIL init\n" not in data or b"LAB RT trust " in data:
                    raise
            else:
                raise RuntimeError(f"Projection started with {case}")
            if case == "missing identity":
                stick = make_stick(folder)
                appmain.emmc.tool(stick, "mcopy", "-i", stick.name, "-", "::/track.wav", data=b"listing only")
                insert_stick(vm, stick)
                offset = wait_uart(log, b"USB tracks=1 ", start=len(data), timeout=30, vm=vm)
                rpc(vm, "device_del", id="lab-usb")
                wait_uart(log, b"USB tracks=0 ", start=offset, vm=vm)
                if b"LAB AAU attach peer" in log.read_bytes():
                    raise RuntimeError("The projection driver started without an identity")
                print("PASS: CE can still list and eject USB media without a receiver identity", flush=True)
            print(f"PASS: projection rejected invalid configuration ({case})", flush=True)
            return
        wait_uart(log, appmain.READY, timeout=60, vm=vm)
        wait_uart(log, b"LAB AAU attach peer\n", timeout=30, vm=vm)
        policy = b"phone pin" if wrong_pin else b"Google root"
        if [line for line in log.read_bytes().splitlines() if line.startswith(b"LAB RT trust ")] != [
            b"LAB RT trust " + policy
        ]:
            raise RuntimeError("The receiver selected the wrong trust policy")
        rpc(vm, "device_add", **phone.device())
        wait_uart(log, b"LAB projection session start", timeout=60, vm=vm)
        if case == "wrong root":
            # RT validates the local root before exchanging any TLS records.
            wait_uart(log, b"LAB RT result -8\n", vm=vm)
            rpc(vm, "device_del", id="peer")
            print("PASS: RT rejected a substituted root before the TLS handshake", flush=True)
            return
        # A receiver can reject a certificate without sending a TLS alert.
        # Disconnect only after the guest itself has reported the rejection.
        with ThreadPoolExecutor(max_workers=1) as pool:
            result = pool.submit(DashboardPhone(phone, context).connect)
            try:
                wait_uart(log, b"LAB RT TLS handshake failed", timeout=45, vm=vm)
                wait_uart(log, b"LAB RT result -8\n", vm=vm)  # RTAA_ESECURITY
            finally:
                rpc(vm, "device_del", id="peer")
            try:
                result.result(timeout=10)
            except (ssl.SSLError, EOFError):
                pass
            else:
                raise RuntimeError("An untrusted simulated phone completed discovery")
        data = log.read_bytes()
        if (b"LAB RT pin rejected" in data) != wrong_pin or data.count(b"LAB RT trust ") != 1:
            raise RuntimeError("Phone rejection must not change trust policy")
        expired = b"LAB RT certificate expired, check UTC clock" in data
        future = b"LAB RT certificate not yet valid, check UTC clock" in data
        if expired != (case == "expired") or future != (case == "future"):
            raise RuntimeError(f"Incorrect certificate clock diagnostic for {case}")
        print(f"PASS: simulated phone rejected ({case}) using {policy.decode()} without fallback", flush=True)

    with (patch.object(aa_phone, "certificate", certificate),
          patch.object(appmain, "make_identity", identity), patch.object(appmain, "exercise", exercise)):
        appmain.run(Path(image), Path(sim).resolve(), directory)
