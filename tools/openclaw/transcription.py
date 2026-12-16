"""One cancellable local audio import for an authenticated loopback panel."""
import asyncio
import contextlib
import json
from pathlib import Path
import re
import tempfile
import threading
import time
import wave

import assistant

LIMIT = 400 * 1024 * 1024


def audio_type(header, length):
    if header[:4]==b"OggS" and header[4:6]==b"\0\x02" and header[26:28]==b"\x01\x13" and header[28:36]==b"OpusHead":
        if length>18000000 or header[37:38]!=b"\x01":
            raise ValueError("Importa la nota Ogg mono del rellotge.")
        return ".ogg"
    if header[:4]==b"RIFF" and header[8:12]==b"WAVE" and int.from_bytes(header[4:8],"little")==length-8:
        return ".wav"
    raise ValueError("Tria un WAV PCM o una nota Ogg Opus de micaOS.")


def validate_wav(path):
    try:
        with wave.open(str(path),"rb") as media:
            if (not 8000<=media.getframerate()<=48000 or media.getnchannels() not in (1,2)
                    or media.getsampwidth()!=2 or not 1<=media.getnframes()<=media.getframerate()*10800):
                raise ValueError("Cal un WAV de 16 bits amb una durada de fins a tres hores.")
            media.setpos(media.getnframes()-1)
            if len(media.readframes(1))!=2*media.getnchannels():
                raise ValueError("L’àudio s’ha tallat.")
    except (wave.Error,EOFError,OSError) as exc:
        raise ValueError("El WAV està incomplet o no és PCM de 16 bits.") from exc


class Import:
    """Never use the client's file name, credentials or provider settings."""
    def __init__(self, ident, lang, model):
        if not isinstance(ident,str) or not re.fullmatch("[0-9a-f]{32}",ident) or lang not in assistant.LANG:
            raise ValueError("Revisa l’idioma de la gravació.")
        self.id,self.lang,self.model=ident,lang,model
        self.lock=threading.Lock()
        self.status={"stage":"upload"}
        self.canceled=threading.Event()
        self.worker=self.task=None
        self.expires=None

    def snapshot(self):
        with self.lock:
            return dict(self.status)

    def update(self,stage,**fields):
        with self.lock:
            if not self.canceled.is_set():
                self.status=dict(stage=stage,**fields)

    def progress(self,done,total):
        self.update("dictate",seconds=total//16000,percent=done*100//total)

    def cancel(self):
        self.canceled.set()
        with self.lock:
            if self.expires:
                self.expires.cancel()
            self.status={"stage":"cancelled"}
            if self.task:
                with contextlib.suppress(RuntimeError):
                    self.task.get_loop().call_soon_threadsafe(self.task.cancel)

    def receive(self,source,length):
        if not 44<=length<=LIMIT:
            raise ValueError("El límit d’importació és de 400 MiB.")
        directory=tempfile.TemporaryDirectory(prefix="mica-import-")
        try:
            head=source.read(44)
            if len(head)!=44:
                raise ValueError("L’àudio s’ha tallat.")
            path=Path(directory.name)/("input"+audio_type(head,length))
            with path.open("xb") as file:
                file.write(head)
                left=length-len(head)
                start=time.monotonic()
                while left:
                    if self.canceled.is_set() or time.monotonic()-start>240:
                        raise ValueError("S’ha interromput la importació.")
                    block=source.read(min(65536,left))
                    if not block:
                        raise ValueError("L’àudio s’ha tallat.")
                    file.write(block)
                    left-=len(block)
            if path.suffix==".wav":
                validate_wav(path)
            if self.canceled.is_set():
                raise ValueError("Importació cancel·lada.")
            self.update("convert")
            self.worker=threading.Thread(target=self.process,args=(directory,path),daemon=True)
            self.worker.start()
        except BaseException:
            directory.cleanup()
            raise

    async def recognition(self,path):
        with self.lock:
            if self.canceled.is_set():
                raise asyncio.CancelledError
            self.task=asyncio.current_task()
        config=path.parent/"profile.json"
        config.write_text(json.dumps(dict(provider="commands",whisper=str(self.model),tts="none")),encoding="utf-8")
        pipeline=assistant.Pipeline(config)
        return await pipeline.transcribe(path,self.lang,progress=self.progress)

    def process(self,directory,path):
        try:
            with directory:
                text=asyncio.run(self.recognition(path))
            if 0<len(text.strip())<=400000:
                self.update("done",text=text.strip())
            else:
                self.update("error",error="El dictat és buit o supera els 400.000 caràcters.")
        except asyncio.CancelledError:
            pass
        except (ValueError,OSError,TimeoutError,asyncio.TimeoutError,wave.Error,EOFError,RuntimeError):
            self.update("error",error="No s’ha pogut transcriure. Comprova l’idioma i l’àudio o descarrega el WAV del rellotge.")
        finally:
            with self.lock:
                self.task=None
                if not self.canceled.is_set():
                    self.expires=threading.Timer(900,self.cancel)
                    self.expires.daemon=True
                    self.expires.start()
