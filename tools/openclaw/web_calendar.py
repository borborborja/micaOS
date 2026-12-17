"""Read-only event queries and explicitly confirmed VTODO operations."""
import base64
import http.client
import os
import re
import ssl
import threading
import time
from urllib.parse import urlsplit

LIMIT = 2 * 1024 * 1024
SLOTS = threading.BoundedSemaphore(4)
PROPS = ('<d:propfind xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav">'
         '<d:prop><d:resourcetype/><d:displayname/><d:current-user-principal/>'
         '<c:calendar-home-set/><c:supported-calendar-component-set/></d:prop></d:propfind>')
REPORT = ('<c:calendar-query xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav">'
          '<d:prop><d:getetag/><c:calendar-data/></d:prop><c:filter>'
          '<c:comp-filter name="VCALENDAR"><c:comp-filter name="VEVENT">'
          '<c:time-range start="{}" end="{}"/></c:comp-filter></c:comp-filter>'
          '</c:filter></c:calendar-query>')


TODOS = ('<c:calendar-query xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav">'
         '<d:prop><d:getetag/><c:calendar-data/></d:prop><c:filter>'
         '<c:comp-filter name="VCALENDAR"><c:comp-filter name="VTODO"/>'
         '</c:comp-filter></c:filter></c:calendar-query>')


def task_body(raw, headers):
    member, tag, body = (raw.get(k) for k in ("member", "etag", "body"))
    if (raw.get("confirm") is not True or not isinstance(member, str)
            or not re.fullmatch(r"[a-zA-Z0-9._~-]{1,180}\.ics", member)
            or not isinstance(body, str) or len(body.encode())>24576 or "\0" in body
            or not body.startswith("BEGIN:VCALENDAR\r\n") or not body.endswith("END:VCALENDAR\r\n")):
        raise ValueError("Revisa la tasca i torna a confirmar la sincronització.")
    # Only a single standalone VTODO. Do not send scheduling messages or
    # updates to invitations, recurring series, other components or events.
    lines = re.sub(r"\r\n[ \t]", "", body).upper().splitlines()
    markers = [line for line in lines if line.startswith(("BEGIN:", "END:"))]
    if (markers != ["BEGIN:VCALENDAR","BEGIN:VTODO","END:VTODO","END:VCALENDAR"]
            or any(re.match(r"^(METHOD|ATTENDEE|ORGANIZER|RRULE|RDATE|EXRULE|EXDATE|DURATION|RECURRENCE-ID)[:;]", s) for s in lines)):
        raise ValueError("Només es poden enviar tasques individuals.")
    if tag=="*" and re.fullmatch(r"mica-[a-f0-9]{16}\.ics", member):
        headers["If-None-Match"]="*"
    elif isinstance(tag,str) and re.fullmatch(r'"[!#-\x5b\x5d-\x7e]{1,160}"',tag):
        headers["If-Match"]=tag
    else:
        raise ValueError("Cal tornar a llegir la versió de la tasca.")
    headers["Content-Type"]="text/calendar; charset=utf-8"
    return member, body.encode()


def prepare(raw, *, tasks=False):
    op, url = raw.get("op"), raw.get("url")
    login, password = raw.get("login", ""), raw.get("password", "")
    allowed = ("discover", "list", "todos", "putTodo") if tasks else ("ics", "discover", "list", "report")
    if (op not in allowed
            or not all(isinstance(s, str) and not re.search(r"[\x00-\x1f\x7f]", s)
                       for s in (url, login, password))
            or len(url)>2048 or len(login)>320 or len(password)>512
            or ":" in login or bool(login)!=bool(password) or not url.isascii()
            or any(c in url for c in ("#", "\\", " "))):
        raise ValueError("Revisa l’adreça i les credencials del calendari.")
    try:
        split = urlsplit(url)
        if (split.scheme!="https" or not split.hostname or split.username is not None
                or "%" in split.netloc or split.port == 0):
            raise ValueError()
    except ValueError:
        raise ValueError("Cal una adreça HTTPS sense credencials ni fragments.") from None
    headers = {"Accept-Encoding":"identity", "Cache-Control":"no-store", "Connection":"close",
               "Accept":"text/calendar, */*" if op=="ics" else "application/xml, text/xml"}
    if login:
        credentials = base64.b64encode((login+":"+password).encode()).decode("ascii")
        headers["Authorization"]="Basic "+credentials
    verb, body = "GET", None
    if op in ("putTodo","todos") and (split.query or not split.path.endswith("/")):
        raise ValueError("Indica l’adreça de la col·lecció de tasques.")
    if op=="putTodo":
        member, body = task_body(raw,headers)
        return split,"PUT",split.path+member,body,headers
    if op!="ics":
        headers["Depth"]="0" if op=="discover" else "1"
        headers["Content-Type"]="application/xml; charset=utf-8"
        verb, body = "PROPFIND", PROPS
        if op=="todos":
            verb,body="REPORT",TODOS
        if op=="report":
            first, last = raw.get("start"), raw.get("end")
            if not all(isinstance(t,str) and re.fullmatch(r"20\d{6}T\d{6}Z", t) for t in (first,last)) or first>=last:
                raise ValueError("Interval de calendari incorrecte.")
            verb, body = "REPORT", REPORT.format(first,last)
    request_path = (split.path or "/") + ("?"+split.query if split.query else "")
    return split, verb, request_path, body, headers


def calendar_request(raw, *, tasks=False):
    split, verb, path, body, headers = prepare(raw,tasks=tasks)
    if not SLOTS.acquire(blocking=False):
        raise ValueError("Espera que acabi l’actualització dels calendaris.")
    try:
        deadline = time.monotonic()+20
        context = ssl.create_default_context(cafile=os.environ.get('SSL_CERT_FILE') or None)
        conn = http.client.HTTPSConnection(split.hostname, split.port, timeout=12, context=context)
        try:
            # One request only. The client checks every redirect against the
            # original origin before it may issue another authenticated call.
            conn.request(verb,path,body=body,headers=headers)
            with conn.getresponse() as res:
                if verb=="PUT":
                    return {"status":res.status}
                if res.status in (301,302,303,307,308):
                    return {"status":res.status,"location":res.getheader("Location","")[:2049]}
                if res.status not in (200,207):
                    return {"status":res.status}
                if res.getheader("Content-Encoding","identity").lower()!="identity":
                    raise ValueError("El calendari ha arribat comprimit. Revisa el servidor.")
                data = bytearray()
                while True:
                    if time.monotonic()>deadline:
                        raise TimeoutError()
                    chunk = res.read1(65536)
                    if not chunk:
                        break
                    data.extend(chunk)
                    if len(data)>LIMIT:
                        raise ValueError("El calendari supera el límit de 2 MiB.")
                if res.length:
                    raise http.client.IncompleteRead(b"")
                return {"status":res.status,"body":data.decode("utf-8-sig")}
        finally:
            conn.close()
    except ssl.SSLError:
        raise ValueError("No s’ha pogut validar la connexió segura del calendari.") from None
    except (OSError, UnicodeError, http.client.HTTPException):
        raise ValueError("No s’ha pogut llegir el calendari. Revisa la connexió i el servidor.") from None
    finally:
        SLOTS.release()
