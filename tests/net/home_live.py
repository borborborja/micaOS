#!/usr/bin/env python3
"""Exercise Casa against a fresh loopback-only Home Assistant Core, never a user's account."""
import asyncio
import json
from contextlib import asynccontextmanager
from datetime import timedelta
import os
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile

from aiohttp.test_utils import TestServer
from aiohttp import ClientSession
from homeassistant import auth, bootstrap, config_entries, core, loader
from homeassistant.auth import const, models
from homeassistant.components import api, camera
from homeassistant.components.http.server import HomeAssistantHTTP
from homeassistant.const import __version__ as version
from homeassistant.setup import async_setup_component
from homeassistant.util.ssl import SSLProfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "openclaw"))
from bridge import new_authority

ENTITY = "input_boolean.llum_de_prova"


class Pattern(camera.Camera):
    """Test pattern generated without opening a capture device, file camera or RTSP feed."""
    _attr_frame_interval=0.32

    def __init__(self, entity, frames):
        super().__init__()
        self.entity_id=entity
        self.frames=frames
        self.queries=0
        self.streams=0

    async def async_camera_image(self, width=None, height=None):
        self.queries+=1
        return self.frames[self.queries%len(self.frames)]

    async def handle_async_mjpeg_stream(self,request):
        self.streams+=1
        if self.entity_id=="camera.foto":return None
        return await super().handle_async_mjpeg_stream(request)


class Cabinet:
    def __init__(self):
        # Pure-color baseline JPEGs with known pixels, different every frame.
        frames=[subprocess.check_output(["ffmpeg","-v","error","-f","lavfi","-i",
                    "color=c="+color+":s=640x480:r=1","-frames:v","1","-c:v","mjpeg",
                    "-pix_fmt","yuvj420p","-q:v","3","-f","image2pipe","-"])
                for color in ("red","lime","blue")]
        assert all(frame.startswith(b"\xff\xd8") and frame.endswith(b"\xff\xd9") for frame in frames)
        self.items={entity:Pattern(entity,frames) for entity in ("camera.entrada","camera.foto","camera.inactiva")}

    def get_entity(self,entity_id):
        return self.items.get(entity_id)


@asynccontextmanager
async def laboratory(directory):
    """Load only the registries, HTTP views, auth backend and an in-memory helper."""
    hass = core.HomeAssistant(str(directory))
    hass.config.skip_pip = True
    loader.async_setup(hass)
    config = {"input_boolean": {"llum_de_prova": {"name": "Llum de prova", "initial": False}}}
    hass.config_entries = config_entries.ConfigEntries(hass, config)
    await loader.async_get_custom_components(hass)
    assert await bootstrap.async_load_base_functionality(hass)
    hass.auth = await auth.auth_manager_from_config(hass, [], [])
    await hass.auth.async_create_user("Local owner")
    hass.http = HomeAssistantHTTP(hass, None, None, None, ["127.0.0.1"], 0, [], SSLProfile.INTERMEDIATE_V6)
    await hass.http.async_initialize(cors_origins=[], use_x_forwarded_for=False,
                                     login_threshold=-1, is_ban_enabled=False, use_x_frame_options=True)
    assert await api.async_setup(hass, {})
    cabinet=await asyncio.to_thread(Cabinet)
    hass.http.register_view(camera.CameraImageView(cabinet))
    hass.http.register_view(camera.CameraMjpegStream(cabinet))
    assert await async_setup_component(hass, "input_boolean", config)
    await hass.async_start()
    await hass.async_block_till_done()
    assert hass.states.get(ENTITY).state == "off"
    hass.states.async_set("sensor.temperatura", "21.7", {"unit_of_measurement": "°C"})
    hass.states.async_set("sensor.buit", "unavailable")
    new_authority(directory, "127.0.0.1")
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(directory/"server.pem", directory/"server-key.pem")
    service = TestServer(hass.http.app, host="127.0.0.1")
    await service.start_server(ssl=tls)
    try:
        yield hass, service.port, cabinet
    finally:
        await service.close()
        await hass.async_stop(force=True)


async def issue(hass, group):
    account = await hass.auth.async_create_user("Watch lab " + group, group_ids=[group])
    assert not account.is_admin and not account.is_owner
    refresh = await hass.auth.async_create_refresh_token(
        account, client_name="micaOS disposable test", token_type=models.TOKEN_TYPE_LONG_LIVED_ACCESS_TOKEN,
        access_token_expiration=timedelta(minutes=10))
    return refresh, hass.auth.async_create_access_token(refresh)


