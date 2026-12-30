"""Instrument the unmodified Android APK against micaOS with a virtual LE controller.

Only tests launched by tools/check_android_ble.sh run here. The control socket
models watch touches and reads synthetic assertions. The app always uses GATT
for its data. The test control endpoint is ephemeral, authenticated and loopback-only.
"""
import asyncio
import contextlib
import logging
import os
from pathlib import Path
import re
import secrets
import subprocess
import time

from bumble import att, core, device, gatt, hci, pairing
from bumble.transport import open_transport

ADB = ["adb", "-s", "emulator-5678"]
TEST = "cat.micaos.pocket.test/cat.micaos.pocket.Check"
LAN = os.environ.get("MICA_TEST_LAN") == "1"
PERMITTED = {"yes", "no", "glass", "lock", "unlock", "permit-notes", "speak-blocked", "speak-battery", "speak-sum", "speak-silent", "speak-original",
             "speak-nosignal", "wake-permit", "wake-add", "wake-stop", "wake-hold", "clock-stop", "always-on",
             "diagnostics", "diag-off", "diag-marker", "picture", "answer", "dismissboth", "node-show", "node-decline",
             "rememberchat", "rememberother", "snapshotcount", "dismissold"}
if LAN:
    PERMITTED.update(("plug", "home", "untrust", "full", "unplug", "ble-first", "wifi-first"))
STAMP = time.monotonic()


def note(*items):
    print(f"BLE {time.monotonic()-STAMP:5.1f}s", *items, flush=True)


def adb(*args):
    return subprocess.check_output(ADB + list(args), timeout=12, text=True).strip()


def uuid(n):
    return "818FC000-7191-4918-B703-491A2A69010" + str(n)


class Display(pairing.PairingDelegate):
    def __init__(self):
        super().__init__(self.IoCapability.DISPLAY_OUTPUT_ONLY)
        self.code = ""
        self.prompts = 0

    async def display_number(self, number, digits):
        self.code = str(number).zfill(digits)
        self.prompts += 1
        note("Pairing code displayed on virtual watch")


