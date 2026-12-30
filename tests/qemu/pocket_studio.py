"""Use the Android cable codec and the running Studio firmware on disposable flash."""
from pathlib import Path
import socket
import subprocess
import tempfile

from smoke import Machine, QEMU, ROOT, image


def run(folder):
    sim = QEMU / "test-firmware"
    flash = folder / "studio.bin"
    image(flash, sim)
    with flash.open("r+b") as output:
        output.seek(0x910000)
        # A normal Pocket connection keeps Radio::Phone even when idle.
        # Keep it reserved for this entire USB test. browser_usb.py covers Off.
        output.write(b"MICAUSBP")
    android = ROOT / "companion/android/src/cat/micaos/pocket"
    sources = [android / (name + ".java") for name in ("EspUsb", "UsbFirmware", "StudioSerial")]
    sources.append(ROOT / "tests/usb/StudioGuest.java")
    subprocess.run(["javac", "--release", "8", "-encoding", "UTF-8", "-d", folder, *sources], check=True)
    index = ROOT / "catalogue/index.micarepo"
    items = {}
    for row in index.read_text().splitlines()[1:]:
        kind, key, _, _, crc, digest, *_ = row.split("|")
        items[key] = f"{kind[0].upper()},{crc},{index.parent / 'data' / (digest + '.bin')}"
    args = [items[key] for key in ("daus", "aire_litoral", "pet_8452632e")]
    for code, key in (("U", "pet_972bc072"), ("V", "pet_31594954")):
        args.append(code + items[key][1:])
    path = folder / "console.sock"
    with socket.socket(socket.AF_UNIX) as server:
        server.bind(str(path))
        server.listen(1)
        server.settimeout(15)
        with Machine(flash, sim, uart1=path) as vm, server.accept()[0] as wire:
            vm.wait(lambda: "MICA USB READY" in vm.trace())
            assert "MICA USB PHONE IDLE" in vm.trace()
            try:
                subprocess.run(["java", "-cp", folder, "cat.micaos.pocket.StudioGuest", *args],
                               stdin=wire, stdout=wire, check=True, timeout=160)
                assert vm.trace().count("MICA USB confirmed") == len(args)
                assert "MICA FAIL" not in vm.trace()
            finally:
                print("\n".join(line for line in vm.trace().splitlines() if "MICA USB" in line))
    print("MICA STUDIO USB PASS · Android driver, running ESP32-S3, app, watch face, three pets and inventory")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    with tempfile.TemporaryDirectory(prefix="mica-studio-", dir="/tmp") as work:
        run(Path(work))
