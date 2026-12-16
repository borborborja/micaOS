"""Private, per-profile lists shared by the TLS worker and the loopback panel."""
import contextlib
import datetime
import json
from pathlib import Path
import sqlite3

from intents import phrase
from notes import Notes

LIMITS = {"S": 6000, "R": 6000, "D": 24000, "E": 6000, "M": 6000}


class Notebook:
    def __init__(self, state):
        self.path = Path(state) / "pocket.sqlite3"
        self.notes = Notes(state)

    @contextlib.contextmanager
    def transaction(self, write):
        # The parent directory is the user-private TLS identity directory.
        try:
            self.path.touch(mode=0o600, exist_ok=True)
            with contextlib.closing(sqlite3.connect(self.path,timeout=2)) as conn:
                conn.execute("PRAGMA secure_delete=ON")
                conn.execute("BEGIN IMMEDIATE" if write else "BEGIN")
                conn.execute("CREATE TABLE IF NOT EXISTS book(id INTEGER PRIMARY KEY, rev INTEGER, data TEXT)")
                row=conn.execute("SELECT rev,data FROM book WHERE id=1").fetchone()
                rev,data=(row[0],json.loads(row[1])) if row else (0,{k:"" for k in LIMITS})
                data.setdefault("share",False)
                yield rev,data
                if write:
                    self.validate(data)
                    value=json.dumps(data,ensure_ascii=False)
                    conn.execute("INSERT OR REPLACE INTO book VALUES(1,?,?)",(rev+1,value))
                conn.commit()
        except sqlite3.Error as exc:
            raise OSError("Notebook is unavailable") from exc

    @staticmethod
    def validate(data):
        if not isinstance(data,dict) or set(data)!=set(LIMITS)|{"share"} or type(data["share"]) is not bool:
            raise ValueError("Revisa les dades de la llibreta.")
        for k,limit in LIMITS.items():
            value=data[k]
            if not isinstance(value,str) or len(value)>limit or "\0" in value:
                raise ValueError("Revisa la llargada de la llista.")

    def snapshot(self):
        with self.transaction(False) as (rev,data):
            return {"revision":rev,"values":data}

    def update(self, expected, values):
        self.validate(values)
        with self.transaction(True) as (rev,data):
            if type(expected) is not int or expected!=rev:
                raise ValueError("La llibreta ha canviat. Copia els canvis i torna a obrir-la.")
            data.update(values)
        return self.snapshot()

    def approved(self):
        if not self.path.is_file():
            return ""
        with self.transaction(False) as (_,data):
            return data["M"] if data["share"] else ""

    def apply(self, code, text, lang):
        if code in ("T","B","K","A","C"):
            return phrase(code,lang)  # The watch committed its own timer or reminder.
        if code=="q":
            return self.notes.find(text,lang)
        if code in ("s","r"):
            with self.transaction(False) as (_,data):
                return data[code.upper()].strip()[:900] or phrase("n",lang)
        if code in ("a","j","o"):
            return {"ca":"Envia l’agenda amb Mica Pocket.","en":"Sync your day using Mica Pocket.",
                    "es":"Envía la agenda con Mica Pocket.","it":"Invia l’agenda con Mica Pocket."}[lang]
        if code not in LIMITS:
            return phrase(code,lang)
        with self.transaction(True) as (_,data):
            if code=="M":
                data["share"]=False
            if code=="D":
                text=datetime.datetime.now().strftime("%Y-%m-%d %H:%M")+" · "+text
            data[code]=(data[code].strip()+"\n"+text).strip()
        if code=="E":
            return {"ca":"Esborrany a la llibreta del pont.","en":"Draft saved in the bridge notebook.",
                    "es":"Borrador en la libreta del puente.","it":"Bozza salvata nel ponte."}[lang]
        return phrase(code,lang)
