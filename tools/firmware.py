# SPDX-License-Identifier: MIT
"""Build CE installers for stock 9.1.3, optionally assembling the full local system tree."""
from hashlib import sha256
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile

CARD = Path("Storage Card")
SYSTEM = CARD / "System"
PRIVATE = Path("private")
UPDATER = Path("build/medianav-9.1.3.zip")
FULL = PRIVATE / "medianav-9.1.3-full.zip"
# Sorted relative paths and file contents from the stock 9.1.3 system partition.
STOCK_DIGEST = "08d7059b36ba2f34511c5220087ecd08d19afdc8879ef3d583701b3e5786e726"


def digest(path):
    return sha256(path.read_bytes()).digest()


def verify(card):
    tree = sha256()
    for path in sorted(card.rglob("*")):
        if path.is_symlink() or not (path.is_dir() or path.is_file()):
            sys.exit("Unexpected file in stock tree.")
        if path.is_file():
            tree.update(path.relative_to(card).as_posix().encode() + b"\0" + digest(path))
    if tree.hexdigest() != STOCK_DIGEST:
        sys.exit("Expected the complete, unchanged 9.1.3 Storage Card.")


def array(data):
    return "{" + ",".join(map(str, data)) + "}"


# The updater checks the installed files on the unit. CI needs only their SHA-256 digests.
BASE = {
    "kernel": "f313bd6763f63a59ed7e7ba536e6bd940b220b94018833c76fe616121ebf1f5f",
    "manager": "91668e64c7d428aad2cb430db558d9f49670178953765e6d09d570a226fcd5e8",
    "blue": "533bc46cd301437b88fc3beda9cc71b2bb95319ff21356e77af58e56500d4164",
    "original": "8f869e476eca5a1eaf188cb822ef305f8df2ea67a52a649ada889619d7757d20",
    "version": "2e5ae0c99318f3d30d8ebe7a5f10f7799a2c07144ff5eb69180bacfd33c2a4ad",
}
PROGRAMS = ("Install.exe", "Restore.exe")


def build(root, compiler, files):
    system = root / SYSTEM
    header = [f"static const BYTE {field}[] = {array(bytes.fromhex(value))};"
              for field, value in BASE.items()]

    entries = []
    for index, (name, data) in enumerate(files.items()):
        if not data:
            sys.exit(f"Empty payload file {name}")
        with (system / name).open("xb") as out:
            out.write(data)
        # Restoration only needs fingerprints. Keep the receiver key out of Restore.exe.
        header.append(f'#if RESTORE\n#define data{index} NULL\n#else\n'
                      f'static const BYTE data{index}[] = {{\n#embed "Storage Card/System/{name}"\n}};\n#endif')
        entries.append(f'{{SYS L"{name}", data{index}, {len(data)}, {array(sha256(data).digest())}}}')
    header.append("static const File files[] = {" + ",\n".join(entries) + "};")
    source = root / "payload.h"
    source.write_text("\n".join(header))
    for mode, name in enumerate(PROGRAMS):
        subprocess.run([*compiler, "-I", root, f"-DRESTORE={mode}", "-o", root / name],
                       check=True, env={**os.environ, "TMPDIR": str(root.absolute())})
    source.unlink()


def archive(root, dest, names):
    # Publish only a complete, verified ZIP. Never replace a previous release.
    path = root.parent / dest.name
    with ZipFile(path, "x", ZIP_DEFLATED, compresslevel=3) as package:
        for name in names:
            package.write(root / name, name)
    with ZipFile(path) as package:
        for name in package.namelist():
            if package.read(name) != (root / name).read_bytes():
                sys.exit("Release archive verification failed.")
    os.link(path, dest)


def check_fixture(files):
    with ZipFile(UPDATER) as updater, ZipFile(FULL) as full:
        if tuple(updater.namelist()) != PROGRAMS:
            sys.exit("Unexpected JVC updater contents.")
        for name in PROGRAMS:
            program = updater.read(name)
            if program != full.read(name):
                sys.exit("Mismatched JVC installer or recovery program.")
            for item in ("unit.pem", "unit.key"):
                if full.read(str(SYSTEM / item)) != files[item] or (files[item] in program) != (name == "Install.exe"):
                    sys.exit("Incorrect JVC receiver identity packaging.")
    print("Both JVC interoperability ZIPs verified. Both contain a recoverable public test key.")


def main():
    os.umask(0o077)
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    mode = sys.argv[1]
    compiler = sys.argv[2:]
    files = {"AppMain.exe": Path("build/rt/installed.exe").read_bytes(),
             "aausb.dll": Path("build/rt/rtaausb.dll").read_bytes(),
             "gal-root.pem": (Path("out") / SYSTEM / "gal-root.pem").read_bytes()}

    if mode == "installer":
        with tempfile.TemporaryDirectory(dir="build") as tmp:
            root = Path(tmp) / "kit"
            (root / SYSTEM).mkdir(parents=True)
            build(root, compiler, files)
            archive(root, UPDATER, PROGRAMS)
        return

    jvc = mode == "bundles"
    bundle = os.environb.pop(b"MEDIANAV_UNIT_PEM", b"")
    if jvc and bundle:
        sys.exit("A private receiver identity requires the release target.")
    if jvc:
        bundle = os.environb.pop(b"MEDIANAV_JVC_TEST_PEM", b"")
        if not bundle:
            sys.exit("JVC builds require MEDIANAV_JVC_TEST_PEM.")
    if mode == "release" and not bundle:
        sys.exit("Release requires MEDIANAV_UNIT_PEM.")
    dest = {"bundles": FULL, "release": PRIVATE / "medianav-9.1.3.zip",
            "firmware": PRIVATE / "firmware"}[mode]
    if jvc and (UPDATER.exists() or UPDATER.is_symlink()):
        sys.exit(f"Refusing to overwrite {UPDATER}.")
    if not os.environ.get("STOCK"):
        sys.exit("Set STOCK to the extracted 9.1.3 update directory.")
    if PRIVATE.is_symlink() or dest.exists() or dest.is_symlink():
        sys.exit(f"Refusing to overwrite {dest} or use a symlinked private directory.")
    stock = Path(os.environ["STOCK"]) / CARD
    verify(stock)
    if bundle:
        from private_overlay import identity
        files.update(identity(bundle, jvc_test=jvc))
    else:
        print("No receiver identity supplied. Android Auto will be unavailable.")
    PRIVATE.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=PRIVATE) as tmp:
        root = Path(tmp) / "kit"
        shutil.copytree(stock, root / CARD, symlinks=True, copy_function=shutil.copyfile)
        verify(root / CARD)
        (root / SYSTEM / "AppMain.exe").rename(root / SYSTEM / "AppMain.lg")
        build(root, compiler, files)
        if mode == "firmware":
            root.rename(dest)
        else:
            archive(root, dest, (p.relative_to(root) for p in sorted(root.rglob("*")) if p.is_file()))
            if jvc:
                archive(root, UPDATER, PROGRAMS)
                check_fixture(files)
                return
    print(f"Private 9.1.3 kit ready in {dest}. Keep it out of public releases.")


if __name__ == "__main__":
    main()
