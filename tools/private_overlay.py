# SPDX-License-Identifier: MIT
"""Add an authorized receiver identity to a fresh, private copy of the public overlay."""
from datetime import datetime, timezone
from hashlib import sha256
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

from cryptography.exceptions import UnsupportedAlgorithm
from cryptography.hazmat.primitives import serialization as pem
from cryptography.hazmat.primitives.asymmetric import rsa

SYSTEM = Path("Storage Card/System")
PUBLIC = ("AppMain.exe", "aausb.dll", "gal-root.pem")
DEST = Path("private/overlay")
# SHA-256 of the public key in RT's JVC interoperability fixture.
TEST_KEY = "da98bf760f09cfc01d70a868a80c36123f6da802440fad907ff3db35f0a3819d"


def utc_date(line, field):
    # OpenSSL 3.0 normalizes legacy offsets to UTC but omits the trailing Z.
    value = line.decode("ascii").removesuffix("Z")
    return datetime.strptime(value, field + "=%Y-%m-%d %H:%M:%S").replace(tzinfo=timezone.utc)


def certificate(data, *, jvc_test=False):
    # OpenSSL converts legacy timezone offsets to UTC without modifying the signed certificate.
    result = subprocess.run(["openssl", "x509", "-dateopt", "iso_8601", "-dates", "-pubkey"],
                            input=data, capture_output=True, check=True, timeout=10,
                            env={"PATH": os.environ["PATH"]})
    start, end, rest = result.stdout.split(b"\n", 2)
    public, marker, body = rest.partition(b"-----BEGIN CERTIFICATE-----")
    if not marker:
        raise ValueError
    before = utc_date(start, "notBefore")
    after = utc_date(end, "notAfter")
    if not before <= datetime.now(timezone.utc) <= after:
        sys.exit("Receiver certificate is outside its validity period. Check UTC.")
    der = pem.load_pem_public_key(public).public_bytes(pem.Encoding.DER, pem.PublicFormat.SubjectPublicKeyInfo)
    fixture = sha256(der).hexdigest() == TEST_KEY
    if jvc_test and not fixture:
        sys.exit("Expected the RT interoperability fixture.")
    if fixture and not jvc_test:
        sys.exit("The RT test identity is not a deployable receiver identity.")
    return marker + body, public


def identity(bundle, *, jvc_test=False):
    parts = re.fullmatch(
        rb"\s*(-----BEGIN CERTIFICATE-----\s+[A-Za-z0-9+/=\s]+-----END CERTIFICATE-----)\s*"
        rb"(-----BEGIN ((?:RSA )?PRIVATE KEY)-----\s+[A-Za-z0-9+/=\s]+-----END \3-----)\s*", bundle)
    if not parts:
        sys.exit("Receiver identity must contain one certificate followed by one unencrypted RSA key.")
    if jvc_test:
        # Match both pinned RT files, including the certificate and all key bytes.
        fixture = (parts[1] + b"\n" + parts[2]).replace(b"\r\n", b"\n")
        if sha256(fixture).hexdigest() != "8f9d24f8997c7b94da995ed845a276d5cd31c351f3e3aa67b3a25740bc7e6df2":
            sys.exit("Expected the pinned RT interoperability fixture.")
    try:
        cert, public = certificate(parts[1], jvc_test=jvc_test)
        key = pem.load_pem_private_key(parts[2], password=None)
        if (not isinstance(key, rsa.RSAPrivateKey) or not 1024 <= key.key_size <= 4096 or
                key.public_key().public_bytes(pem.Encoding.PEM, pem.PublicFormat.SubjectPublicKeyInfo) != public):
            sys.exit("Expected a matching RSA receiver certificate and key (1024 to 4096 bits).")
        files = {"unit.pem": cert,
                 "unit.key": key.private_bytes(pem.Encoding.PEM, pem.PrivateFormat.PKCS8, pem.NoEncryption())}
    except (ValueError, TypeError, UnsupportedAlgorithm, subprocess.SubprocessError):
        sys.exit("Cannot read the receiver identity.")
    if any(len(data) >= 4096 for data in files.values()):
        sys.exit("Receiver identity exceeds the CE PEM buffer.")
    return files


def read_public(path):
    if not path.is_file() or path.resolve() != path.absolute():
        sys.exit("Expected regular overlay files. Run make overlay first.")
    return path.read_bytes()


def package():
    files = identity(os.environb.pop(b"MEDIANAV_UNIT_PEM", b""))
    manifest = b""
    for name in PUBLIC:
        files[name] = read_public(Path("out") / SYSTEM / name)
        manifest += f"{sha256(files[name]).hexdigest()}  {SYSTEM / name}\n".encode()
    if manifest != read_public(Path("out/SHA256SUMS")):
        sys.exit("Public overlay checksum mismatch.")

    os.umask(0o077)
    if DEST.parent.is_symlink():
        sys.exit("Refusing a symlinked private directory.")
    DEST.mkdir(parents=True)
    try:
        (DEST / SYSTEM).mkdir(parents=True)
        for name, data in files.items():
            (DEST / SYSTEM / name).write_bytes(data)
    except BaseException:
        shutil.rmtree(DEST)
        raise
    print("Private overlay ready in private/overlay. Contains a private key.")


if __name__ == "__main__":
    try:
        package()
    except FileExistsError:
        sys.exit("Private output already exists. Use a fresh workspace.")
    except OSError:
        sys.exit("Could not read the public overlay or write private/overlay.")
