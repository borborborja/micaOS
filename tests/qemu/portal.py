#!/usr/bin/env python3
"""Exercise the actual HTTPd, lwIP, LittleFS and OTA API entirely inside Xtensa."""
import argparse
from pathlib import Path
import tempfile
import subprocess
import hashlib
import struct
import zlib
import sys
from smoke import APP, BUILD, Machine, QEMU, QemuHostCrash, ROOT, image, symbols

sys.path.insert(0,str(ROOT / "tools"))
import package_installer
import sign_ota


def run(sim):
    version=package_installer.firmware_version()
    chosen=BUILD / f"micaOS-{version}.mica"
    release=(BUILD / "firmware" / f"{APP}.bin").read_bytes()
    blob=chosen.read_bytes() if chosen.exists() else b""
    if blob[sign_ota.HEADER:]!=release:
        blob=sign_ota.package(release,version)
    sign_ota.verify(blob,BUILD / "mica/ota-public.pem",sign_ota.revision(version))
    fingerprint=hashlib.sha256(release).hexdigest()[:16]
    print(f"Portal {sim.name} -> {version} · {fingerprint}",flush=True)
    with tempfile.TemporaryDirectory() as work:
        path=Path(work)/"flash.bin"
        image(path,sim)
        with path.open("r+b") as output:
            # Populate the optional music slot only on the disposable VM.
            assert len(blob)<0x500000
            output.seek(0x910000)
            output.write(blob)
            # Exercise the actual catalogue and the byte-exact Pocket exports.
            apps=sorted(p for p in (ROOT/"apps").glob("*.micaapp") if p.stem not in ("casa", "pomodoro", "tasques"))
            assert len(apps)==8 and apps[0].name=="aigua.micaapp"
            sample=Path(work)/"Sol.micapet"
            subprocess.run(["node",ROOT/"tests/smooth.cjs",sample],check=True)
            contents=[sample.read_bytes(),*(app.read_bytes() for app in apps)]
            assert 65535<len(contents[0])<=768*1024
            for name,crc in (("Troc",0x972bc072),("Xispa",0x31594954)):
                pet=(ROOT/"mascotes"/f"{name}.micapet").read_bytes()
                assert len(pet)==51326 and zlib.crc32(pet)==crc
                contents.append(pet)
            designs=sorted((ROOT/"designs"/"faces").glob("*.micaface"))
            assert [p.stem for p in designs]==["marea","meridia","radar","refugi"]
            dest=Path(work)/"designs"
            subprocess.run(["node",ROOT/"sdk/mica.cjs","build",dest,*designs],check=True)
            contents.extend((dest/("face-"+p.stem+".mic2")).read_bytes() for p in designs)
            output.seek(0x910000+0x500000)
            for item in contents:
                output.write(struct.pack("<I",len(item)))
                output.write(item)
            assert output.tell()<0x1010000
        with Machine(path,sim) as vm:
            try:
                vm.wait(lambda: "MICA WEB first session checked" in vm.trace(),seconds=420)
                # The guest leaves the cancelled slot intact for two seconds.
                # Read it immediately. The QR buffers are immutable by now.
                # Avoid stopping and resuming both Xtensa CPUs while the Mac
                # is checking the QR images and loading the new ELF symbols.
                with path.open("rb") as f:
                    f.seek(0x490000)
                    assert f.read(len(release))==release
                print(f"OTA slot byte comparison OK: {len(release)} bytes",flush=True)
                frames=Path(work)/"screens.raw"
                address=vm.read("testQRFrames")
                assert 0x3c000000<address<0x3e000000
                vm.request("pmemsave",val=address,size=2*466*466*2,filename=str(frames))
                subprocess.run(["node",ROOT / "installer/qr-check.mjs",frames,QEMU],check=True)
                for check in ("PIN lockout", "priority, motion, diagnostics and atomic calendar OK", "MPX2 via AP OK",
                              "known networks, revision, privacy, alarm sound and torch OK", "profile OK", "24 full rows through PIN panel", "Opus transfer", "app v2, state and pet installed", "8 apps, 2 Android pets", "4 MICA2 faces and shortcuts", "home pages verified over HTTP", "signature rejected",
                              f"review {fingerprint}", "cancellation kept app0"):
                    assert check in vm.trace(),check
                release_symbols=symbols(BUILD / "firmware")
                vm.wait(lambda: f"approving {fingerprint} from app0" in vm.trace(),seconds=160)
                vm.wait(lambda: vm.trace().count("SPI_FLASH_BOOT")>=2,seconds=50)
                vm.sym=release_symbols
                vm.wait(lambda: vm.read("rtc_stage")>=2 and vm.read("Mica::otaPending")&255==1,seconds=45)
                vm.request("stop")
                print("Verified reboot into the unmodified OTA image. Interrupting power before approval.",flush=True)
            finally:
                print("\n".join(line for line in vm.trace().splitlines() if "MICA " in line)[-2400:],flush=True)
        with Machine(path,sim) as vm:
            vm.wait(lambda: "automatic rollback to app0 kept two notes and settings" in vm.trace())
            assert "removed app and pet" in vm.trace()
            print(next(line for line in vm.trace().splitlines() if "removed app and pet" in line),flush=True)
            print("MICA WEB automatic rollback, recordings and settings after interrupted upgrade OK",flush=True)


if __name__=="__main__":
    if not __debug__:
        raise SystemExit("Run without -O so assertions are enabled")
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--from-firmware",type=Path,default=QEMU/"test-firmware",
                     help="Instrumented app0 folder from an earlier compatible version")
    firmware = cli.parse_args().from_firmware
    try:
        run(firmware)
    except QemuHostCrash as failure:
        # A host crash can leave flash writes incomplete. Repeat the whole
        # scenario with a fresh image. Guest errors and timeouts still fail.
        print(f"{failure}\nQEMU crashed on the host. Retrying once with a fresh flash image.", flush=True)
        run(firmware)
