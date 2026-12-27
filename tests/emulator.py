# SPDX-License-Identifier: MIT
"""Use MediaNav Lab's QEMU scenario with this checkout's binaries and captures."""
from pathlib import Path
import sys
import tempfile

import appmain
import tuner
import trust


if __name__ == "__main__":
    appmain.install_exit_handlers()
    appmain.BUILD = Path(__file__).resolve().parents[1] / "build"
    image, sim = Path(sys.argv[1]), Path(sys.argv[2]).resolve()
    for case in ("untrusted", "expired", "future", "wrong pin", "short pin", "long pin",
                 "pin directory", "missing root", "wrong root", "missing identity"):
        with tempfile.TemporaryDirectory(prefix="trust-", dir=appmain.BUILD) as tmp:
            trust.reject_phone(image, sim, Path(tmp), case)
    for controls in (False, True):
        with tempfile.TemporaryDirectory(prefix="appmain-", dir=appmain.BUILD) as tmp:
            directory = Path(tmp)
            try:
                tuner.run(image, sim, directory, controls)
            finally:
                # Show only dashboard diagnostics before discarding the private guest log.
                log = directory / "uart.log"
                if log.is_file():
                    with log.open("rb") as stream:
                        for line in stream:
                            if line.startswith((b"LAB AppMain ", b"LAB AAU ", b"LAB RT ", b"LAB projection ")):
                                print(line.decode(errors="replace").rstrip()[:92])
