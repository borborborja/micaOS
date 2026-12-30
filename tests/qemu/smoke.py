#!/usr/bin/env python3
"""Boot the unmodified installer application in a throwaway 32 MiB flash.
No USB access. QEMU does not implement the board's display, touch, or radios.
"""
from __future__ import annotations

import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build"
QEMU = BUILD / "qemu"
APP = "HaloWatch.ino"
AREA = 0x1010000
END = 0x1FF0000


class QemuHostCrash(RuntimeError):
    """The host emulator process crashed before producing a guest result."""


def symbols(folder):
    nm = os.getenv("XTENSA_NM") or shutil.which("xtensa-esp32s3-elf-nm")
    if not nm:
        bases = [BUILD / "arduino/data", Path.home()/".arduino15", Path.home()/"Library/Arduino15"]
        nm = next((f for base in bases for f in base.glob(
            "packages/esp32/tools/esp-x32/*/bin/xtensa-esp32s3-elf-nm")), None)
    if not nm:
        raise SystemExit("Set XTENSA_NM to the toolchain's xtensa-esp32s3-elf-nm")
    lines = subprocess.check_output([nm, "-C", folder / f"{APP}.elf"], text=True).splitlines()
    result = {}
    for line in lines:
        match = re.match(r"^([a-fA-F0-9]{8}) [bBdD] (.*)$", line)
        if match:
            name = match[2]
            if name in result:
                result[name] = None  # never accept an ambiguous symbol
            else:
                result[name] = int(match[1], 16)
    return result


class Machine:
    def __init__(self, path, folder, deterministic=False, uart1=None):
        self.sym = symbols(folder)
        self.uart = path.with_suffix(".uart")
        self.err = path.with_suffix(".err")
        exe = os.getenv("MICA_QEMU_BIN", QEMU / "out/qemu-system-xtensa")
        bios = os.getenv("MICA_QEMU_BIOS", QEMU / "source/pc-bios")
        with self.err.open("wb") as error:
            self.task = subprocess.Popen([
                exe, "-L", bios, "-machine", "esp32s3", "-m", "8M", "-nographic",
                *(["-icount", "3"] if deterministic else []), "-monitor", "none", "-qmp", "stdio", "-serial", f"file:{self.uart}",
                *(["-serial", f"unix:{uart1}"] if uart1 else []),
                "-drive", f"file={path},if=mtd,format=raw", "-nic", "none",
                "-global", "driver=ssi_psram,property=is_octal,value=on",
            ], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=error)

    def __enter__(self):
        try:
            assert b'"QMP"' in self.task.stdout.readline(), self.err.read_text()
            self.request("qmp_capabilities")
            return self
        except BaseException:
            self.close()
            raise

    def request(self, name, **args):
        self.task.stdin.write(json.dumps({"execute": name, "arguments": args}).encode() + b"\n")
        self.task.stdin.flush()
        while True:
            line = self.task.stdout.readline()
            assert line, self.err.read_text()
            event = json.loads(line)
            if "return" in event:
                return event["return"]
            if "error" in event:
                raise RuntimeError(event["error"])

    def read(self, name):
        address = self.sym.get(name)
        assert address, f"Missing or ambiguous symbol {name}"
        line = self.request("human-monitor-command", **{"command-line": f"xp /1wx 0x{address:x}"})
        return int(line.split(":")[-1].strip(), 16)

    def trace(self):
        return self.uart.read_text(errors="replace") if self.uart.exists() else ""

    def wait(self, condition, seconds=45):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            time.sleep(0.25)
            output = self.trace()
            assert not re.search("Guru Meditation|panic'ed|abort\\(\\)|MICA FAIL|Backtrace:", output), output[-1200:]
            status = self.task.poll()
            if status is not None:
                message = f"QEMU exit {status}: {self.err.read_text()}\n{output[-850:]}"
                if status == -signal.SIGSEGV:
                    raise QemuHostCrash(message)
                raise AssertionError(message)
            if condition():
                return
        raise AssertionError(f"Boot timeout\n{self.trace()[-1600:]}\n{self.err.read_text()[-400:]}")

    def close(self):
        if self.task.poll() is None:
            try:
                self.task.communicate(b'{"execute":"quit"}\n',timeout=6)
            except subprocess.TimeoutExpired:
                # A wedged virtual CPU may also block the QMP loop. Preserve
                # the boot failure instead of masking it with a quit timeout.
                pass
            finally:
                if self.task.poll() is None:
                    self.task.kill()
                    self.task.wait()
        self.task.stdin.close()
        self.task.stdout.close()

    def __exit__(self, exc, val, tb):
        self.close()


def image(path, folder):
    original = folder / f"{APP}.merged.bin"
    assert original.stat().st_size == 32 << 20
    shutil.copyfile(original, path)
    assert path.read_bytes()[AREA:END] == b"\xff" * (END - AREA)


def boot(path, folder, expected, clean=False):
    with Machine(path, folder) as vm:
        vm.wait(lambda: vm.read("rtc_stage") >= 2 and vm.read("(anonymous namespace)::state") in (1, 8))
        assert vm.trace().count("SPI_FLASH_BOOT") == 1, vm.trace()
        assert not vm.read("Mica::storageError") & 255
        # A blank first boot logs two failed mounts before creating LittleFS.
        # Capture the recorder's final state, not just those startup messages.
        state = vm.read("(anonymous namespace)::state")
        error = vm.read("(anonymous namespace)::error")
        available = vm.read("(anonymous namespace)::availableBytes")
        message = (f"Recorder state={state}, error={error}, available={available}, "
                   f"expected state={expected}, clean boot={clean}\n{vm.trace()}")
        assert state == expected, message
        assert error == (3 if expected == 8 else 0), message
        scratch = vm.read("scratch_ptr")
        assert 0x3C000000 < scratch < 0x3E000000 and scratch == vm.read("global_stack")
        if expected == 1:
            assert available >= 15 << 20, message
        if clean:
            assert "mount failed" not in vm.trace()
        assert "esp_core_dump_flash: Incorrect size" not in vm.trace()


def run():
    folder = BUILD / "firmware"
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / "flash.bin"
        image(path, folder)
        boot(path, folder, 1)
        first = path.read_bytes()
        assert b"littlefs" in first[AREA:AREA + 4096]
        assert first[0x9000:0xa000] != b"\xff" * 4096
        print("ESP32-S3 release image: SPI boot, 8 MiB OPI PSRAM, NVS and fresh LittleFS above 16 MiB OK", flush=True)
        boot(path, folder, 1, clean=True)
        assert first[AREA:END] == path.read_bytes()[AREA:END]
        print("ESP32-S3 restart: clean mount and unchanged empty volume OK", flush=True)
        image(path, folder)
        with path.open("r+b") as flash:
            # Put the only non-erased byte near the far end of the partition.
            flash.seek(END - 2)
            flash.write(b"\xa5")
        before = path.read_bytes()
        boot(path, folder, 8)
        assert before[AREA:END] == path.read_bytes()[AREA:END]
        print("ESP32-S3 unrecognised data: recorder unavailable, all existing bytes preserved", flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O so assertions are enabled")
    run()
