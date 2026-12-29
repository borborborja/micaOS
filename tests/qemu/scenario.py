#!/usr/bin/env python3
"""Exercise the two real cores with virtual hardware. No host files are logged."""
from pathlib import Path
import tempfile
import hashlib
from smoke import Machine, QEMU, image


def run():
    folder = QEMU / "test-firmware"
    expected = "MICA IMAGE " + hashlib.sha256((folder / "HaloWatch.ino.bin").read_bytes()).hexdigest()
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / "flash.bin"
        image(path, folder)
        with Machine(path, folder) as vm:
            try:
                vm.wait(lambda: "cut power during recording" in vm.trace(), seconds=130)
                assert expected in vm.trace()
                assert "MICA SIM Opus" in vm.trace()
                assert "mic off, pause, resume and stop paused OK" in vm.trace()
                assert "swipe, inbox, brightness, BOOT and lamp OK" in vm.trace()
                assert "home hold, add, move and save OK" in vm.trace()
                assert "screen PIN saved" in vm.trace()
                assert "seek forward and back in Opus OK" in vm.trace()
                assert "stereo output, failed transfer, mute and retry OK" in vm.trace()
                assert "MICA SIM audio started under pressure" in vm.trace()
                # Stop the CPU before the app can close its pending note.
                vm.request("stop")
            finally:
                print(vm.trace()[-1600:], flush=True)
        with Machine(path, folder) as vm:
            try:
                vm.wait(lambda: "restored preferences and recovered note" in vm.trace(), seconds=100)
                assert expected in vm.trace()
                assert "mount failed" not in vm.trace()
                assert "gestures and lamp preferences restored" in vm.trace()
                assert "custom home restored" in vm.trace()
                assert "screen PIN verified" in vm.trace()
                assert "durable reminder, due on clock sync, dismissal committed" in vm.trace()
            finally:
                print(vm.trace()[-1600:], flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O so assertions are enabled")
    run()