class Watch:
    def __init__(self, process, transport):
        self.peer = process
        self.display = Display()
        self.address = "E2:" + ":".join(f"{n:02X}" for n in secrets.token_bytes(5))
        self.dev = device.Device.with_hci("micaOS", hci.Address(self.address), transport.source, transport.sink)
        self.dev.gatt_server.max_mtu = 247
        self.dev.pairing_config_factory = lambda _: pairing.PairingConfig(
            sc=True, mitm=True, bonding=True, delegate=self.display,
            identity_address_type=pairing.PairingConfig.AddressType.RANDOM,
        )
        self.chunks, self.bonds, self.pets = 0, 0, 0
        self.denied, self.drops = 0, 0
        self.started = 0
        self.active = None
        self.queue = asyncio.Queue()
        self.ticket = ""
        self.client = False
        self.token = b""
        self.speaking = False
        self.voice_frames = 0
        flags = gatt.Characteristic.Properties
        perms = att.Attribute.Permissions
        rx = gatt.Characteristic(
            uuid(1), flags.WRITE | flags.WRITE_WITHOUT_RESPONSE,
            perms.WRITEABLE | perms.WRITE_REQUIRES_ENCRYPTION | perms.WRITE_REQUIRES_AUTHENTICATION,
            gatt.CharacteristicValue(write=self.written),
        )
        self.tx = gatt.Characteristic(uuid(2), flags.NOTIFY, 0, b"")
        self.dev.add_service(gatt.Service(uuid(0), [rx, self.tx]))
        self.tx.on(self.tx.EVENT_SUBSCRIPTION, self.subscription)
        self.dev.on(self.dev.EVENT_CONNECTION, self.connect)

    def transact(self, value):
        print(value, file=self.peer.stdin, flush=True)
        reply = self.peer.stdout.readline().strip().split()
        if not reply:
            raise RuntimeError("Peripheral closed")
        code = int(reply.pop(0))
        pending = ""
        self.speaking = "v" in reply
        for token in reply:
            if token.startswith("n"):
                self.queue.put_nowait(bytes.fromhex(token[1:]))
            if token.startswith("t"):
                _, kind, crc, size = token[1:].split("=")
                pending = f"{kind}-{int(crc):08x}"
                if self.ticket != pending:
                    note("Watch review", pending, size, "bytes")
        self.ticket = pending
        return code

    def written(self, conn, value):
        if conn is not self.active or not (conn.encryption and conn.authenticated and conn.sc):
            raise att.ATT_Error(error_code=att.ATT_INSUFFICIENT_AUTHENTICATION_ERROR)
        if value.startswith(b"@:"):
            self.chunks += 1
        elif value.startswith(b"@+"):
            self.started = time.monotonic()
            self.chunks = 0
        elif value.startswith(b"@="):
            note("Received", self.chunks, "parts in", round(time.monotonic()-self.started, 2), "s")
            if self.chunks == 325:
                self.pets += 1
        if value[:1] == b"D":
            note("Voice turn finished")
        elif value[:1] == b"K":
            note("Local reading requested")
        if value[:2] in (b"UZ", b"US", b"UA") and re.fullmatch(rb"U[SZA][0-9,]+", value):
            note("Android alarm", value[:2].decode(), "age", int(time.time()) - int(value.split(b",")[1]))
        failure = self.transact("data " + value.hex())
        if failure:
            if value == b"L":
                self.denied += 1
                raise att.ATT_Error(error_code=att.ErrorCode.INSUFFICIENT_AUTHORIZATION)
            else:
                note("Watch refused frame", value[:1], failure)
            raise att.ATT_Error(error_code=att.ErrorCode.UNLIKELY_ERROR)

    def subscription(self, conn, notify, indicate):
        if self.active is conn:
            self.transact("notify" if notify else "unsubscribe")

    def connect(self, conn):
        self.active = conn
        self.transact("connect")

        def encrypted():
            if conn.encryption and conn.authenticated and conn.sc:
                self.bonds += 1
                self.display.code = ""
                note("Encrypted, authenticated LE Secure Connections", self.bonds)
                self.transact("secure")

        def closed(reason):
            self.active = None
            self.drops += 1
            self.transact("disconnect")
            while not self.queue.empty():
                self.queue.get_nowait()

        def mtu():
            note("Negotiated MTU", conn.att_mtu)
            self.transact("mtu " + str(conn.att_mtu))

        conn.on(conn.EVENT_CONNECTION_ATT_MTU_UPDATE, mtu)
        conn.on(conn.EVENT_DISCONNECTION, closed)
        conn.on(conn.EVENT_CONNECTION_ENCRYPTION_CHANGE, encrypted)
        conn.on(conn.EVENT_PAIRING_FAILURE, lambda reason: note("Pairing failed", reason))
        # Withhold the first peripheral security request to exercise the
        # Android PIN prompt even when the controller does not initiate it.
        if self.bonds or os.environ.get("MICA_BLE_PASSIVE") != "1":
            conn.request_pairing()
        else:
            note("Waiting for Pocket to request pairing")

    async def control(self, reader, writer):
        # The random socket is only forwarded to this boot's disposable emulator.
        try:
            token = await asyncio.wait_for(reader.readline(), timeout=4)
            if self.client or not secrets.compare_digest(token, self.token):
                return
            self.client = True
            while raw := await reader.readline():
                query = raw.decode("ascii").strip()
                if query == "address":
                    result = self.address
                elif query == "passkey":
                    result = self.display.code
                elif query == "review":
                    result = self.ticket
                elif query == "denied":
                    result = str(self.denied)
                elif query == "interrupt" and self.active:
                    await self.active.disconnect()
                    result = "ok"
                elif query == "handover" and self.active:
                    # Exercise the real bonded reconnect path with the same
                    # notice and peer-initiated disconnect as a switch to Wi-Fi.
                    if self.transact(query):
                        raise RuntimeError("Handover was refused")
                    await asyncio.sleep(.4)
                    await self.active.disconnect()
                    result = "ok"
                elif query in PERMITTED or re.fullmatch("check-[a-z]+", query):
                    result = "ok" if not self.transact(query) else "no"
                else:
                    raise ValueError("Invalid peripheral control")
                writer.write((result + "\n").encode())
                await writer.drain()
        except (ConnectionError, asyncio.TimeoutError):
            pass
        finally:
            writer.close()
            await writer.wait_closed()

    async def run(self, remote):
        await self.dev.power_on()
        ad = core.AdvertisingData
        data = bytes(ad([(ad.FLAGS, b"\x06"),
                         (ad.COMPLETE_LIST_OF_128_BIT_SERVICE_CLASS_UUIDS, bytes(core.UUID(uuid(0)))),
                         (ad.COMPLETE_LOCAL_NAME, b"micaOS")]))
        await self.dev.start_advertising(advertising_data=data, advertising_interval_min=100,
                                         advertising_interval_max=150, auto_restart=True)
        note("Service advertising on Android netsim")
        process = await asyncio.create_subprocess_exec(*ADB, "shell", "am", "instrument", "-w",
                                                     "-e", "netsim", remote, *(["-e", "lan", "1"] if LAN else []),
                                                     TEST, stdout=asyncio.subprocess.PIPE)
        trace = []

        async def instrument():
            async for line in process.stdout:
                trace.append(line)
                if line.startswith(b"INSTRUMENTATION_STATUS: stage="):
                    note(line.decode().strip().split("=", 1)[1])
            return await process.wait()

        task = asyncio.create_task(instrument())
        try:
            async with asyncio.timeout(350):
                while not task.done():
                    if self.active or LAN:
                        self.transact("poll")
                    if self.active:
                        while self.active and not self.queue.empty():
                            frame = self.queue.get_nowait()
                            if frame[:1] == b"V":
                                self.voice_frames += 1
                            elif frame[:1] == b"F":
                                note("Sent", self.voice_frames, "microphone packets")
                                self.voice_frames = 0
                            if frame[:2] in (b"U!", b"UZ", b"US"):
                                note("Watch alarm", frame[:2], frame[2:12] if frame[:2] == b"U!" else b"")
                            await self.dev.notify_subscribers(self.tx, frame)
                            if frame[:1] in (b"M", b"O"):
                                await asyncio.sleep(.004)
                    await asyncio.sleep(.020 if self.speaking else .008 if self.active or LAN else .05)
            output = b"".join(trace).decode(errors="replace")
            if await task or "MICA NETSIM PASS" not in output:
                if "Process crashed." in output:
                    # Only the disposable blank emulator, no data buffers.
                    with contextlib.suppress(subprocess.SubprocessError):
                        summary=adb("shell","dumpsys","activity","exit-info","cat.micaos.android")
                        print("\n".join(summary.splitlines()[:24]))
                        crash=adb("logcat","-d","-b","crash","-t","64","AndroidRuntime:E","*:S")
                        print(crash[-3400:])
                        events=adb("logcat","-d","-b","events","-t","500","am_crash:I","am_kill:I","am_anr:I","am_proc_died:I","*:S")
                        print("\n".join(row for row in events.splitlines() if "cat.micaos." in row)[-1600:])
                raise RuntimeError(output[-2200:])
            if self.display.prompts != 1 or self.bonds < 2 or not self.drops:
                raise AssertionError("Pairing or reconnect was not exercised")
            if not LAN and (self.pets != 3 or self.denied != 1):
                raise AssertionError(f"Expected three MPX1 transfers and one denial, got {self.pets} and {self.denied}")
            note("MICA NETSIM PASS")
        finally:
            if process.returncode is None:
                process.kill()
                await process.wait()
            if self.active:
                await self.active.disconnect()
            await self.dev.power_off()


