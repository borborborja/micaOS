#!/usr/bin/env python3
"""Local setup panel. It is loopback-only even when the voice service uses a LAN IP."""
import argparse
import asyncio
import base64
import http.client
import io
import wave
import contextlib
import hashlib
import hmac
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import ipaddress
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
import webbrowser

import assistant
import bridge
import web_app
from web_home import HomeError
import intents
import dictation
import transcription
import pocket_link
import realtime
from mica_book import Notebook

ROOT = Path(__file__).resolve().parent
BUNDLED = bool(getattr(sys, "frozen", False))
APP_ROOT = Path(sys.executable).resolve().parent if BUNDLED else ROOT
if BUNDLED:
    import certifi
    os.environ.setdefault("SSL_CERT_FILE", certifi.where())
MODEL = "qwen3:4b-instruct"


def address():
    try:
        # Choosing a route never transmits data to the documentation address.
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.connect(("192.0.2.1", 9))
            return sock.getsockname()[0]
    except OSError:
        return "127.0.0.1"


def check_address(text):
    ip = ipaddress.IPv4Address(text)
    if ip.is_multicast or ip.is_unspecified or ip.is_reserved or not ip.is_private:
        raise ValueError("Tria la IPv4 privada d’aquest ordinador.")
    with socket.socket() as test:
        try:
            test.bind((text, 0))
        except OSError as exc:
            raise ValueError("Aquesta adreça no pertany a l’ordinador.") from exc
    return str(ip)


def fingerprint(path):
    checksum = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 512), b""):
            checksum.update(chunk)
    return checksum.hexdigest()


def local_endpoint(url, timeout=4):
    if not isinstance(url,str) or len(url)>250:
        raise ValueError("Revisa l’adreça d’Ollama.")
    value=assistant.validate_url(url)
    if value.hostname not in ("127.0.0.1","localhost","::1") or value.path!="/v1/chat/completions":
        raise ValueError("Fes servir l’adreça local d’Ollama amb /v1/chat/completions.")
    client=http.client.HTTPSConnection if value.scheme=="https" else http.client.HTTPConnection
    return client(value.hostname,value.port,timeout=timeout)


def models(url):
    # No proxies or redirects. Only models that advertise local weights are listed.
    try:
        with contextlib.closing(local_endpoint(url)) as client:
            client.request("GET","/api/tags")
            response=client.getresponse()
            if response.status!=200:raise OSError()
            packet=json.loads(response.read(1048577))
            if not isinstance(packet,dict) or not isinstance(packet.get("models"),list):raise OSError()
            result=set()
            for item in packet["models"][:512]:
                if not isinstance(item,dict) or item.get("remote_host") or item.get("remote_model"):continue
                name=item.get("name") or item.get("model")
                if not isinstance(name,str) or not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_.:/-]{0,159}",name):continue
                if name.lower().endswith((":cloud","-cloud")):continue
                if not isinstance(item.get("size"),int) or item["size"]<=0:continue
                if item.get("capabilities") and (not isinstance(item["capabilities"],list) or "completion" not in item["capabilities"]):continue
                result.add(name)
            return sorted(result)
    except (OSError,http.client.HTTPException,UnicodeError,json.JSONDecodeError) as exc:
        raise ValueError("Ollama no respon. Obre l’aplicació i torna a cercar els models.") from exc