async def verify(directory, hass, port):
    grant, token = await issue(hass, const.GROUP_ID_USER)
    _, reader = await issue(hass, const.GROUP_ID_READ_ONLY)
    base = f"https://127.0.0.1:{port}/api/"
    tls = ssl.create_default_context(cafile=str(directory/"ca.pem"))
    async with ClientSession() as session:
        async def call(key, enabled=None):
            options = {"ssl":tls,"headers":{"Authorization":"Bearer "+key}}
            if enabled is None:
                async with session.get(base+"states/"+ENTITY, **options) as response:
                    return response.status
            path="services/input_boolean/turn_"+("on" if enabled else "off")
            async with session.post(base+path, json={"entity_id":ENTITY}, **options) as response:
                return response.status
        stream=base+"camera_proxy_stream/camera.entrada"
        headers={"Authorization":"Bearer "+token}
        async with session.get(stream,ssl=tls,headers=headers) as response:
            assert response.status==200 and response.content_type=="multipart/x-mixed-replace"
            assert b"\xff\xd8" in await response.content.readexactly(128)
        async with session.get(base+"camera_proxy/camera.foto?width=400&height=300",ssl=tls,headers=headers) as response:
            assert response.status==200 and (await response.read()).endswith(b"\xff\xd9")
        assert await call(token)==200
        assert await call(reader,True)==401
        assert await call(token,True)==200
        assert hass.states.get(ENTITY).state=="on"
        assert await call(token,False)==200
        assert hass.states.get(ENTITY).state=="off"
        hass.auth.async_remove_refresh_token(grant)
        assert await call(token)==401
        async with session.get(stream,ssl=tls,headers=headers) as response:
            assert response.status==401
        print(f"Home Assistant {version} · direct TLS, helper, camera proxies, read-only and revocation OK")


async def tunnel(reader, writer, port):
    """Frame a sequence of raw TCP connections. No HTTP, keys or TLS termination here."""
    async def length():
        return int.from_bytes(await reader.readexactly(2), "little")

    async def downstream(remote):
        try:
            while data := await remote.read(1024):
                writer.write(len(data).to_bytes(2, "little") + data)
                await writer.drain()
        except (ConnectionError, asyncio.IncompleteReadError):
            pass
        writer.write(b"\x00\x00")
        await writer.drain()

    try:
        while await length() == 65535:
            remote, sender = await asyncio.open_connection("127.0.0.1", port)
            transfer=asyncio.create_task(downstream(remote))
            try:
                while size := await length():
                    assert size<=1024
                    chunk=await reader.readexactly(size)
                    try:
                        sender.write(chunk)
                        await sender.drain()
                    except ConnectionError:
                        pass
            finally:
                sender.close()
                await transfer
    except (ConnectionError, asyncio.IncompleteReadError):
        pass
    finally:
        writer.close()


