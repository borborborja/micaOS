#!/usr/bin/env python3
"""Reboot the same disposable watch flash with intermittent synthetic radios."""
from pathlib import Path
import tempfile

from smoke import Machine, QEMU, image

SIM = QEMU / "test-firmware"


def run():
    with tempfile.TemporaryDirectory() as work:
        flash = Path(work) / "routes.bin"
        image(flash, SIM)
        with flash.open("r+b") as output:
            output.seek(0x910000)
            output.write(b"ROUTETST")
        for done in ("restricted SSID OK", "restored on boot without phone"):
            with Machine(flash, SIM) as vm:
                vm.wait(lambda: done in vm.trace(), seconds=150)
                vm.request("stop")
                for line in vm.trace().splitlines():
                    if "MICA ROUTE" in line:
                        print(line)


if __name__ == "__main__":
    run()