async def run():
    work = Path(os.environ["ANDROID_AVD_HOME"])
    device_id = os.environ.get("MICA_NETSIM", "")
    if not (re.fullmatch(r"mica_radio_[a-zA-Z0-9]{8}", device_id)
            and work.name == "ble-avd." + device_id[-8:]
            and adb("emu", "avd", "name").splitlines()[0] == device_id
            and adb("shell", "getprop", "ro.kernel.qemu") == "1"):
        raise RuntimeError("Use tools/check_android_ble.sh with its own disposable emulator")
    with contextlib.ExitStack() as stack:
        remote = "mica_" + secrets.token_hex(16)
        process = subprocess.Popen([str(work / "watch")], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                   text=True, bufsize=1)
        stack.callback(process.wait, timeout=4)
        stack.callback(process.stdin.close)
        async with await open_transport("android-netsim:name=mica-virtual-watch") as radio:
            watch = Watch(process, radio)
            watch.token = (remote + "\n").encode()
            async with await asyncio.start_server(watch.control, "127.0.0.1", 0, limit=120) as server:
                port = server.sockets[0].getsockname()[1]
                adb("reverse", "--no-rebind", "localabstract:" + remote, f"tcp:{port}")
                stack.callback(adb, "reverse", "--remove", "localabstract:" + remote)
                await watch.run(remote)


if __name__ == "__main__":
    logging.basicConfig(level=logging.WARNING)
    asyncio.run(run())
