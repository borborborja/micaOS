"""Voice library privacy and revision tests."""
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from assistant import Pipeline
from intents import phrase
from mica_book import Notebook
from notes import best_match


class NoteTest(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.book=Notebook(Path(temp.name))
        self.notes=self.book.notes
        self.new=dict(id="",rev=0,title="Reunió",tags="oficina",body="El pressupost de març és de 150 euros.",enabled=False)

    def test_denied_by_default(self):
        first=self.notes.save(self.new)
        self.assertNotIn("body",self.notes.index()["notes"][0])
        if os.name!="nt":
            self.assertEqual(self.notes.path.stat().st_mode & 0o777,0o600)
        self.assertEqual(self.notes.find("pressupost","ca"),phrase("q","ca"))
        item=self.notes.save(dict(first,enabled=True))
        self.assertTrue(self.book.apply("q","el pressupost de marc","ca").startswith("Reunió. El pressupost"))
        self.assertFalse(self.book.approved())
        with self.assertRaises(ValueError):self.notes.save(first)
        with self.assertRaises(ValueError):self.notes.remove(dict(id=first["id"],rev=1))
        self.assertEqual(self.notes.read(item["id"]),item)
        self.notes.save(dict(item,enabled=False))
        self.assertEqual(self.notes.find("pressupost","ca"),phrase("q","ca"))
        self.assertEqual(self.notes.remove(dict(id=item["id"],rev=3)),{"notes":[]})
        self.assertNotIn(b"pressupost",self.notes.path.read_bytes())
        with self.assertRaises(ValueError):self.notes.read(item["id"])

    def test_relevance(self):
        self.notes.save(dict(self.new,title="Reunió",body=("Altra cosa. "*30000)+"La pròxima fira costarà 543 euros.",enabled=True))
        self.notes.save(dict(self.new,title="Altra",body="La fira de les joguines.",enabled=True))
        hit=self.book.apply("q","Que costara la fira?","ca")
        self.assertLess(len(hit),430)
        self.assertTrue(hit.startswith("Reunió. "))
        self.assertTrue("543 euros" in hit)
        for word in ("","the","i","només porcs","pa"):
            self.assertIsNone(best_match([("test","ref","un paper")],word))
        self.assertEqual(best_match([("i","t","un pa rodó")],"pa")[2],"un pa rodó")

    def test_invalid(self):
        for changes in (dict(id="xx"),dict(id="1"*24),dict(rev=True),dict(rev=-1),dict(enabled="yes"),dict(tags=None),
                        dict(title=""),dict(body="  "),dict(tags="x"*241),dict(body="x"*400001),dict(body="\0"),dict(extra=1)):
            with self.assertRaises(ValueError):self.notes.save(dict(self.new,**changes))

    async def test_memory_is_data(self):
        config=self.notes.path.parent/"pipeline.json"
        config.write_text(json.dumps({"provider":"local","model":"offline","memory":"Arrels"}))
        engine=Pipeline(config)
        engine.book=self.book
        self.notes.save(dict(self.new,enabled=True))
        self.book.apply("M","Una dada","ca")
        snap=self.book.snapshot()
        self.book.update(snap["revision"],dict(snap["values"],share=True))
        with patch.object(engine,"post",return_value="hola") as mock:
            await engine.ask("Què dius?","ca")
            msgs=mock.call_args.args[0]["messages"]
            self.assertNotIn("pressupost",str(msgs))
            self.assertIn("Una dada",msgs[-1]["content"])
            self.assertNotIn("Una dada",msgs[0]["content"])
            await engine.ask("Fes el resum","ca",voice=False)
            self.assertNotIn("Una dada",str(mock.call_args.args[0]))
            self.assertNotIn("Arrels",str(mock.call_args.args[0]))
