"""Round-trip Android's archive transport through the Xtensa guest and reboot."""
import subprocess
import tempfile
from pathlib import Path
from smoke import Machine, QEMU, ROOT, image


def run(folder, mode):
    sim = QEMU / "test-firmware"
    flash = folder / f"{mode}.bin"
    image(flash, sim)
    with flash.open("r+b") as output:
        output.seek(0x910000)
        output.write(b"MBKBLE01" if mode == "ble" else b"MBKUSB01")
    for restart in range(2):
        socket = folder / f"{mode}-{restart}.sock"
        job = subprocess.Popen(["java", "-ea", "-cp", str(folder), "cat.micaos.pocket.PortableCheck",
                                str(socket), mode, str(restart)], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        try:
            assert job.stdout.readline().strip() == b"READY"
            with Machine(flash, sim, uart1=socket) as vm:
                try:
                    vm.wait(lambda: "MICA USB READY" in vm.trace())
                    data, _ = job.communicate(b"go\n", timeout=160)
                    print(data.decode().strip())
                    assert job.returncode == 0
                    assert not any(word in vm.trace() for word in ("only-a-fixture", "Synthetic", "Guru Meditation"))
                except BaseException:
                    print(vm.trace()[-820:].replace("only-a-fixture", "<fixture>"))
                    raise
        finally:
            job.kill()
            job.wait()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        path = Path(work)
        src = ROOT/"companion/android/src/cat/micaos/pocket"
        subprocess.run(["javac", "-d", work, *(str(src/(name+".java")) for name in
                       ("BackupSerial", "BackupWire", "UsbFirmware", "EspUsb", "WatchSettings")),
                       str(ROOT/"tests/portable/PortableCheck.java")], check=True)
        for channel in ("usb", "ble"):
            run(path, channel)