async def xtensa(directory, hass, port, cabinet):
    import struct
    import time
    sys.path.insert(0,str(ROOT/"tests"/"qemu"))
    from smoke import Machine, QEMU, image
    _, control=await issue(hass, const.GROUP_ID_USER)
    _, reader=await issue(hass, const.GROUP_ID_READ_ONLY)
    grant, revoked=await issue(hass, const.GROUP_ID_USER)
    hass.auth.async_remove_refresh_token(grant)
    origin=directory/"ca.pem"
    other=directory/"other"
    other.mkdir()
    new_authority(other,"127.0.0.1")

    def profile(token, *, sensors=False, ca=origin):
        fields=["MHA1","1","1","127.0.0.1","8123","4" if sensors else "1",ENTITY,"Llum","1"]
        if sensors:
            fields+=["sensor.temperatura","Cuina","0","sensor.buit","Buit","0","sensor.inexistent","Absent","0"]
        return ("\n".join(fields+[token,""])).encode()+ca.read_bytes()

    def cameras(key):
        fields=["MHA1","1","1","127.0.0.1","8123","3","camera.entrada","Entrada","0",
                "camera.foto","Sense flux","0","camera.inactiva","Captures","2"]
        return ("\n".join(fields+[key,""])).encode()+origin.read_bytes()
    activity=[]
    @core.callback
    def changed(event):
        if event.data.get("entity_id")==ENTITY:
            activity.append(event.data["new_state"].state)
    unsubscribe=hass.bus.async_listen("state_changed",changed)
    assert hass.states.get(ENTITY).state=="off"
    path=directory/"flash.bin"
    sim=QEMU/"test-firmware"
    image(path,sim)
    with path.open("r+b") as output:
        output.seek(0x910000)
        output.write(b"MICACASA"+struct.pack("<I",int(time.time())))
        for item in ((ROOT/"apps/casa.micaapp").read_bytes(),profile(control,sensors=True),
                     profile(reader),profile(revoked),profile(control,ca=other/"ca.pem"),cameras(control),cameras(revoked)):
            output.write(struct.pack("<I",len(item)))
            output.write(item)
    socket_path=directory/"opaque.sock"
    server=await asyncio.start_unix_server(lambda r,w:tunnel(r,w,port),path=socket_path)
    async with server:
        with Machine(path,sim,uart1=socket_path) as vm:
            try:
                await asyncio.to_thread(vm.wait,lambda:"MICA HOME PASS" in vm.trace(),240)
                assert all(message in vm.trace() for message in (
                    "single POST","verified OFF","read-only denied","revoked denied","wrong CA denied","MICA CAMERA PASS","revoked camera denied"))
                assert all(token not in vm.trace() for token in (control,reader,revoked))
            finally:
                print("\n".join(line for line in vm.trace().splitlines() if line.startswith(("MICA HOME","MICA CAMERA"))),flush=True)
                unsubscribe()
    assert cabinet.items["camera.entrada"].streams==2
    assert cabinet.items["camera.foto"].streams==1 and cabinet.items["camera.foto"].queries>=3
    assert not cabinet.items["camera.inactiva"].streams and cabinet.items["camera.inactiva"].queries>=2
    assert activity==["on","off"],activity
    assert hass.states.get(ENTITY).state=="off"
    print(f"ESP32-S3 QEMU ↔ Home Assistant {version} · real TLS, readbacks, access limits and cleanup OK")


async def browser(directory,hass,port,cabinet):
    """Use a throwaway principal delivered over stdin, never in argv or a web URL."""
    grant,token=await issue(hass,const.GROUP_ID_USER)
    changes=[]
    def record(event):
        if event.data.get("entity_id")==ENTITY:changes.append(event.data["new_state"].state)
    listen=hass.bus.async_listen("state_changed",record)
    for name in cabinet.items:
        hass.states.async_set(name,"idle",{"friendly_name":name.split(".")[1].title(),"access_token":"private-attribute"})
    before={id:(camera.queries,camera.streams) for id,camera in cabinet.items.items()}
    try:
        job=await asyncio.create_subprocess_exec("node",str(ROOT/"installer/fixtures/home.mjs"),cwd=ROOT,
            stdin=asyncio.subprocess.PIPE)
        data=dict(url=f"https://127.0.0.1:{port}",token=token,cert=(directory/"ca.pem").read_text())
        await asyncio.wait_for(job.communicate(json.dumps(data).encode()),130)
        assert not job.returncode,"The browser did not complete the Home Assistant checks."
        assert changes==["on","off"],changes
        assert cabinet.items["camera.entrada"].streams>before["camera.entrada"][1]
        assert cabinet.items["camera.foto"].queries>before["camera.foto"][0]
        unused=cabinet.items["camera.inactiva"]
        assert (unused.queries,unused.streams)==before["camera.inactiva"]
        print("Mica Web · Chromium, Home Assistant TLS, exact control, MJPEG and JPEG fallback OK")
    finally:
        listen()
        hass.auth.async_remove_refresh_token(grant)
        if "job" in locals() and job.returncode is None:
            job.terminate()
            await job.wait()


async def main():
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu",action="store_true",help="exercise the ESP32-S3 build over the loopback tunnel")
    parser.add_argument("--web",action="store_true",help="exercise the browser against the loopback Home Assistant instance")
    args=parser.parse_args()
    if not __debug__:
        raise SystemExit("Run without -O so assertions are enabled")
    os.umask(0o077)
    with tempfile.TemporaryDirectory(prefix="mica-casa-",dir="/tmp") as work:
        path=Path(work)
        async with laboratory(path) as (hass,port,cabinet):
            await verify(path,hass,port)
            # The board checks exact totals including the initial direct probe.
            # The browser compares deltas, so it can also run after the board.
            if args.qemu:
                await xtensa(path,hass,port,cabinet)
            if args.web:
                await browser(path,hass,port,cabinet)


if __name__=="__main__":
    asyncio.run(main())
