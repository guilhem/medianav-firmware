# SPDX-License-Identifier: MIT
"""Sign a dashboard and lay out the two USB sticks used on a 9.1.3 unit.

UpgradeManager starts \\MD\\Special_tool.exe when special_file.ini carries the
header built by special_file() below. Only the install stick holds MN/, which is how
the tool tells them apart. Both hold an MN913.UPD that the launcher reads at startup.
"""
import shutil
import struct
import subprocess
import sys
from hashlib import sha256
from pathlib import Path

CAPACITY = 1 << 20
LG_SIZE = 1782272  # Stock AppMain.exe. Same length means an in-place overwrite.


def signing_key(folder):
    key = folder / "signing.key"
    if not key.exists():
        folder.mkdir(mode=0o700, parents=True, exist_ok=True)
        subprocess.run(["openssl", "genrsa", "-out", key, "2048"], check=True, stderr=subprocess.DEVNULL)
        key.chmod(0o600)
    return key


def issuer(folder):
    text = subprocess.check_output(["openssl", "rsa", "-in", signing_key(folder), "-noout", "-modulus"])
    modulus = bytes.fromhex(text.decode().split("=")[1])
    assert len(modulus) == 256
    return "static BYTE issuer[] = {" + ",".join(map(str, modulus)) + "};"


def padded(launcher):
    data = launcher.read_bytes()
    assert data[:2] == b"MZ" and len(data) < LG_SIZE
    return data.ljust(LG_SIZE, b"\0")


def release(folder, revision, dashboard, driver, root):
    """A signed dashboard, or the selection of LG when dashboard is None."""
    data = b""
    if dashboard:
        data = dashboard.read_bytes()
        if not data.startswith(b"MZ") or len(data) > CAPACITY - 4:
            sys.exit("The dashboard does not fit its slot.")
        data = data.ljust(CAPACITY - 4, b"\0") + struct.pack("<I", revision)
    header = struct.pack("<8sII", b"MN913v01", revision, 1 if dashboard else 2)
    header += b"".join(sha256(part).digest() for part in (data, driver.read_bytes(), root.read_bytes()))
    return header + subprocess.check_output(
        ["openssl", "dgst", "-sha256", "-sign", signing_key(folder)], input=header) + data


def special_file():
    """The first 1 KiB of an LG update header, whose version field reads SPECIAL FILE."""
    header = bytearray(1024)
    struct.pack_into("<4sII", header, 0, b"ULC2", 7, 1024)
    name = "SPECIAL FILE\0".encode("utf-16-le")
    header[0x2dc:0x2dc + len(name)] = name
    return bytes(header) * 2  # The manager asks for 2,040 bytes.


def kit(keys, out, revision, driver, root, unit=None):
    keys, out, driver, root = map(Path, (keys, out, driver, root))
    for name in ("install", "restore"):
        stick = out / name
        shutil.rmtree(stick, ignore_errors=True)
        stick.mkdir()
        (stick / "special_file.ini").write_bytes(special_file())
        shutil.copyfile(out / "Special_tool.exe", stick / "Special_tool.exe")
    files = out / "install/MN"
    files.mkdir()
    (files / "Launch.bin").write_bytes(padded(out / "Launch.exe"))
    shutil.copyfile(driver, files / "aausb.dll")
    shutil.copyfile(root, files / "gal-root.pem")
    for name in ("unit.pem", "unit.key") if unit else ():
        shutil.copyfile(Path(unit) / name, files / name)
    (out / "install/MN913.UPD").write_bytes(release(keys, int(revision), out / "Dashboard.exe", driver, root))
    # Newer than any dashboard. A later installation starts a fresh journal.
    (out / "restore/MN913.UPD").write_bytes(release(keys, 0xffffffff, None, driver, root))


if __name__ == "__main__":
    action, *args = sys.argv[1:]
    if action == "issuer":
        print(issuer(Path(args[0])))
    elif action == "launcher":
        code, file = Path(args[0]).read_bytes(), padded(Path(args[0]))
        print(f"enum {{ LAUNCHER_SIZE = {len(code)} }};")
        for name, part in (("launcher", file), ("launcher_code", code)):
            print(f"static const BYTE {name}[32] = {{" + ",".join(map(str, sha256(part).digest())) + "};")
    elif action == "kit":
        kit(*args)
    else:
        sys.exit(__doc__)