async def voice_sample(path,lang,voice):
    prompts={"ca":"Temporitzador de cinc minuts.","en":"Set a timer for five minutes.",
             "es":"Pon un temporizador de cinco minutos.","it":"Avvia un timer di cinque minuti."}
    if not isinstance(lang,str) or lang not in prompts or not isinstance(voice,str) or \
            len(voice)>100 or not all(c.isprintable() for c in voice) or voice.startswith("-"):
        raise ValueError("Revisa la veu i l’idioma de la prova.")
    with tempfile.TemporaryDirectory(prefix="mica-prova-") as temp:
        config=Path(temp)/"profile.json"
        config.write_text(json.dumps(dict(provider="commands",whisper=str(path),tts="say",voice=voice)),encoding="utf-8")
        pipeline=assistant.Pipeline(config)
        try:
            pipeline.check()
            raw=await pipeline.speak(prompts[lang],lang)
            text=await pipeline.transcribe(raw,lang,live=True)
        except (ValueError,OSError,TimeoutError,asyncio.TimeoutError) as exc:
            raise ValueError("No s’ha pogut fer la prova de veu. Revisa la veu del sistema i el dictat.") from exc
    data=io.BytesIO()
    with wave.open(data,"wb") as file:
        file.setparams((1,2,assistant.RATE,0,"NONE","not compressed"))
        file.writeframes(raw)
    return {"text":text,"ok":intents.parse(text)==("T","5"),
            "audio":base64.b64encode(data.getvalue()).decode("ascii")}


