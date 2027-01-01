# SPDX-License-Identifier: MIT
"""Check both credential-free CI sticks against the compiled binaries."""
import struct
import sys
from hashlib import sha256
from pathlib import Path

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding


def check(build, key):
    public = serialization.load_pem_private_key(key.read_bytes(), password=None).public_key()
    assets = {"MN/Launch.bin", "MN/aausb.dll", "MN/gal-root.pem"}
    common = {"MN913.UPD", "Special_tool.exe", "special_file.ini"}
    driver = (build.parent / "rt/rtaausb.dll").read_bytes()
    root = (build.parent / "rt-androidauto-wince/core/tests/data/gal-root.pem").read_bytes()
    launcher = (build / "Launch.exe").read_bytes()
    dashboard = (build / "Dashboard.exe").read_bytes()
    marker = (build / "install/special_file.ini").read_bytes()
    if len(marker) != 2048 or marker[:1024] != marker[1024:]:
        sys.exit("Invalid stick marker")
    for name, revision, action in (("install", 1, 1), ("restore", 0xffffffff, 2)):
        stick = build / name
        expected = common | assets if name == "install" else common
        actual = {str(p.relative_to(stick)) for p in stick.rglob("*") if not p.is_dir()}
        if actual != expected:
            sys.exit(f"Unexpected {name} file set")
        for file, data in [("Special_tool.exe", (build / "Special_tool.exe").read_bytes()),
                           ("special_file.ini", marker)]:
            if not data or (stick / file).read_bytes() != data:
                sys.exit(f"Invalid {name}/{file}")
        payload = b""
        if name == "install":
            for file, data in [("Launch.bin", launcher.ljust(1782272, bytes(1))),
                               ("aausb.dll", driver), ("gal-root.pem", root)]:
                if not data or (stick / "MN" / file).read_bytes() != data:
                    sys.exit(f"Invalid {name}/MN/{file}")
            payload = dashboard.ljust(1048572, bytes(1)) + struct.pack("<I", revision)
        package = (stick / "MN913.UPD").read_bytes()
        header = struct.pack("<8sII", b"MN913v01", revision, action)
        header += b"".join(sha256(data).digest() for data in (payload, driver, root))
        if package[:112] != header or package[368:] != payload:
            sys.exit(f"Invalid {name} package")
        public.verify(package[112:368], header, padding.PKCS1v15(), hashes.SHA256())
        print(f"{name} contents and signature verified")


if __name__ == "__main__":
    check(*map(Path, sys.argv[1:]))
