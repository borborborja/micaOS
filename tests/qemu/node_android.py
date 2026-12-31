"""Run after check_android.sh on the same disposable emulator."""
import asyncio
import base64
from pathlib import Path
import re
import secrets
import struct
import subprocess
import sys
import tempfile
import time

from node import ORIGIN, encode, run


async def android(guest, gateway, root, port, first=True):
    gateway.pending_chat=first
    gateway.reject_chat=first
    await guest.command("bond")
    if first:
        await guest.command("W"+b"Sl12".hex())
        await guest.command("is-speech-12")
    ca = (root / "ca.pem").read_bytes()
    def setup(token):
        code=encode(dict(url=ORIGIN, bootstrapToken=token,expiresAtMs=int(time.time()*1000)+360000))
        return base64.urlsafe_b64encode(code.encode()).rstrip(b"=") if first else b""
    if first:gateway.recovery_code=secrets.token_urlsafe(32)
    text,recovery=setup(gateway.code),setup(gateway.recovery_code)
    outcome = asyncio.get_running_loop().create_future()

    async def transport(reader,writer):
        writer.write(struct.pack("!H",len(ca))+ca+struct.pack("!H",len(text))+text+
                     struct.pack("!H",len(recovery))+recovery)
        async def watch_to_pocket():
            while True:
                data=await guest.frames.get()
                writer.write(struct.pack("!H",len(data))+data)
                await writer.drain()

        async def approve():
            await guest.watch(lambda row:row[0]=="1" and row[-1]=="visible")
            assert not gateway.roles
            await guest.command("allow")
            await guest.watch(lambda row:row[0]!="1")
            await guest.watch(lambda row:row[0]=="1" and row[-1]=="visible")
            assert gateway.id and gateway.roles and "operator" not in gateway.roles
            await guest.command("allow")

        tasks=[asyncio.create_task(watch_to_pocket())]
        if first:tasks.append(asyncio.create_task(approve()))
        try:
            while length := int.from_bytes(await reader.readexactly(2),"big"):
                assert 2<length<=172
                frame=await reader.readexactly(length)
                await guest.command("W"+frame.hex())
            outcome.set_result(True)
        except Exception as error:
            outcome.set_exception(error)
        finally:
            for t in tasks:t.cancel()
            await asyncio.gather(*tasks,return_exceptions=True)
            writer.close()

    serial=sys.argv[1]
    if not re.fullmatch(r"emulator-[0-9]+",serial):
        raise SystemExit("Pass a disposable Android emulator")
    adb=["adb","-s",serial]
    assert subprocess.check_output(adb+["shell","getprop","ro.kernel.qemu"]).strip()==b"1"
    async with await asyncio.start_server(transport,"127.0.0.1",0) as server:
        host=server.sockets[0].getsockname()[1]
        installed=[]
        try:
            for source,target in ((8123,port),(31856,host)):
                local="tcp:"+str(source)
                subprocess.run(adb+["reverse","--no-rebind",local,"tcp:"+str(target)],check=True)
                installed.append(local)
            app=await asyncio.create_subprocess_exec(*adb,"shell","am","instrument","-w","-e","node","31856",
                "cat.micaos.pocket.test/cat.micaos.pocket.Check",stdout=asyncio.subprocess.PIPE)
            try:
                output,_=await asyncio.wait_for(app.communicate(),65)
                print(output.decode().strip())
                assert b"MICA NODE ANDROID PASS" in output
                assert not gateway.recovery_code
                await asyncio.wait_for(outcome,4)
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
        finally:
            for remove in installed:subprocess.run(adb+["reverse","--remove",remove],check=True)
            await guest.command("drop")


if __name__=="__main__":
    if not __debug__:raise SystemExit("Run with assertions enabled")
    with tempfile.TemporaryDirectory(prefix="mica-android-node-",dir="/tmp") as work:
        asyncio.run(run(Path(work),mobile=android))
