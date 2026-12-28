#!/usr/bin/env python3
"""Reboot one isolated ESP32-S3 with a synthetic PIN and screen settings."""
from pathlib import Path
import tempfile

from smoke import Machine, QEMU, image


def run():
    folder = QEMU / "test-firmware"
    with tempfile.TemporaryDirectory() as work:
        flash = Path(work) / "screen.bin"
        image(flash, folder)
        with flash.open("r+b") as output:
            output.seek(0x910000)
            output.write(b"SLEEPTST")
        for expected in ("grace and NVS OK", "one BOOT OK"):
            with Machine(flash, folder) as vm:
                try:
                    vm.wait(lambda: expected in vm.trace(), seconds=100)
                    vm.request("stop")
                    print("\n".join(line for line in vm.trace().splitlines() if "MICA SLEEP" in line))
                except Exception:
                    print(vm.trace()[-1000:])
                    raise


if __name__ == "__main__":
    run()
