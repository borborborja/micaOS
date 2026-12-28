#!/usr/bin/env python3
"""Reset a disposable 32 MiB flash with a PIN, preferences and a recovered voice note."""
from pathlib import Path
import struct
import tempfile
import zlib

from smoke import APP, AREA, END, Machine, QEMU, image

SIM = QEMU / "test-firmware"
MEDIA = 0x910000
JOURNAL = b"micaOS/1.75C/format/data/v1\0"
SECOND = 0x490000


def flag(vm, name):
    return vm.read("FormatScreen::" + name) & 255


def seed(path):
    image(path, SIM)
    with Machine(path, SIM) as vm:
        vm.wait(lambda: "cut power during recording" in vm.trace(), seconds=150)
        assert "screen PIN saved" in vm.trace()
        vm.request("stop")
    with Machine(path, SIM) as vm:
        vm.wait(lambda: "restored preferences and recovered note" in vm.trace(), seconds=120)
        assert "screen PIN verified" in vm.trace()
        vm.request("stop")
    flash = bytearray(path.read_bytes())
    app = (SIM / f"{APP}.bin").read_bytes()
    flash[SECOND:SECOND + len(app)] = app
    flash[MEDIA - 8:MEDIA] = b"OTAvalid"
    flash[MEDIA:MEDIA + 8] = b"HWM1DEMO"
    flash[MEDIA + 0xE0000:MEDIA + 0x110000] = b"X" * 0x30000
    flash[END - 16:END] = b"N" * 16
    flash[END + 0x9000:END + 0xA000] = b"C" * 4096
    # EspUsb.select writes this in the unused OTA sector after checking app1.
    crc = zlib.crc32(struct.pack("<I", 2), 0xFFFFFFFF)
    flash[0xF000:0xF020] = struct.pack("<I8sI8sII", 2, b"MicaFR02", 0xFFFFFFFD,
                                      app[176:184], 0, crc)
    return flash


def run():
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / "flash.bin"
        image(path, SIM)
        with path.open("r+b") as output:
            output.seek(MEDIA - 8)
            output.write(b"RSTlocalHWM1DEMO")
        original = path.read_bytes()
        with Machine(path, SIM, deterministic=True) as vm:
            vm.wait(lambda: "local reset confirmed" in vm.trace(), seconds=90)
            vm.wait(lambda: flag(vm, "done") or flag(vm, "failed"), seconds=170)
            vm.request("stop")
            assert flag(vm, "recovery") and flag(vm, "done")
        clean = path.read_bytes()
        assert clean[0xE000:MEDIA] == original[0xE000:MEDIA]
        assert clean[0x9000:0xE000] == b"\xff" * 0x5000
        assert clean[MEDIA:] == b"\xff" * (len(clean) - MEDIA)
        print("On-watch long press on app0, complete reset without USB or OTA", flush=True)

        initial = seed(path)
        for fault in ("wrong image", "stale sequence", "bad touch"):
            trial = initial.copy()
            if fault == "bad touch":
                trial[MEDIA - 8:MEDIA] = b"OTAtouch"
            else:
                trial[0xF010 if fault == "wrong image" else 0xF00C] ^= 1
            path.write_bytes(trial)
            with Machine(path, SIM, deterministic=True) as vm:
                vm.wait(lambda: "boot=app1 state=1 pending=1" in vm.trace(), seconds=90)
                assert flag(vm, "usb") == (fault == "bad touch")
                result = "rolled back state=3" if fault == "bad touch" else "MICA OTA confirmed"
                vm.wait(lambda: result in vm.trace(), seconds=120)
                vm.request("stop")
            data = path.read_bytes()
            assert data[MEDIA:END] == initial[MEDIA:END]
            assert data[0x9000:0xE000] != b"\xff" * 0x5000
            print(f"Format blocked on {fault}, notes and media preserved", flush=True)

        path.write_bytes(initial)
        with Machine(path, SIM, deterministic=True) as vm:
            vm.wait(lambda: flag(vm, "usb") and vm.read("Mica::otaPending") & 255, seconds=100)
            vm.wait(lambda: flag(vm, "recovery") and 20 <= flag(vm, "percent") < 65, seconds=160)
            assert "MICA OTA confirmed" in vm.trace()
            vm.request("stop")
        partial = path.read_bytes()
        assert partial[MEDIA:].startswith(JOURNAL)
        assert partial[AREA:AREA + 4096] == b"\xff" * 4096 and partial[END - 1] == ord("N")
        assert partial[0xF018] == 2  # verified image
        print("Power cut during erase after successful validation", flush=True)

        with Machine(path, SIM, deterministic=True) as vm:
            vm.wait(lambda: flag(vm, "done") or flag(vm, "failed"), seconds=170)
            vm.request("stop")
            assert flag(vm, "recovery") and flag(vm, "done") and flag(vm, "percent") == 100
        clean = path.read_bytes()
        assert clean[:0x9000] == initial[:0x9000]
        assert clean[0xE000:0x10000] == partial[0xE000:0x10000]
        assert clean[0x10000:MEDIA] == initial[0x10000:MEDIA]
        assert clean[0x9000:0xE000] == b"\xff" * 0x5000
        assert clean[MEDIA:] == b"\xff" * (len(clean) - MEDIA)
        print("Erase resumed. Exactly the user partitions are blank, both firmware slots intact", flush=True)

        with Machine(path, SIM, deterministic=True) as vm:
            vm.wait(lambda: "MICA OTA confirmed" in vm.trace() and
                    vm.read("(anonymous namespace)::state") == 1, seconds=100)
            assert "boot=app1 state=2 pending=0" in vm.trace()
            assert not flag(vm, "usb") and not flag(vm, "recovery")
            assert not vm.read("Mica::storageError") & 255 and not vm.read("Mica::locked") & 255
            assert vm.read("(anonymous namespace)::clip_count") == 0
        assert b"littlefs" in path.read_bytes()[AREA:AREA + 4096]
        print("Normal clean restart. No repeated erase, no old PIN or notes", flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O so assertions are enabled")
    run()
