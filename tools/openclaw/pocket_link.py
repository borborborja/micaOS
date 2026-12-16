"""A revocable, single-phone link to one Mica Pont profile.

A ten-minute, single-use invitation delegates conversation, not Gateway RPC.
Only the panel issues or withdraws invitations, only one serving worker consumes
them, and each authenticating request must match both records. No shared key
with the ESP32, and no package credentials are written to the phone.
"""
import asyncio
import base64
import collections
import contextlib
import hashlib
import hmac
import ipaddress
import json
import re
import secrets
import ssl
import time

import h11


INVITE = "pocket-invite.json"
DEVICE = "pocket-device.json"
LANGS = ("ca","es","en","it")
ENGINES = ("agent","local","apple","talk")
ACTIVATE = b"/pocket/v1/activate"
ASK = b"/pocket/v1/ask"
DICTATE = b"/pocket/v1/dictate"
REALTIME = b"/pocket/v1/realtime"
LIFETIME = 600


def _digest(token):
    return hashlib.sha256(token).hexdigest()


def _load(path):
    try:
        record=json.loads(path.read_bytes())
        if isinstance(record,dict) and isinstance(record.get("digest"),str) and re.fullmatch(r"[a-f0-9]{64}",record["digest"]):
            if isinstance(record.get("serial"),str) and re.fullmatch(r"[a-f0-9]{32}",record["serial"]):
                return record
    except (OSError,ValueError,RecursionError):
        pass
    return {}


def _current(root):
    invite=_load(root/INVITE)
    if not invite:
        return {},{}
    device=_load(root/DEVICE)
    return invite, device if invite["serial"]==device.get("serial") else {}


def _pending(invite):
    expiry=invite.get("expires")
    return type(expiry) is int and 0<expiry-time.time()<=LIFETIME


def status(root):
    invite,device=_current(root)
    if device:
        return "active"
    if _pending(invite):
        return "invited"
    return "off"


def revoke(root):
    # The invitation is the root of authorization. An in-flight redemption
    # cannot reinstate it by writing a device file after revocation.
    for name in (INVITE, DEVICE):
        with contextlib.suppress(FileNotFoundError):
            (root/name).unlink()


def issue(root, settings, write, certs=None):
    engine=settings["engine"]
    host=ipaddress.IPv4Address(settings["host"])
    port=int(settings["port"])
    if engine not in ENGINES or not 1024<=port<=65535 or not host.is_private:
        raise ValueError("Tria un agent o model local i una adreça privada.")
    destination=settings["session"] if engine in ("agent","talk") else settings["model"] if engine=="local" else "Apple Intelligence"
    if not destination or len(destination.encode())>160:
        raise ValueError("Revisa el nom del model o de la sessió.")
    cert=ssl.PEM_cert_to_DER_cert(((certs or root)/"ca.pem").read_text())
    ticket=secrets.token_urlsafe(32)
    record={"serial":secrets.token_hex(16),"expires":int(time.time())+LIFETIME,
            "digest":_digest(ticket.encode("ascii"))}
    write(root/INVITE,json.dumps(record).encode())
    return {"format":"mica-pocket-v1","host":str(host),"port":port,"engine":engine,
            "target":destination,"expires":record["expires"],"invite":ticket,
            "anchor":base64.b64encode(cert).decode("ascii")}


class Refused(Exception):
    def __init__(self,status):
        self.status=status


def redeem(root, token, write):
    invite,device=_current(root)
    if device or not _pending(invite) or not hmac.compare_digest(invite["digest"],_digest(token)):
        raise Refused(401)
    key=secrets.token_urlsafe(32)
    record={"serial":invite["serial"],"digest":_digest(key.encode("ascii"))}
    write(root/DEVICE,json.dumps(record).encode())
    if not approved(root,key.encode()):
        raise Refused(401)
    return key


def approved(root,token):
    _,device=_current(root)
    return bool(device) and hmac.compare_digest(device["digest"],_digest(token))


def _json(data):
    try:
        obj=json.loads(data.decode("utf-8"))
        if isinstance(obj,dict):
            return obj
    except (ValueError,RecursionError):
        pass
    raise Refused(400)


def question(body):
    item=_json(body)
    if set(item)!={"lang","id","text","history","voice"}:
        raise Refused(400)
    text,lang,run=item["text"],item["lang"],item["id"]
    if (lang not in LANGS or type(item["voice"]) is not bool
            or not isinstance(run,str) or not re.fullmatch("[0-9a-f]{32}",run)
            or not isinstance(text,str) or not text.strip() or "\0" in text or len(text.encode())>68000):
        raise Refused(400)
    history=item["history"]
    if not isinstance(history,list) or len(history)>4:
        raise Refused(400)
    for pair in history:
        if not isinstance(pair,list) or len(pair)!=2 or not all(isinstance(s,str) and len(s.encode())<=8000 for s in pair):
            raise Refused(400)
    return item