class Panel:
    def __init__(self, base, installer, models_root=None):
        self.base, self.installer = base.resolve(), installer
        self.base.mkdir(mode=0o700, parents=True, exist_ok=True)
        self.token = secrets.token_urlsafe(32)
        self.browser = web_app.Browser(self.base)
        self.website = ROOT/"Mica-Web.html"
        if not BUNDLED and not self.website.is_file():
            self.website = ROOT.parent.parent/"build"/"Mica-Web.html"
        self.host = address()
        self.process = None
        self.job = self.book = None
        self.generation = ""
        self.lock = threading.Lock()
        self.ticket = self.link = self.pocket = None
        self.expires = 0
        # A local release may bundle the multilingual MIT model. Prefer the
        # user's verified copy when available. Never overwrite the release file.
        self.weights={}
        for code,(_,filename,length,checksum) in dictation.MODELS.items():
            for candidate in (self.base/filename,APP_ROOT/filename,(models_root or self.base)/filename):
                with contextlib.suppress(OSError):
                    if candidate.is_file() and candidate.stat().st_size==length and fingerprint(candidate)==checksum:
                        self.weights[code]=candidate
                        break
        self.pull={"stage":"idle","url":"","bytes":0}
        self.model = "missing"
        self.downloaded = 0
        self.running = False
        self.message = ""
        self.saved = {}
        self.profile = self.base / "selection.json"
        if self.profile.is_file():
            with contextlib.suppress(ValueError, OSError):
                params = json.loads(self.profile.read_text(encoding="utf-8"))
                self.saved = {k: params[k] for k in ("engine", "host", "port", "url", "model", "session", "voice", "dictation", *realtime.FIELDS) if k in params}
        preferred=self.saved.get("dictation")
        fallback=next(iter(self.weights),"turbo")
        self.select_model(preferred if isinstance(preferred,str) and preferred in dictation.MODELS else fallback)
        self.apple = APP_ROOT / "mica-apple"
        if not self.apple.exists():
            self.apple = self.base / "mica-apple"

    def select_model(self,code):
        if not isinstance(code,str) or code not in dictation.MODELS:
            raise ValueError("Selecciona un model de dictat.")
        if self.running or self.model=="downloading":
            raise ValueError("Atura el pont i espera que acabi la descàrrega per canviar el dictat.")
        self.dictation=code
        self.whisper=self.weights.get(code,self.base/dictation.MODELS[code][1])
        self.model="available" if code in self.weights else "missing"
        self.downloaded=0

    def status(self):
        job=self.job if self.running else None
        pending=job and job.snapshot()["stage"] not in ("cancelled","error")
        return {"web":self.website.is_file(),"pendingImport":job.id if pending else "",
                "pocket":pocket_link.status(self.pocket) if self.running and self.pocket else "",
                "legacy":bool(self.running and self.pocket and not (bridge.tls_dir(self.pocket)/"ca-key.pem").is_file()),
                "host": self.host, "saved": self.saved, "running": self.running, "message": self.message,
                "generation":self.generation if self.running else "",
                "dictation":self.dictation,"choices":[dict(id=code,label=label,size=(length+1048575)//1048576,
                  available=code in self.weights) for code,(label,_,length,_) in dictation.MODELS.items()],
                "installer": self.installer.is_file(), "model": self.model, "downloaded": self.downloaded,
                "apple": self.apple.is_file(), "say": bool(shutil.which("say")),
                "stt": bool(assistant.whisper_engine() and assistant.audio_converter()),
                "ollama": bool(shutil.which("ollama")), "pull":self.pull}

    def download(self):
        temp = None
        name=self.dictation
        _,filename,length,checksum=dictation.MODELS[name]
        try:
            with tempfile.NamedTemporaryFile(dir=self.base, delete=False) as out:
                temp = Path(out.name)
                with urllib.request.urlopen(dictation.SOURCE+filename, timeout=45) as source:
                    if not source.geturl().startswith("https://"):
                        raise ValueError("HTTPS required")
                    for data in iter(lambda: source.read(1024 * 256), b""):
                        out.write(data)
                        self.downloaded += len(data)
                        if self.downloaded > length:
                            raise ValueError("File too large")
            if self.downloaded!=length or fingerprint(temp)!=checksum:
                raise ValueError("Checksum")
            os.replace(temp, self.whisper)
            self.weights[name]=self.whisper
            self.model = "available"
        except (ValueError, OSError):
            self.model = "failed"
        finally:
            if temp is not None:
                temp.unlink(missing_ok=True)

    def obtain(self,url):
        try:
            size={}
            with contextlib.closing(local_endpoint(url,90)) as client:
                body=json.dumps({"model":MODEL,"stream":True}).encode()
                client.request("POST","/api/pull",body,{"Content-Type":"application/json"})
                response=client.getresponse()
                if response.status!=200:raise OSError()
                done=False
                for _ in range(250000):
                    raw=response.readline(65537)
                    if not raw or len(raw)>65536:break
                    message=json.loads(raw)
                    if not isinstance(message,dict) or "error" in message:raise OSError()
                    if message.get("status")=="success":
                        done=True
                        break
                    digest=message.get("digest")
                    if isinstance(digest,str) and digest and len(size)<100:
                        size[digest]=max(0,int(message.get("completed",0)))
                        self.pull={"stage":"running","url":url,"bytes":sum(size.values())}
            if not done or MODEL not in models(url):raise OSError()
            self.pull={"stage":"done","url":url,"bytes":sum(size.values())}
        except (ValueError,TypeError,OverflowError,OSError,http.client.HTTPException):
            self.pull={"stage":"failed","url":url,"bytes":0}

    def options(self, raw):
        if not isinstance(raw, dict):
            raise ValueError("Falten els paràmetres.")
        def get(name, fallback="", limit=256):
            field = raw.get(name, fallback)
            if not isinstance(field, str) or len(field)>limit or any(ord(c)<32 for c in field):
                raise ValueError("Revisa els camps.")
            return field.strip()
        engine, host = get("engine"), check_address(get("host"))
        if engine not in (*assistant.PROVIDERS, "talk"):
            raise ValueError("Tria el motor de veu.")
        port = int(get("port", "8765"))
        if not 1024 <= port <= 65535:
            raise ValueError("Tria un port de 1024 a 65535.")
        url, model = get("url",limit=1024), get("model")
        session, secret = get("session","agent:main:mica"), get("secret",limit=4096)
        voice = get("voice")
        env = {k:v for k,v in os.environ.items() if k in {
            "PATH","HOME","TMPDIR","TMP","TEMP","USER","SYSTEMROOT","SystemRoot","LANG","LC_ALL",
            "XDG_DATA_HOME","APPDATA","LOCALAPPDATA","DYLD_LIBRARY_PATH","LD_LIBRARY_PATH"}}
        env.update(PYTHONDONTWRITEBYTECODE="1", PYTHONUTF8="1", PYTHONUNBUFFERED="1")
        if engine in ("talk","agent"):
            if engine=="agent":
                bridge.agent_session(session)
            model=""
            url = bridge.gateway_url(url or "ws://127.0.0.1:18789")
            if raw.get("useMac") is True:
                local=web_app.installed_gateway()
                if secret or not local or local[0]!=url:
                    raise ValueError("Torna a triar el perfil d’OpenClaw d’aquest ordinador.")
                secret=local[1]
            if not re.fullmatch(r"[a-zA-Z0-9._-]+(?::[a-zA-Z0-9._-]+)*",session):
                raise ValueError("La sessió ha de tenir un nom com agent:main:mica.")
            if secret:
                env["OPENCLAW_GATEWAY_TOKEN"] = secret
        else:
            if engine in ("local","openclaw","compatible"):
                url = url or assistant.PROVIDERS[engine]
                parsed = assistant.validate_url(url)
                if engine=="local" and parsed.hostname not in ("localhost","127.0.0.1","::1"):
                    raise ValueError("Per al model local, indica localhost o 127.0.0.1.")
            else:
                url = assistant.PROVIDERS[engine]
            if engine not in ("apple","commands") and not model:
                raise ValueError("Indica quin model vols fer servir.")
            if engine=="local" and model not in models(url):
                raise ValueError("Aquest model no figura a Ollama. Cerca els models locals o baixa Qwen.")
            if engine not in ("local","apple","commands") and secret:
                env["MICA_CHAT_KEY"] = secret
            if engine in ("openai","anthropic","openrouter") and not secret:
                raise ValueError("Cal la clau del proveïdor.")
        if engine!="talk" and get("dictation",self.dictation)!=self.dictation:
            raise ValueError("El dictat ha canviat en una altra finestra. Torna a obrir el panell.")
        saved = dict(dictation=self.dictation,engine=engine, host=host, port=str(port), url=url, model=model, session=session, voice=voice)
        if engine=="talk":
            saved.update({key:get(key,"agent-consult" if key=="brain" else "",limit=128)
                          for key in realtime.FIELDS})
            realtime.overrides(saved)
        # One transport token per destination. Realtime voice and model
        # choices belong to this same paired OpenClaw gateway/session.
        tag = hashlib.sha256(json.dumps([host,engine,url,session,model],ensure_ascii=True).encode()).hexdigest()[:24]
        state = self.base/"links"/tag
        if not (state/"host").is_file():
            bridge.initialize(state,host)
        args = ([sys.executable,"--worker"] if BUNDLED else [sys.executable,"-B",str(ROOT/"bridge.py")])
        args += ["--state",str(state)]
        if engine in ("talk","agent") and not secret and not (state/"device-token").exists():
            raise ValueError("Cal el token inicial de la passarel·la OpenClaw.")
        if engine=="talk":
            command = [*args,"serve","--gateway-url",url,"--session",session]
            for key in realtime.FIELDS:
                if saved[key]:
                    command.append("--"+key.replace("_","-")+"="+saved[key])
        else:
            if self.model!="available":
                raise ValueError("Descarrega el model de dictat i espera que es verifiqui.")
            if not assistant.whisper_engine() or not assistant.audio_converter():
                raise ValueError("Calen whisper-cli i ffmpeg al PATH.")
            parameters = dict(provider=engine, model=model, whisper=str(self.whisper),
                              tts="say" if shutil.which("say") and voice!="-" else "none")
            if voice and voice!="-":
                parameters["voice"] = voice
            if engine in ("local","openclaw","compatible"):
                parameters["url"]=url
            if engine=="apple":
                if not self.apple.is_file():
                    raise ValueError("No s’ha trobat l’ajudant d’Apple Intelligence.")
                parameters["apple"]=str(self.apple)
            profile=state/"profile.json"
            bridge.write_secret(profile,json.dumps(parameters,indent=2).encode())
            command = [*args,"serve","--pipeline",str(profile)]
            if engine=="agent":
                command += ["--gateway-url",url,"--session",session]
        if engine in pocket_link.ENGINES:
            command.append("--pocket")
        command.extend(["--bind",host,"--port",str(port)])
        return state, saved, env, args, command

    def check_gateway(self,settings,args,env,catalog=False):
        mode=["--catalog"] if catalog else ["--agent"] if settings["engine"]=="agent" else []
        try:
            status=subprocess.run([*args,"check","--gateway-url",settings["url"],*mode],env=env,stdin=subprocess.DEVNULL,
                                  capture_output=True,timeout=32 if catalog else 22)
        except subprocess.TimeoutExpired as exc:
            raise ValueError("La passarel·la no respon.") from exc
        if status.returncode:
            message=status.stderr.decode(errors="replace")
            found=re.search(r"Approve micaOS voice bridge for device ([a-f0-9]{64})",message)
            if found:
                raise ValueError("Aprova micaOS voice bridge a OpenClaw i torna-ho a provar. Identificador "+found[1])
            if "Talk catalog is warming up" in message:
                raise ValueError("OpenClaw encara prepara el catàleg. Torna-ho a provar d’aquí a uns segons.")
            raise ValueError("OpenClaw no ha acceptat la connexió. Revisa l’adreça, els permisos i el token.")
        if catalog:
            result=json.loads(status.stdout)
            if not isinstance(result,dict) or not result.get("providers"):
                raise ValueError("El Gateway no anuncia veus amb gateway-relay. Comprova Realtime o deixa les opcions automàtiques.")
            return result

    def start(self, data):
        if self.process is not None and self.process.poll() is None:
            raise ValueError("Atura el pont abans de canviar-ne el motor.")
        self.clear_import()
        state, settings, env, args, command = self.options(data)
        if settings["engine"] in ("talk","agent"):
            self.check_gateway(settings,args,env)
            if (state/"device-token").is_file():
                env.pop("OPENCLAW_GATEWAY_TOKEN",None)
        if settings["engine"]=="apple":
            probe=subprocess.run([str(self.apple),"--check"],env=env,capture_output=True,timeout=12)
            if probe.returncode:
                raise ValueError("Apple Intelligence no està disponible o està desactivada.")
        self.message = "Iniciant el servei de veu…"
        self.generation=secrets.token_hex(12)
        self.book=Notebook(state) if settings["engine"]!="talk" else None
        self.link = bridge.watch_link(state,int(settings["port"]))
        self.pocket = state if settings["engine"] in pocket_link.ENGINES else None
        proc=subprocess.Popen(command,env=env,stdin=subprocess.DEVNULL,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        self.process=proc
        ready=threading.Event()
        threading.Thread(target=self.monitor,args=(proc,ready),daemon=True).start()
        if not ready.wait(25) or not self.running:
            self.stop()
            raise ValueError("No s’ha pogut obrir el pont TLS. Revisa l’adreça i el port.")
        bridge.write_secret(self.profile,json.dumps(settings,indent=2).encode())
        self.saved=settings

    def monitor(self,proc,ready):
        with proc.stdout:
            for raw in proc.stdout:
                if self.process is not proc:
                    continue
                if b"bridge is listening on " in raw:
                    self.message="El pont TLS està escoltant. Comprova l’assistent des del rellotge."
                    self.running=True
                    ready.set()
                if b"call ended:" in raw:
                    self.message="Trucada interrompuda. Revisa el servei de veu i el model."
        proc.wait()
        if self.process is proc:
            self.running=False
            self.message="El servei s’ha tancat."
        ready.set()

    def clear_import(self):
        job,self.job=self.job,None
        if job:
            job.cancel()
            if job.worker and job.worker.is_alive():
                job.worker.join(timeout=4)

    def require_book(self):
        if not self.running or not self.book:
            raise ValueError("La llibreta requereix un perfil amb dictat local.")
        return self.book

    def check_generation(self,generation):
        if not generation or self.generation!=generation:
            raise ValueError("Ha canviat el perfil del pont. Torna a obrir el panell.")

    def upload(self,source,n,ident,lang,generation):
        with self.lock:
            self.check_generation(generation)
            self.require_book()
            if self.job and self.job.snapshot()["stage"] not in ("cancelled","error"):
                raise ValueError("Acaba o cancel·la el dictat anterior.")
            self.clear_import()
            job=self.job=transcription.Import(ident,lang,self.whisper)
        try:
            job.receive(source,n)
            return {"id":ident}
        except BaseException:
            job.cancel()
            raise

    def stop(self):
        self.browser.stop(voice_only=True)
        self.clear_import()
        self.book=None
        proc,self.process=self.process,None
        if proc and proc.poll() is None:
            if os.name!="nt":
                proc.send_signal(signal.SIGINT)
            else:
                proc.terminate()
            try:
                proc.wait(timeout=6)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
        self.message="Pont aturat."
        self.link=None
        self.pocket=None
        self.ticket=None
        self.running=False

    def apply(self, path, data, generation=""):
        with self.lock:
            if path in ("/book","/edit","/notes","/note","/lookup","/save-note","/delete-note","/transcript","/cancel-import"):
                self.check_generation(generation)
            if path=="/start":
                self.start(data)
            elif path=="/stop":
                self.stop()
            elif path=="/sample":
                if self.model!="available" or not shutil.which("say"):
                    raise ValueError("Falten les eines locals de veu.")
                return asyncio.run(voice_sample(self.whisper,data.get("lang"),data.get("voice","")))
            elif path=="/catalog":
                if self.running or data.get("engine")!="talk":
                    raise ValueError("Atura el pont i selecciona OpenClaw Realtime.")
                _,settings,env,args,_=self.options(data)
                return self.check_gateway(settings,args,env,catalog=True)
            elif path=="/models":
                return {"models":models(data.get("url"))}
            elif path=="/pull":
                url=data.get("url")
                if data.get("confirm")!=MODEL or self.pull["stage"]=="running":
                    raise ValueError("Confirma la descàrrega del model o espera que acabi.")
                if MODEL in models(url):
                    raise ValueError("El model ja és a l’ordinador.")
                self.pull={"stage":"running","url":url,"bytes":0}
                threading.Thread(target=self.obtain,args=(url,),daemon=True).start()
            elif path=="/dictation":
                self.select_model(data.get("name"))
            elif path=="/model":
                if self.model not in ("available","downloading"):
                    self.model="downloading"
                    self.downloaded=0
                    threading.Thread(target=self.download,daemon=True).start()
            elif path in ("/transcript","/cancel-import"):
                self.require_book()
                if not self.job or self.job.id!=data.get("id"):
                    raise ValueError("No s’ha trobat aquest dictat.")
                if path=="/cancel-import":
                    self.clear_import()
                    return {}
                return self.job.snapshot()
            elif path in ("/notes","/note","/save-note","/delete-note","/lookup"):
                notes=self.require_book().notes
                if path=="/notes":
                    return notes.index()
                if path=="/note":
                    return notes.read(data.get("id"))
                if path=="/delete-note":
                    return notes.remove(data)
                if path=="/lookup":
                    query=data.get("query")
                    if not isinstance(query,str) or not 1<=len(query)<=900:
                        raise ValueError("Escriu les paraules que vols trobar.")
                    return {"result":notes.find(query,"ca")}
                return notes.save(data)
            elif path in ("/book","/edit"):
                self.require_book()
                if path=="/edit":
                    return self.book.update(data.get("revision"),data.get("values"))
                return self.book.snapshot()
            elif path in ("/invite-pocket","/revoke-pocket","/renewable"):
                self.check_generation(generation)
                if not self.running or not self.pocket or data.get("confirm") is not True:
                    raise ValueError("Confirma l’operació des del perfil en marxa.")
                if path=="/renewable":
                    root=self.pocket
                    self.stop()
                    bridge.upgrade_authority(root)
                elif path=="/invite-pocket":
                    return pocket_link.issue(self.pocket,self.saved,bridge.write_secret,bridge.tls_dir(self.pocket))
                else:
                    pocket_link.revoke(self.pocket)
            elif path in ("/ticket","/link"):
                if not self.running or not self.link:
                    raise ValueError("Inicia el pont primer.")
                if path=="/link":
                    if generation:self.check_generation(generation)
                    return self.link
                self.ticket=secrets.token_urlsafe(32)
                self.expires=time.monotonic()+70
                return {"ticket":self.ticket}
            elif path!="/state":
                raise ValueError("Opció no disponible.")
            return self.status()

    def claim(self, secret):
        with self.lock:
            if not self.running or not self.ticket or time.monotonic()>self.expires or not hmac.compare_digest(self.ticket,secret):
                return None
            self.ticket=None
            return self.link


class Handler(BaseHTTPRequestHandler):
    server_version="Mica"
    sys_version=""
    def log_message(self, *args):
        pass  # URLs and untrusted input never belong in terminal logs.
    def respond(self,result,code=200):
        html=isinstance(result,bytes)
        block=result if html else json.dumps(result,ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type","text/html; charset=UTF-8" if html else "application/json; charset=UTF-8")
        self.send_header("Content-Length",str(len(block)))
        live=self.path=="/mica"
        script=" blob:" if live else ""
        self.send_header("Content-Security-Policy",f"default-src 'none'; script-src 'unsafe-inline' 'wasm-unsafe-eval'{script}; "
                         f"style-src 'unsafe-inline'; connect-src 'self'; img-src data:{script}; media-src data:{script}; "
                         "frame-ancestors 'none'; base-uri 'none'; form-action 'none'; object-src 'none'"+
                         ("; worker-src blob:" if live else ""))
        self.send_header("Permissions-Policy","camera=(), microphone="+("(self)" if live else "()")+
                         ", serial="+("(self)" if live or self.path=="/usb" else "()")+
                         ", bluetooth="+("(self)" if live else "()"))
        self.send_header("Cache-Control","no-store")
        self.send_header("X-Content-Type-Options","nosniff")
        self.send_header("Cross-Origin-Resource-Policy","same-origin")
        self.send_header("Cross-Origin-Opener-Policy","same-origin")
        self.send_header("Referrer-Policy","no-referrer")
        self.end_headers()
        with contextlib.suppress(OSError):
            self.wfile.write(block)
    def do_GET(self):
        if self.headers.get("Host")!=self.server.authority:
            return self.respond({},403)
        if self.path=="/":
            return self.respond((ROOT/"panel.html").read_bytes())
        if self.path=="/mica" and self.server.app.website.is_file():
            return self.respond(self.server.app.website.read_bytes())
        if self.path=="/usb" and self.server.app.installer.is_file():
            # Only the loopback copy can redeem a single-use ticket. The
            # standalone installer keeps connect-src 'none' at all times.
            html=self.server.app.installer.read_bytes().replace(b"connect-src 'none'",b"connect-src 'self'",1)
            return self.respond(html)
        self.respond({},404)
    def do_POST(self):
        upload=self.path in ("/transcribe","/web/transcribe")
        kind="application/octet-stream" if upload else "application/json"
        if (any(len(self.headers.get_all(k,[]))!=1 for k in ("Host","Origin","Content-Type","X-Mica-Session")) or
                self.headers.get("Host")!=self.server.authority or
                self.headers.get("Origin")!="http://"+self.server.authority or
                self.headers.get_content_type()!=kind or self.headers.get("Transfer-Encoding") or
                len(self.headers.get_all("Content-Length",[]))!=1):
            return self.respond({},403)
        app=self.server.app
        token=self.headers.get("X-Mica-Session","")
        if not token.isascii():
            return self.respond({},403)
        if self.path=="/claim":
            link=app.claim(token)
            return self.respond(link or {},200 if link else 403)
        if not hmac.compare_digest(token,app.token):
            return self.respond({},403)
        try:
            n=int(self.headers.get("Content-Length","0"))
            if self.path=="/web/transcribe":
                if n>87_000_000:
                    return self.respond({"error":"La nota supera els 30 minuts d’àudio mono."},413)
                return self.respond(app.browser.transcribe(app,self.rfile,n,
                    self.headers.get("X-Mica-Job",""),self.headers.get("X-Mica-Language","")))
            if upload:
                if n>transcription.LIMIT:
                    return self.respond({"error":"El límit d’importació és de 400 MiB."},413)
                return self.respond(app.upload(self.rfile,n,self.headers.get("X-Mica-Job",""),self.headers.get("X-Mica-Language",""),self.headers.get("X-Mica-Profile","")))
            if not 0<n<={"/save-note":2450000,"/edit":300000,"/web/input":18000,"/web/summary":220000,"/web/question":13000,"/web/tasks":90000,"/web/vault":web_app.VAULT_LIMIT}.get(self.path,10000):
                return self.respond({},413)
            data=json.loads(self.rfile.read(n))
            if not isinstance(data,dict):
                raise ValueError("Revisa les dades.")
            generation=self.headers.get("X-Mica-Profile","")
            if self.path.startswith("/web/"):
                result=app.browser.handle(app,self,self.path,data,generation)
            else:
                result=app.apply(self.path,data,generation)
            if result is not None:self.respond(result)
        except web_app.Conflict as exc:
            self.respond({"error":str(exc)},409)
        except HomeError as exc:
            self.respond({"error":str(exc),"issue":exc.code},400)
        except (json.JSONDecodeError,UnicodeError,TypeError,RecursionError):
            self.respond({"error":"Revisa les dades."},400)
        except ValueError as exc:
            self.respond({"error":str(exc)[:280]},400)
        except (OSError,subprocess.SubprocessError):
            self.respond({"error":"No s’ha pogut obrir el pont o llegir la configuració."},500)


class Server(ThreadingHTTPServer):
    def __init__(self,app):
        super().__init__(("127.0.0.1",0),Handler)
        self.app=app
        self.authority="127.0.0.1:"+str(self.server_port)
    def get_request(self):
        request,client=super().get_request()
        request.settimeout(35)
        return request,client


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--home",type=Path,default=Path.home()/".micaos"/"panel")
    parser.add_argument("--no-browser",action="store_true")
    parser.add_argument("--web",action="store_true",help="Obre el rellotge de Mica Web.")
    parser.add_argument("--installer",type=Path)
    parser.add_argument("--models-root",type=Path,help="Carpeta amb models multilingües verificats.")
    opts=parser.parse_args()
    standalone=APP_ROOT.parent/"Installa-micaOS.html"
    installer=opts.installer or (standalone if standalone.is_file() else ROOT.parent.parent/"build"/"Installa-micaOS.html")
    app=Panel(opts.home,installer,opts.models_root)
    with Server(app) as server:
        if opts.web and not app.website.is_file():
            raise SystemExit("Falta Mica-Web.html. Genera el rellotge amb tools/simulator.sh.")
        url="http://"+server.authority+("/mica#" if opts.web else "/#")+app.token
        print("micaOS · Deixa aquesta finestra oberta. Ctrl+C atura el pont.",flush=True)
        browser=webbrowser
        if opts.web and sys.platform=="darwin" and Path("/Applications/Google Chrome.app").exists():
            with contextlib.suppress(webbrowser.Error):browser=webbrowser.get("google-chrome")
        if opts.no_browser or not browser.open(url):
            print(url,flush=True)
        def interrupt(*args):
            raise KeyboardInterrupt
        for signame in ("SIGTERM","SIGHUP"):
            if hasattr(signal,signame):
                signal.signal(getattr(signal,signame),interrupt)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            app.browser.stop()
            with app.lock:
                app.stop()


if __name__=="__main__":
    if BUNDLED and sys.argv[1:2]==["--worker"]:
        del sys.argv[1]
        sys.exit(bridge.main())
    main()
