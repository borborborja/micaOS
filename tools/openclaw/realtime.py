"""OpenClaw Talk / gateway-relay. All credentials stay with the Gateway.
The watch receives frames as they happen. Pocket submits one bounded PTT turn
and gets the original provider transcript and, if requested, its PCM voice.
"""
import asyncio
import base64
import collections
import contextlib
import re
import sys
from array import array

from websockets.exceptions import WebSocketException

RATE = 24000
FIELDS = ("provider", "talk_model", "talk_voice", "brain", "silence_ms", "vad_threshold")


class BridgeError(Exception):
    def __init__(self,status,message):
        super().__init__(message)
        self.status=status


def identifier(value):
    return isinstance(value,str) and re.fullmatch(r"[a-zA-Z0-9_][a-zA-Z0-9_./:+@~-]{0,127}",value)


def overrides(values):
    """No executable options, credential material or arbitrary method names."""
    result={}
    for name,key in (("provider","provider"),("talk_model","model"),("talk_voice","voice")):
        value=values.get(name)
        if value:
            if not identifier(value):
                raise ValueError("Revisa el proveïdor, el model i la veu de Realtime.")
            result[key]=value
    brain=values.get("brain") or "agent-consult"
    if brain not in ("agent-consult","none"):
        raise ValueError("Tria si Realtime pot consultar l’agent.")
    result["brain"]=brain
    silence=values.get("silence_ms")
    if silence:
        if not re.fullmatch("[0-9]{3,4}",str(silence)) or not 200<=int(silence)<=2000:
            raise ValueError("Tria una pausa de 200 a 2.000 ms.")
        result["silenceDurationMs"]=int(silence)
    vad=values.get("vad_threshold")
    if vad:
        if not re.fullmatch(r"(?:0?\.[0-9]{1,3}|1(?:\.0{1,3})?)",str(vad)) or not .05<=float(vad)<=1:
            raise ValueError("Tria un llindar de veu de 0,05 a 1.")
        result["vadThreshold"]=float(vad)
    return result


