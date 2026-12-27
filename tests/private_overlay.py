# SPDX-License-Identifier: MIT
"""Run the real packaging targets in a disposable workspace with synthetic credentials."""
from datetime import datetime, timedelta, timezone
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization as pem
from cryptography.hazmat.primitives.asymmetric import rsa

ROOT = Path(__file__).resolve().parents[1]
SYSTEM = Path("Storage Card/System")


def certificate(key, start=-1, end=1):
    now = datetime.now(timezone.utc)
    name = x509.Name([x509.NameAttribute(x509.NameOID.COMMON_NAME, "temporary receiver")])
    return (x509.CertificateBuilder().subject_name(name).issuer_name(name).public_key(key.public_key())
            .serial_number(1).not_valid_before(now + timedelta(days=start))
            .not_valid_after(now + timedelta(days=end)).sign(key, hashes.SHA256()).public_bytes(pem.Encoding.PEM))


def check(work):
    for name in ("Makefile", "projection/rt.mk", "tools/private_overlay.py"):
        (work / name).parent.mkdir(exist_ok=True)
        shutil.copyfile(ROOT / name, work / name)
    for name in ("build/rt/AppMain.exe", "build/rt/rtaausb.dll", "rt/core/tests/data/gal-root.pem"):
        (work / name).parent.mkdir(parents=True, exist_ok=True)
        (work / name).write_bytes(name.encode())

    key = rsa.generate_private_key(65537, 2048)
    cert = certificate(key)
    secret = key.private_bytes(pem.Encoding.PEM, pem.PrivateFormat.PKCS8, pem.NoEncryption())
    encrypted = key.private_bytes(pem.Encoding.PEM, pem.PrivateFormat.PKCS8, pem.BestAvailableEncryption(b"test"))
    other = certificate(rsa.generate_private_key(65537, 2048))
    public = work / "out" / SYSTEM
    private = work / "private/overlay" / SYSTEM

    def run(target, bundle=b"", success=False):
        env = dict(PATH=os.environ["PATH"], MEDIANAV_UNIT_PEM=bundle.decode(), PYTHON=sys.executable, RT="rt")
        result = subprocess.run(["make", "-o", "wince-appmain", target], cwd=work, env=env,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=15)
        if any(line in result.stdout for line in bundle.splitlines() if len(line) > 24):
            raise RuntimeError("Credential leaked in build output")
        if (result.returncode == 0) != success or b"Traceback" in result.stdout:
            raise RuntimeError(f"Unexpected {target} exit status {result.returncode}")
        return result.stdout

    run("overlay", cert + secret, success=True)
    originals = {p.name: p.read_bytes() for p in public.iterdir()}
    assert set(originals) == {"AppMain.exe", "aausb.dll", "gal-root.pem"}
    for bad in (b"", cert, secret, other + secret, cert + encrypted, cert + cert + secret,
                cert + secret + secret, certificate(key, -2, -1) + secret, certificate(key, 1, 2) + secret):
        run("private-overlay", bad)
        assert not private.parents[1].exists()

    # This public certificate uses -0700 validity offsets. Reject its identity before key matching.
    blocked = Path(sys.argv[1]).read_bytes().strip().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
    assert b"RT test identity" in run("private-overlay", blocked + b"\n" + secret)
    (public / "phone.pin").write_bytes(bytes(32))
    run("overlay")
    run("private-overlay", (cert + secret).replace(b"\n", b"\r\n"), success=True)
    assert {p.name: p.read_bytes() for p in private.iterdir()} == {
        **originals, "unit.pem": cert, "unit.key": secret}
    assert all(p.stat().st_mode & 0o077 == 0 for p in (private, *private.iterdir()))
    run("private-overlay", cert + secret)
    assert (private / "unit.key").read_bytes() == secret
    (public / "phone.pin").unlink()
    run("overlay", success=True)
    assert {p.name: p.read_bytes() for p in public.iterdir()} == originals

    shutil.rmtree(work / "private/overlay")
    pkcs1 = key.private_bytes(pem.Encoding.PEM, pem.PrivateFormat.TraditionalOpenSSL, pem.NoEncryption())
    run("private-overlay", cert + pkcs1, success=True)
    assert (private / "unit.key").read_bytes() == secret
    shutil.rmtree(work / "private/overlay")
    (work / "private").rmdir()
    (work / "private").symlink_to(work / "out")
    run("private-overlay", cert + secret)
    assert not (work / "out/overlay").exists()
    (work / "private").unlink()
    (public / "AppMain.exe").write_bytes(b"modified")
    run("private-overlay", cert + secret)
    (public / "AppMain.exe").unlink()
    (public / "AppMain.exe").symlink_to(work / "build/rt/AppMain.exe")
    run("private-overlay", cert + secret)
    assert not private.parents[1].exists()
    print("PASS: private identity validation, restricted output, no secrets in logs or public overlay")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        check(Path(directory))
