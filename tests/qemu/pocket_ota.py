"""Send the signed APK's real OTA payload to the opt-in QEMU lab guest."""
import subprocess
import tempfile
import zipfile
from pathlib import Path
from smoke import APP, BUILD, Machine, QEMU, ROOT, image, symbols


def run(folder):
    sim = QEMU / "test-firmware"
    flash = folder / "ota.bin"
    image(flash, sim)
    with flash.open("r+b") as output:
        output.seek(0x910000)
        output.write(b"MBKBLE01")
    socket = folder / "ota.sock"
    apk = BUILD / "android/Mica-candidate.apk"
    with zipfile.ZipFile(apk) as package:
        body = package.read("assets/pocket.bin")
    assert body == (BUILD / "firmware" / (APP + ".bin")).read_bytes()
    release = symbols(BUILD / "firmware")
    log = folder / "client.log"
    with log.open("wb") as out:
        job = subprocess.Popen(["java", "-ea", "-cp", str(folder), "cat.micaos.pocket.OtaCheck",
                                str(apk), str(socket)], stdin=subprocess.PIPE, stdout=out)
        try:
            import time
            for _ in range(120):
                if log.read_text().startswith("READY") or job.poll() is not None:
                    break
                time.sleep(0.1)
            assert job.poll() is None and socket.exists()
            # Use the same instruction clock as online.py. Parallel translation
            # can abort the host just as the guest starts verifying the update.
            with Machine(flash, sim, deterministic=True, uart1=socket) as vm:
                try:
                    vm.wait(lambda: "MICA USB READY" in vm.trace())
                    job.stdin.write(b"go\n")
                    job.stdin.close()
                    offset = 0

                    def finished():
                        nonlocal offset
                        current = log.read_text()
                        if len(current) > offset:
                            print(current[offset:].rstrip(), flush=True)
                            offset = len(current)
                        return job.poll() is not None

                    vm.wait(finished, 2400)
                    assert job.returncode == 0 and "MICA POCKET OTA PASS" in log.read_text()
                    with flash.open("rb") as f:
                        f.seek(0x490000)
                        assert f.read(len(body)) == body
                    vm.wait(lambda: vm.trace().count("SPI_FLASH_BOOT") >= 2, 55)
                    vm.sym = release
                    vm.wait(lambda: vm.read("rtc_stage") >= 2 and vm.read("Mica::otaPending") & 255 == 1, 55)
                    vm.request("stop")
                    print("Verified identical slot and boot. Cutting power before validation.")
                except BaseException:
                    print(vm.trace()[-870:])
                    raise
        finally:
            job.kill()
            job.wait()
    with Machine(flash, sim, deterministic=True, uart1=None) as vm:
        vm.wait(lambda: "MICA USB READY" in vm.trace())
        print("MICA POCKET OTA rollback PASS", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        src = ROOT / "companion/android/src/cat/micaos/pocket"
        subprocess.run(["javac", "-d", work, *(str(src/(name+".java")) for name in
                       ("BackupSerial", "BackupWire", "UsbFirmware", "EspUsb", "WatchSettings", "UpdateWire")),
                       str(ROOT/"tests/portable/PortableCheck.java"), str(ROOT/"tests/portable/OtaCheck.java")], check=True)
        run(Path(work))