def _headers(request,root):
    path=request.target
    if request.method!=b"POST" or path not in (ACTIVATE,ASK,DICTATE,REALTIME) or request.http_version!=b"1.1":
        raise Refused(404)
    headers={}
    for name,value in request.headers:
        if name in (b"origin",b"transfer-encoding",b"content-encoding",b"expect") or name in headers:
            raise Refused(400)
        headers[name]=value
    match=re.fullmatch(rb"Bearer ([a-zA-Z0-9_-]{43})",headers.get(b"authorization",b""))
    if not match:
        raise Refused(401)
    token=match[1]
    if path!=ACTIVATE and not approved(root,token):
        raise Refused(401)
    if headers.get(b"content-type",b"").split(b";",1)[0].strip().lower()!=(
            b"application/octet-stream" if path in (DICTATE,REALTIME) else b"application/json"):
        raise Refused(415)
    length=headers.get(b"content-length",b"")
    maximum={ACTIVATE:16,ASK:155648,DICTATE:800000,REALTIME:800000}[path]
    if not length.isdigit() or len(length)>7 or not 1<=int(length)<=maximum:
        raise Refused(413)
    lang=headers.get(b"x-mica-language",b"").decode("ascii")
    if path in (DICTATE,REALTIME) and (lang not in LANGS or int(length)<3200 or int(length)%2):
        raise Refused(400)
    turn=headers.get(b"x-mica-turn",b"").decode("ascii")
    if path==REALTIME and not re.fullmatch(r"[a-f0-9]{32}:(?:text|voice)",turn):
        raise Refused(400)
    return path,token,lang,turn


async def _request(connection,reader,root):
    connection.receive_data(b"POS")
    meta=None
    data=bytearray()
    while True:
        event=connection.next_event()
        if event is h11.NEED_DATA:
            connection.receive_data(await reader.read(8192))
        elif isinstance(event,h11.Request) and meta is None:
            meta=_headers(event,root)
        elif isinstance(event,h11.Data) and meta is not None:
            data.extend(event.data)
        elif isinstance(event,h11.EndOfMessage) and meta is not None and not event.headers:
            return (*meta,bytes(data))
        else:
            raise Refused(400)


async def _reply(connection,writer,status,body):
    data=json.dumps(body,ensure_ascii=False,separators=(",",":")).encode()
    headers=[(b"Content-Type",b"application/json; charset=utf-8"),(b"Cache-Control",b"no-store"),
             (b"Connection",b"close"),(b"Content-Length",str(len(data)).encode())]
    for event in (h11.Response(status_code=status,headers=headers),h11.Data(data=data),h11.EndOfMessage()):
        writer.write(connection.send(event))
    await asyncio.wait_for(writer.drain(),4)


class Channel:
    """One HTTP request per TLS connection. No redirects, retries or tools API."""
    def __init__(self,root,write,lock,ask,dictate,engine,target,talk=None):
        self.talk=talk
        self.engine,self.target=engine,target
        self.root,self.write,self.lock=root,write,lock
        self.ask,self.dictate=ask,dictate
        self.recent=collections.deque(maxlen=256)

    async def perform(self,reader,token,work):
        # A revoked phone, closed socket or second request on the same socket
        # cancels the submitted turn (OpenClaw gets chat.abort for that run).
        task=asyncio.create_task(work)
        closed=asyncio.create_task(reader.read(1))
        stop=time.monotonic()+96
        try:
            while True:
                ready,_=await asyncio.wait((closed,task),timeout=.35,return_when=asyncio.FIRST_COMPLETED)
                if closed in ready or not approved(self.root,token):
                    raise Refused(401)
                if task in ready:
                    return task.result()
                if time.monotonic()>=stop:
                    raise Refused(504)
        finally:
            closed.cancel()
            task.cancel()
            await asyncio.gather(closed,task,return_exceptions=True)

    async def respond(self,reader,conn):
        path,token,lang,turn,data=await asyncio.wait_for(_request(conn,reader,self.root),18)
        if path==ACTIVATE:
            if _json(data)!={}:
                raise Refused(400)
            return {"token":redeem(self.root,token,self.write),"engine":self.engine,"target":self.target}
        if not approved(self.root,token):
            raise Refused(401)
        if self.lock.locked():
            raise Refused(409)
        async with self.lock:
            if self.engine=="talk":
                if path!=REALTIME or not self.talk:
                    raise Refused(404)
                run,mode=turn.split(":")
                if run in self.recent:
                    raise Refused(409)
                self.recent.append(run)
                return await self.perform(reader,token,self.talk(data,lang,mode=="voice"))
            if path==REALTIME:
                raise Refused(404)
            if path==DICTATE:
                text=await self.perform(reader,token,self.dictate(data,lang))
                return {"text":text[:3000]}
            item=question(data)
            if item["id"] in self.recent:
                raise Refused(409)
            self.recent.append(item["id"])
            answer=await self.perform(reader,token,self.ask(item))
            if not isinstance(answer,str) or not answer.strip():
                raise Refused(502)
            return {"answer":answer[:16000]}

    async def handle(self,reader,writer):
        conn=h11.Connection(h11.SERVER,max_incomplete_event_size=8192)
        try:
            payload=await self.respond(reader,conn)
            code=200
        except Refused as exc:
            code,payload=exc.status,{}
        except (ValueError,h11.RemoteProtocolError,UnicodeError):
            code,payload=400,{}
        except (TimeoutError,asyncio.TimeoutError):
            code,payload=504,{}
        except Exception:
            # Relay errors can contain arbitrary upstream text or credentials.
            # Do not log request content or reflect errors to the client.
            code,payload=502,{}
        with contextlib.suppress(h11.ProtocolError,OSError,TimeoutError,asyncio.TimeoutError):
            await _reply(conn,writer,code,payload)
