"""Local transcripts. Voice access is explicit and independent of model memory."""
import contextlib
from pathlib import Path
import re
import secrets
import sqlite3
import time
import unicodedata

from intents import IGNORED, phrase


def words(text):
    folded = unicodedata.normalize("NFD", text.lower())
    return re.findall(r"[^\W_]+", "".join(c for c in folded if not unicodedata.combining(c)))


def terms(query):
    return {w for w in words(query[:900]) if len(w)>1 or w.isdecimal()}.difference(IGNORED)


def fragments(text, limit=320):
    """Keep the original punctuation. Overlap one short phrase across boundaries."""
    start=0
    while start<len(text):
        end=start+limit
        if end>=len(text):
            yield text[start:].strip()
            break
        for split in (". ","? ","! ","\n"," "):
            boundary=text.rfind(split,start+limit*3//4,end)
            if boundary!=-1:
                end=boundary+1
                break
        yield text[start:end].strip()
        match=text.rfind(" ",end-60,end-18)
        start=match+1 if match!=-1 else end


def best_match(rows, query):
    wanted=terms(query)
    if not wanted:
        return None
    best,score=None,0
    for identity,title,body in rows:
        for piece in fragments(body):
            matches=len(wanted.intersection(words(piece)))
            if matches>score:
                best,score=(identity,title,piece),matches
                if score==len(wanted):
                    return best
    return best if score*2>=len(wanted) else None


class Notes:
    def __init__(self,state):
        self.path=Path(state)/"notes.sqlite3"

    @contextlib.contextmanager
    def transaction(self,write=False):
        try:
            self.path.touch(mode=0o600,exist_ok=True)
            with contextlib.closing(sqlite3.connect(self.path,timeout=3)) as db:
                db.row_factory=sqlite3.Row
                db.execute("PRAGMA secure_delete=ON")
                db.execute("BEGIN IMMEDIATE" if write else "BEGIN")
                db.execute("""CREATE TABLE IF NOT EXISTS notes(
                    id TEXT PRIMARY KEY, rev INTEGER NOT NULL, title TEXT NOT NULL,
                    tags TEXT NOT NULL, body TEXT NOT NULL, enabled INTEGER NOT NULL,
                    updated INTEGER NOT NULL)""")
                yield db
                db.commit()
        except sqlite3.Error as exc:
            raise OSError("No s’ha pogut obrir la biblioteca.") from exc

    @staticmethod
    def fields(note, keys):
        if not isinstance(note,dict) or set(note)!=set(keys):
            raise ValueError("Revisa els camps de la nota.")
        if not isinstance(note["id"],str) or not re.fullmatch("(?:[a-f0-9]{24})?",note["id"]) or type(note["rev"]) is not int:
            raise ValueError("Revisa l’identificador de la nota.")
        if not 0<=note["rev"]<=0x7fffffff:
            raise ValueError("Revisa la versió de la nota.")

    def index(self):
        with self.transaction() as db:
            return {"notes":[dict(row,enabled=bool(row["enabled"])) for row in db.execute(
                "SELECT id,rev,title,tags,length(body) AS size,enabled,updated FROM notes ORDER BY updated DESC,rowid DESC")]}

    def read(self,identity):
        if not isinstance(identity,str) or not re.fullmatch("[a-f0-9]{24}",identity):
            raise ValueError("Indica la nota que vols obrir.")
        with self.transaction() as db:
            row=db.execute("SELECT id,rev,title,tags,body,enabled FROM notes WHERE id=?",(identity,)).fetchone()
            if not row:
                raise ValueError("No s’ha trobat la nota.")
            return dict(row,enabled=bool(row["enabled"]))

    def save(self,note):
        self.fields(note,("id","rev","title","tags","body","enabled"))
        if type(note["enabled"]) is not bool:
            raise ValueError("Indica si vols activar la cerca per veu.")
        fields=[]
        for key,limit in (("title",100),("tags",240),("body",400000)):
            value=note[key]
            if (not isinstance(value,str) or len(value)>limit or "\0" in value or
                    (not value.strip() and key!="tags") or (key!="body" and len(value.splitlines())>1)):
                raise ValueError("Revisa el títol, les etiquetes i la transcripció.")
            value.encode("utf-8")
            fields.append(value.strip())
        item=(*fields,note["enabled"],time.time_ns()//1000000)
        identity=note["id"]
        with self.transaction(True) as db:
            if not identity and not note["rev"]:
                if db.execute("SELECT count(*) FROM notes").fetchone()[0]>=99:
                    raise ValueError("Ja hi ha 99 notes en aquesta biblioteca.")
                identity=secrets.token_hex(12)
                db.execute("INSERT INTO notes VALUES(?,1,?,?,?,?,?)",(identity,*item))
            else:
                changed=db.execute("""UPDATE notes SET rev=rev+1,title=?,tags=?,body=?,enabled=?,updated=?
                    WHERE id=? AND rev=?""",(*item,identity,note["rev"])).rowcount
                if not changed:
                    raise ValueError("La nota ha canviat. Copia el text i torna-la a obrir.")
        return self.read(identity)

    def remove(self,note):
        self.fields(note,("id","rev"))
        with self.transaction(True) as db:
            if not db.execute("DELETE FROM notes WHERE id=? AND rev=?",(note["id"],note["rev"])).rowcount:
                raise ValueError("La nota ha canviat. Torna-la a obrir.")
        return self.index()

    def find(self,query,lang):
        if not self.path.is_file():
            return phrase("q",lang)
        with self.transaction() as db:
            rows=db.execute("SELECT id,title,body FROM notes WHERE enabled=1 ORDER BY updated DESC,rowid DESC")
            lookup=best_match(rows,query)
            if not lookup:
                return phrase("q",lang)
            return lookup[1]+". "+lookup[2]
