"""Exercise Web Serial or Web Bluetooth with the instrumented Xtensa guest."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from smoke import Machine, QEMU, ROOT, image

sys.path.insert(0,str(ROOT/"tools"/"openclaw"))
import bridge


def run(folder,bluetooth=False):
    sim=QEMU/"test-firmware"
    path=folder/"usb.bin"
    image(path,sim)
    with path.open("r+b") as output:
        output.seek(0x910000)
        output.write(b"MICABLE1" if bluetooth else b"MICAUSB1")
    sock=folder/"console.sock"
    state=folder/"bridge"
    bridge.initialize(state,"192.168.11.67")
    link=bridge.watch_link(state,8765)
    digest=hashlib.sha256((sim/"HaloWatch.ino.bin").read_bytes()).hexdigest()
    script="bluetooth.mjs" if bluetooth else "serial.mjs"
    job=subprocess.Popen(["node",str(ROOT/"installer/fixtures"/script),str(sock)],
                         cwd=ROOT,stdin=subprocess.PIPE,stdout=subprocess.PIPE)
    try:
        assert job.stdout.readline().strip()==b"READY"
        with Machine(path,sim,uart1=sock) as vm:
            try:
                vm.wait(lambda:"MICA USB READY" in vm.trace())
                data=json.dumps(dict(link=link,digest=digest)).encode()+b"\n"
                out,_=job.communicate(data,timeout=195)
                print(out.decode(errors="replace").strip())
                assert job.returncode==0
                assert vm.trace().count("MICA USB confirmed")==(24 if bluetooth else 15)
                assert all(x not in vm.trace() for x in (link["token"],"ExampleOnly","Taller-sample","phone-sample","Forgotten","copy-local-123","test-copy","Regar","Pa i cafè"))
                print("\n".join(line for line in vm.trace().splitlines() if "MICA USB" in line))
            except BaseException:
                print(vm.trace()[-1200:].replace(link["token"],"REDACTED"))
                raise
        # A cold boot reads the saved NVS, Studio files and Casa record back.
        with Machine(path,sim) as vm:
            vm.wait(lambda:"MICA USB REBOOT OK" in vm.trace())
            print("Mica Web · Chromium, Xtensa, cold boot, settings, BOOT, watch credentials, menu, MICA1, MICA2 app, relocated face, Casa, Pomodoro, Tasques, private task list and pet OK")
    finally:
        if job.poll() is None:job.kill()
        job.wait()


if __name__=="__main__":
    if not __debug__:raise SystemExit("Run with assertions enabled")
    with tempfile.TemporaryDirectory(prefix="mica-usb-",dir="/tmp") as temp:
        run(Path(temp),"--bluetooth" in sys.argv)
