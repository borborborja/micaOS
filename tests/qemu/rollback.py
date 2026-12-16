#!/usr/bin/env python3
"""Exercise Espressif's bootloader and esp_ota_set_boot_partition on disposable images."""
import tempfile
from pathlib import Path
from smoke import APP, BUILD, Machine, QEMU, image

SIM = QEMU / "test-firmware"
RELEASE = BUILD / "firmware"


def expect(path, trigger, *required):
    with Machine(path, SIM, deterministic=True) as vm:
        try:
            vm.wait(lambda: trigger in vm.trace(), seconds=100)
            for phrase in required:
                assert phrase in vm.trace(), vm.trace()[-1000:]
        finally:
            print("\n".join(line for line in vm.trace().splitlines() if "MICA " in line), flush=True)


def run():
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / "flash.bin"
        for mode in ("valid", "touch", "power"):
            print(f"OTA case: {mode}", flush=True)
            image(path, SIM)
            second = RELEASE if mode == "power" else SIM
            with path.open("r+b") as output:
                output.seek(0x490000)
                app = (second / f"{APP}.bin").read_bytes()
                assert len(app) < 0x480000 - 8
                output.write(app)
                output.seek(0x910000 - 8)
                output.write(("OTA" + mode).encode("ascii"))
            expect(path, "MICA OTA selected app1", "MICA OTA boot=app0")
            if mode == "power":
                with Machine(path, RELEASE, deterministic=True) as vm:
                    vm.wait(lambda: vm.read("rtc_stage") >= 2)
                    assert vm.read("Mica::otaPending") & 255 == 1
                    vm.request("stop")
                    print("Power loss before validation of unmodified firmware in app1", flush=True)
                expect(path, "MICA OTA rolled back state=4", "MICA OTA boot=app0 state=4 pending=0")
            elif mode == "touch":
                expect(path, "MICA OTA rolled back state=3", "MICA OTA boot=app1 state=1 pending=1",
                       "MICA OTA boot=app0 state=3 pending=0")
            else:
                expect(path, "MICA OTA confirmed", "MICA OTA boot=app1 state=1 pending=1")
                expect(path, "MICA OTA confirmed", "MICA OTA boot=app1 state=2 pending=0")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O so assertions are enabled")
    run()