def trailing_silence(options):
    # The Gateway delegates speech boundaries to the provider's VAD.
    # Satisfy our own chosen silence interval plus a small margin on PTT.
    ms=max(1200,int(getattr(options,"silence_ms",None) or 0)+200)
    return bytes(ms*(2*RATE//1000))


def catalog(data):
    section=data.get("realtime")
    if not isinstance(section,dict):
        return {}
    def choices(values):
        return [v for v in values[:64] if identifier(v)] if isinstance(values,list) else []
    active=section.get("activeProvider")
    result={"providers":[],"active":active if identifier(active) else "",
            "ready":section["ready"] if type(section.get("ready")) is bool else None}
    providers=section.get("providers")
    for item in (providers[:24] if isinstance(providers,list) else []):
        if not isinstance(item,dict) or not identifier(item.get("id")):
            continue
        if ("transports" in item and "gateway-relay" not in choices(item["transports"])) or (
                "modes" in item and "realtime" not in choices(item["modes"])):
            continue
        models=choices(item.get("models"))
        mapping=item.get("voicesByModel")
        result["providers"].append({
            "id":item["id"],"configured":item.get("configured") is True,
            "models":models,"voices":choices(item.get("voices")),
            "voicesByModel":{k:choices(mapping[k]) for k in models
                             if isinstance(mapping,dict) and k in mapping},
            "brains":[b for b in choices(item.get("brains")) if b in ("agent-consult","none")]})
    return result


async def query(gateway):
    if "talk.catalog" not in gateway.methods:
        return {}
    # Only the read-only catalog request can retry. A cold Gateway populates
    # its snapshot asynchronously. Never repeat session creation or audio.
    loop=asyncio.get_running_loop()
    deadline=loop.time()+10
    for attempt in range(5):
        try:
            return catalog(await gateway.rpc("talk.catalog",{},timeout=max(.1,min(6,deadline-loop.time()))))
        except BridgeError as error:
            if error.status!=b"W" or attempt==4:
                raise
            delay=min(2,max(.35,getattr(error,"retry",.5)))
            if loop.time()+delay>=deadline:
                raise
            await asyncio.sleep(delay)


@contextlib.asynccontextmanager
async def session(gateway,options,lang):
    params={"mode":"realtime","transport":"gateway-relay","sessionKey":options.session,
            "language":lang,**overrides(vars(options))}
    created=await gateway.rpc("talk.session.create",params,timeout=22)
    sid=created.get("sessionId")
    if not isinstance(sid,str) or not sid:
        raise BridgeError(b"T","Gateway did not return a Talk session ID")
    try:
        audio=created.get("audio") or {}
        if (audio.get("inputEncoding"),audio.get("inputSampleRateHz"),
            audio.get("outputEncoding"),audio.get("outputSampleRateHz"))!=("pcm16",RATE,"pcm16",RATE):
            raise BridgeError(b"T","Gateway did not negotiate 24 kHz mono PCM")
        yield sid
    finally:
        if not gateway.receiver.done():
            end={"sessionId":sid}
            if "talk-session-close-disposition" in gateway.capabilities:
                end["disposition"]="detach"
            with contextlib.suppress(BridgeError,WebSocketException,OSError,TimeoutError,asyncio.TimeoutError):
                await gateway.rpc("talk.session.close",end,timeout=3)


class Stream:
    """Filter other calls, retransmitted events and stale output after barge-in."""
    def __init__(self,sid):
        self.sid=sid
        self.seen=collections.deque(maxlen=256)
        self.stale=collections.deque(maxlen=12)

    def decode(self,event):
        if not isinstance(event,dict) or event.get("relaySessionId")!=self.sid:
            return None
        info=event.get("talkEvent") or {}
        tag=info.get("id")
        turn=info.get("turnId") or event.get("turnId")
        kind=event.get("type")
        if tag:
            if tag in self.seen:
                return None
            self.seen.append(tag)
        if turn in self.stale and kind not in ("error","close"):
            return None
        return kind,info.get("type"),turn


def pcm(event):
    try:
        data=base64.b64decode(event["audioBase64"],validate=True)
        if not data or len(data)%2 or len(data)>RATE*2:
            raise ValueError()
        return data
    except (TypeError,KeyError,ValueError) as error:
        raise BridgeError(b"T","Invalid PCM audio from OpenClaw") from error


def convert(data,up):
    """16 kHz/24 kHz signed mono PCM, little-endian across all platforms.
    Linear interpolation on input. A three-tap triangular low-pass on output
    before resampling the provider voice to the Pocket playback rate.
    """
    if not data or len(data)%2:
        raise ValueError("Incomplete audio")
    samples=array("h",data)
    if sys.byteorder!="little":
        samples.byteswap()
    size=len(samples)
    samples.append(samples[-1])
    out=array("h")
    if up:
        for i in range(0,size,2):
            a=samples[i]
            b=samples[i+1]
            out.append(a)
            out.append((a+2*b)//3)
            if i+1<size:
                out.append((2*b+samples[i+2])//3)
    else:
        samples.append(samples[-1])
        for i in range(0,size,3):
            a=samples[i]
            b,c=samples[i+1],samples[i+2]
            out.append(((samples[i-1] if i else a)+2*a+b)//4)
            if i+1<size:
                out.append((a+3*(b+c)+samples[i+3])//8)
    if sys.byteorder!="little":
        out.byteswap()
    return out.tobytes()


async def _submit(gateway,sid,data,options):
    payload=convert(data,True)+trailing_silence(options)
    # Pipelined windows bound memory and preserve audio order on the socket.
    chunk=RATE//5  # 100 ms of 16-bit mono
    for start in range(0,len(payload),chunk*6):
        group=[]
        for i in range(start,min(len(payload),start+chunk*6),chunk):
            block=base64.b64encode(payload[i:i+chunk]).decode("ascii")
            group.append(asyncio.create_task(gateway.rpc("talk.session.appendAudio",{
                "sessionId":sid,"audioBase64":block,"timestamp":i*1000//(RATE*2)})))
        try:
            await asyncio.gather(*group)
        finally:
            for task in group:
                task.cancel()
            await asyncio.gather(*group,return_exceptions=True)


async def mobile(gateway,options,lang,data,spoken,plain):
    async with session(gateway,options,lang) as sid:
        events=Stream(sid)
        question=answer=""
        sound=bytearray()
        sent=item=None
        clipped=started=False
        partial={}
        loop=asyncio.get_running_loop()
        deadline=loop.time()+18
        try:
            while True:
                item=asyncio.create_task(gateway.events.get())
                pending={item,gateway.receiver}
                if sent is not None:
                    pending.add(sent)
                while item in pending:
                    done,_=await asyncio.wait(pending,timeout=max(0,deadline-loop.time()),
                                              return_when=asyncio.FIRST_COMPLETED)
                    if not done:
                        raise asyncio.TimeoutError()
                    if gateway.receiver in done:
                        gateway.receiver.result()
                        raise BridgeError(b"G","Gateway disconnected")
                    if sent in done:
                        sent.result()
                        sent=None
                    pending-=done
                event=item.result()
                info=events.decode(event)
                if not info:
                    continue
                kind,unified,_=info
                if kind in ("error","close") or unified in ("session.error","session.closed"):
                    raise BridgeError(b"T","Realtime service ended the call")
                if kind=="ready" or unified=="session.ready":
                    if not started:
                        started=True
                        deadline=loop.time()+58
                        sent=asyncio.create_task(_submit(gateway,sid,data,options))
                elif not started:
                    continue
                elif kind=="clear":
                    sound.clear()
                    clipped=False
                    answer=""
                    partial.clear()
                elif kind=="mark" and "talk.session.acknowledgeMark" in gateway.methods:
                    await gateway.rpc("talk.session.acknowledgeMark",{"sessionId":sid,"markName":event["markName"]})
                elif kind=="audio" and spoken:
                    block=pcm(event)
                    if len(sound)+len(block)<=RATE*2*32 and not clipped:
                        sound.extend(block)
                    else:
                        clipped=True
                elif kind=="transcript":
                    role=event.get("role")
                    text=event.get("text")
                    if role in ("assistant","user") and isinstance(text,str):
                        if not event.get("final") and not text.startswith(partial.get(role,"")):
                            text=partial.get(role,"")+text
                        partial[role]=text[:16000]
                        if role=="user":
                            question=text.strip()[:3000]
                        else:
                            answer=plain(text[:16000]).strip()
                elif kind=="audioDone" or unified=="turn.ended":
                    if not answer and not sound:
                        raise BridgeError(b"N","Realtime did not return a transcript")
                    return {"question":question,"answer":answer,"clipped":clipped,
                            "audio":base64.b64encode(convert(sound,False)).decode("ascii") if sound else ""}
        finally:
            tasks=[task for task in (sent,item) if task is not None]
            for task in tasks:
                task.cancel()
            await asyncio.gather(*tasks,return_exceptions=True)
