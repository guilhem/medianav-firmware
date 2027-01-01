# SPDX-License-Identifier: MIT
"""Package a temporary CE preview and an optional stock 9.1.3 emulator fixture."""
import os
import shutil
import subprocess
import sys
import tempfile
from hashlib import sha256
from pathlib import Path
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


# Check the stock files without distributing them in the preview.
BASE = {
    "kernel": "f313bd6763f63a59ed7e7ba536e6bd940b220b94018833c76fe616121ebf1f5f",
    "manager": "91668e64c7d428aad2cb430db558d9f49670178953765e6d09d570a226fcd5e8",
    "blue": "533bc46cd301437b88fc3beda9cc71b2bb95319ff21356e77af58e56500d4164",
    "original": "8f869e476eca5a1eaf188cb822ef305f8df2ea67a52a649ada889619d7757d20",
    "version": "2e5ae0c99318f3d30d8ebe7a5f10f7799a2c07144ff5eb69180bacfd33c2a4ad",
}
PREVIEW = Path("build/rt/Update.exe")
RESTORE = Path("build/rt/RestoreLG.exe")
TOOLS = (PREVIEW, RESTORE)

# Inspect the exact bytes that go into the ZIP, including linked libraries.
# Any new import requires review. CreateFileW access modes are tested in the lab.
COMMON_API = {
    "CloseHandle", "CreateFileMappingW", "CreateFileW", "CreateMutexW", "CreateWindowExW", "DestroyWindow",
    "FindWindowW", "GetFileAttributesW", "GetFileSize", "GetLastError", "GetModuleFileNameW",
    "InterlockedCompareExchange", "IsWindowVisible", "MapViewOfFile", "NKDbgPrintfW",
    "ReadFile", "SetLastError", "Sleep", "UpdateWindow", "memcmp", "memcpy", "memset",
}
PREVIEW_API = COMMON_API | {
    "BeginPaint", "BitBlt", "CreateCompatibleDC", "CreateDIBSection",
    "CreateProcessW", "CreateThread", "DefWindowProcW", "DeleteDC", "DeleteObject",
    "DispatchMessageW", "EndPaint", "GetExitCodeThread", "GetForegroundWindow", "GetLocalTime",
    "GetMessageW", "GetSystemTime", "GetTickCount", "GetWindowRect", "GetWindowThreadProcessId",
    "InterlockedExchange", "InvalidateRect", "KillTimer", "MessageBoxW", "OpenProcess",
    "PostQuitMessage", "RegisterClassW", "SelectObject", "SendMessageW", "SetForegroundWindow",
    "SetTimer", "ShowWindow", "TerminateProcess", "UnmapViewOfFile", "WaitForSingleObject",
    "lstrcmpiW",
}


def audit(path, data):
    reader = Path(os.environ.get("RETRO", "build/clang-retro-core-linux-x86_64")) / "bin/llvm-readobj"
    text = subprocess.check_output([reader, "--sections", "--coff-imports", "-"], input=data).decode()
    sections, _, imports = text.partition("Import {")
    libraries = [line.split()[1].lower() for line in imports.splitlines() if line.strip().startswith("Name:")]
    calls = {line.split()[1] for line in imports.splitlines() if line.strip().startswith("Symbol:")}
    allowed = PREVIEW_API if path == PREVIEW else COMMON_API
    if libraries != ["coredll.dll"] or not {"ReadFile", "CreateFileW", "GetFileSize"} <= calls <= allowed:
        sys.exit(f"Unexpected imports in {path} {libraries} {sorted(calls - allowed)}")
    flags = {part.split("Name:", 1)[1].split()[0]:
             {line.split()[0].removeprefix("IMAGE_SCN_MEM_") for line in part.splitlines()
              if line.strip().startswith("IMAGE_SCN_MEM_")} for part in sections.split("Section {")[1:]}
    if flags != {".text": {"EXECUTE", "READ", "NOT_PAGED"}, ".rdata": {"READ", "NOT_PAGED"},
                 ".data": {"READ", "WRITE", "NOT_PAGED"}, ".buildid": {"READ"},
                 ".reloc": {"READ", "DISCARDABLE"}}:
        sys.exit(f"Unexpected section permissions in {path}")


def verified(path):
    data = path.read_bytes()
    if data[:2] != b"MZ" or sha256(data[:-32]).digest() != data[-32:]:
        sys.exit(f"Incomplete or corrupt tool: {path}")
    return data


def copy_tools(root):
    update, restore = map(verified, TOOLS)
    if update[-32:] not in restore[:-32]:
        sys.exit("The stop client does not match this preview.")
    for path, data in zip(TOOLS, (update, restore)):
        audit(path, data)
        (root / path.name).write_bytes(data)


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
        if updater.namelist() != [p.name for p in TOOLS] or any(
                updater.read(p.name) != full.read(p.name) for p in TOOLS):
            sys.exit("Mismatched preview programs.")
        for item in ("unit.pem", "unit.key"):
            if full.read("Lab/" + item) != files[item] or any(
                    files[item] in updater.read(p.name) for p in TOOLS):
                sys.exit("Incorrect JVC receiver identity packaging.")
    print("Both ZIPs verified. Only the Full lab fixture contains the public test key.")


def main():
    os.umask(0o077)
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    mode = sys.argv[1]
    if mode == "seal":
        data = Path(sys.argv[2]).read_bytes()
        if data[:2] != b"MZ":
            sys.exit("Expected a Windows CE executable.")
        sys.stdout.buffer.write(data + sha256(data).digest())
        return
    if mode == "stock":
        for field, value in BASE.items():
            print(f"static const BYTE {field}[] = {array(bytes.fromhex(value))};")
        return
    if mode == "partner":
        print(f"static const BYTE partner[32] = {array(verified(PREVIEW)[-32:])};")
        return
    if mode in ("installer", "bundles") and (UPDATER.exists() or UPDATER.is_symlink()):
        sys.exit(f"Refusing to overwrite {UPDATER}.")
    if mode == "installer":
        with tempfile.TemporaryDirectory(dir="build") as tmp:
            root = Path(tmp) / "kit"
            root.mkdir()
            copy_tools(root)
            archive(root, UPDATER, [p.name for p in TOOLS])
        return

    files = {"Dashboard.bin": Path("build/rt/installed.exe").read_bytes(),
             "aausb.dll": Path("build/rt/rtaausb.dll").read_bytes(),
             "gal-root.pem": (Path("out") / SYSTEM / "gal-root.pem").read_bytes()}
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
        copy_tools(root)
        (root / "Lab").mkdir()
        for name, data in files.items():
            if not data:
                sys.exit(f"Empty lab file {name}")
            (root / "Lab" / name).write_bytes(data)
        if mode == "firmware":
            root.rename(dest)
        else:
            archive(root, dest, (p.relative_to(root) for p in sorted(root.rglob("*")) if p.is_file()))
            if jvc:
                archive(root, UPDATER, [p.name for p in TOOLS])
                check_fixture(files)
                return
    print(f"Private 9.1.3 kit ready in {dest}. Keep it out of public releases.")


if __name__ == "__main__":
    main()
