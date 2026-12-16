"""Import limits, stale tabs, cancellation and temporary file removal."""
import asyncio
import io
from pathlib import Path
import tempfile
import threading
import unittest
from unittest.mock import patch
import wave

from assistant import Pipeline
from mica_book import Notebook
from panel import Panel
import transcription


def sound(width=2):
    target=io.BytesIO()
    with wave.open(target,"wb") as file:
        file.setparams((1,width,16000,0,"NONE","not compressed"))
        file.writeframes(b"\x01\x10"*500)
    return target.getvalue()


class TestImport(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        home=Path(temp.name)
        self.panel=Panel(home,home/"none")
        self.addCleanup(self.panel.stop)
        self.panel.book=Notebook(home)
        self.panel.running=True
        self.generation=self.panel.generation="test"
        self.key="2"*32

    def request(self,raw,lang="ca",ident=None):
        return self.panel.upload(io.BytesIO(raw),len(raw),ident or self.key,lang,self.generation)

    def test_bad_request(self):
        for raw in [b"",b"A"*200,b"OggS"+b"x"*180,sound(1),sound()[:-1]]:
            with self.assertRaises(ValueError):self.request(raw)
        for k in ("../", "ñ"*32,"a"*33):
            with self.assertRaises(ValueError):self.request(sound(),ident=k)
        with self.assertRaises(ValueError):self.request(sound(),lang="zz")
        with self.assertRaises(ValueError):self.panel.apply("/notes",{},"obsolete")
        with self.assertRaises(ValueError):self.panel.apply("/edit",{},"")
        self.panel.book=None
        with self.assertRaises(ValueError):self.request(sound())

    def test_temporary_output(self):
        opened=[]
        async def convert(pipeline,path,lang,progress=None):
            self.assertEqual(pipeline.provider,"commands")
            self.assertEqual(pipeline.key,"")
            self.assertTrue(path.is_file())
            self.assertEqual(lang,"ca")
            opened.append(path)
            progress(10,100)
            return "Text de prova."
        with patch.object(Pipeline,"transcribe",convert):
            self.request(sound())
            self.panel.job.worker.join(5)
            self.assertEqual(len(opened),1)
            self.assertFalse(opened[0].parent.exists())
            with self.assertRaises(ValueError):self.request(sound())
            with self.assertRaises(ValueError):self.panel.apply("/transcript",{"id":"wrong"},self.generation)
            state=self.panel.apply("/transcript",{"id":self.key},self.generation)
            self.assertEqual(state,{"stage":"done","text":"Text de prova."})
            self.assertNotIn("Text de prova",str(self.panel.status()))
            self.assertEqual(self.panel.status()["pendingImport"],self.key)
            with self.assertRaises(ValueError):self.panel.apply("/cancel-import",{"id":self.key},"old-generation")
            self.panel.apply("/cancel-import",{"id":self.key},self.generation)
            self.assertEqual(self.panel.apply("/notes",{},self.generation),{"notes":[]})
            self.assertIsNone(self.panel.job)
            self.assertEqual(self.panel.status()["pendingImport"],"")

    def test_cancel(self):
        ready=threading.Event()
        async def wait(_,path,lang,progress=None):
            ready.set()
            await asyncio.sleep(5)
            return "Not returned"
        with patch.object(Pipeline,"transcribe",wait):
            self.request(sound())
            self.assertTrue(ready.wait(1))
            old=self.panel.job
            self.panel.stop()
            self.assertFalse(old.worker.is_alive())
            self.assertEqual(old.snapshot(),{"stage":"cancelled"})
            self.assertIsNone(self.panel.job)
            self.assertEqual(self.panel.status()["pendingImport"],"")

    def test_ogg_orientation(self):
        header=b"OggS\0\x02"+b"\0"*20+b"\x01\x13OpusHead\x01\x01"+b"\0"*6
        self.assertEqual(transcription.audio_type(header,600),".ogg")
        with self.assertRaises(ValueError):transcription.audio_type(header,18000001)
