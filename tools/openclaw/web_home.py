"""Home Assistant transport for the browser watch. No credentials in URLs or logs."""
import contextlib
import hashlib
import hmac
import http.client
import ipaddress
import json
import re
import secrets
import ssl
import threading
import time
from urllib.parse import urlsplit

DOMAINS={"switch","fan","input_boolean","light"}
READABLE=DOMAINS|{"sensor","binary_sensor","camera"}
LAN=tuple(map(ipaddress.ip_network,("10.0.0.0/8","172.16.0.0/12","192.168.0.0/16")))
MAX_JPEG=224*1024
MAX_VIDEO=32*1024*1024
# Values agree with Casa::Issue on the watch.
ERRORS={
    3:"Per HTTP cal una IP privada i l’autorització explícita. Si pots, tria HTTPS.",
    4:"No s’ha arribat a Home Assistant. Revisa l’adreça, el port i la xarxa.",
    5:"El certificat no correspon al servidor o no se’n pot verificar l’origen.",
    6:"Home Assistant ha denegat l’accés. Revisa el testimoni i els permisos.",
    7:"Aquesta entitat no existeix o no és visible.",
    8:"L’entitat no està disponible.",
    9:"El servidor ha demanat una redirecció. Introdueix l’adreça final.",
    10:"La resposta supera el límit de la Mica.",
    11:"Revisa l’adreça, les entitats i el testimoni de Home Assistant.",
    12:"Home Assistant no ha pogut respondre. Torna-ho a provar més tard.",
    14:"Ha canviat l’estat o ha caducat la lectura. Torna a consultar l’entitat.",
    15:"No s’ha pogut verificar el canvi. Comprova l’estat abans de repetir-lo.",
    17:"La càmera no ha donat cap imatge.",
    18:"Aquesta càmera no proporciona imatges JPEG compatibles."
}

class HomeError(ValueError):
    def __init__(self,code):
        super().__init__(ERRORS[code])
        self.code=code


def entity(key):
    if (not isinstance(key,str) or len(key)>72 or not re.fullmatch(r"[a-z_]+\.[a-z0-9][a-z0-9_]*",key)
        or key.endswith("_") or "__" in key or key.partition(".")[0] not in READABLE):
        raise HomeError(11)
    return key


def clean(text,n):
    if not isinstance(text,str):
        return ""
    return " ".join("".join(c for c in text[:512] if c.isprintable()).split()).encode("utf-8","ignore")[:n].decode("utf-8","ignore")


def ensure_status(code,motion=False):
    if code==200:
        return
    if 300<=code<400:raise HomeError(9)
    if code in (401,403):raise HomeError(6)
    if motion and code in (404,405,415,501,502,503):raise HomeError(18)
    if code==404:raise HomeError(7)
    raise HomeError(12)


class Home:
    """An explicitly selected origin, with fixed paths and no redirects or environment proxy."""
    def __init__(self,raw):
        if not isinstance(raw,dict):raise HomeError(11)
        address=raw.get("url")
        token=raw.get("token")
        pem=raw.get("cert","")
        if (not isinstance(address,str) or not re.fullmatch(r"https?://[a-z0-9.-]{1,80}(?::[1-9]\d{0,4})?/?",address)
            or not isinstance(token,str) or not 32<=len(token)<=768
            or not re.fullmatch(r"[\w-]+\.[\w-]+\.[\w-]+",token,re.ASCII)
            or not isinstance(pem,str) or len(pem)>2450):
            raise HomeError(11)
        url=urlsplit(address)
        self.tls=url.scheme=="https"
        self.host=url.hostname
        try:self.port=url.port or (443 if self.tls else 80)
        except ValueError:raise HomeError(11) from None
        if not self.host or any(not re.fullmatch(r"[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?",s) for s in self.host.split(".")):
            raise HomeError(11)
        try:ip=ipaddress.ip_address(self.host)
        except ValueError:
            if re.fullmatch("[0-9.]+",self.host):raise HomeError(11) from None
            ip=None
        if not self.tls and (raw.get("allowHttp") is not True or not ip or not any(ip in block for block in LAN) or pem):
            raise HomeError(3)
        if ip and (ip.is_link_local or ip.is_unspecified or ip.is_multicast):
            raise HomeError(11)
        if pem and not re.fullmatch(r"-----BEGIN CERTIFICATE-----\n[A-Za-z0-9+/=\n]{120,}\n-----END CERTIFICATE-----\n?",pem):
            raise HomeError(5)
        self.token=token
        self.cert=pem
        self.key=hashlib.sha256((address+"\0"+token+"\0"+pem).encode("ascii")).digest()

    @contextlib.contextmanager
    def request(self,path,payload=None,kind="json",stop=None):
        conn=None
        try:
            if self.tls:
                ctx=ssl.create_default_context(cadata=self.cert or None)
                conn=http.client.HTTPSConnection(self.host,self.port,timeout=8,context=ctx)
            else:
                conn=http.client.HTTPConnection(self.host,self.port,timeout=8)
            headers={"Authorization":"Bearer "+self.token,"Connection":"close",
                     "Accept":{"stream":"multipart/x-mixed-replace","still":"image/jpeg","json":"application/json"}[kind]}
            if payload is not None:headers["Content-Type"]="application/json"
            if stop is not None:
                if stop.is_set():raise HomeError(17)
                conn.connect()
                stop.bind(conn.sock)
                if stop.is_set():raise HomeError(17)
            conn.request("GET" if payload is None else "POST",path,headers=headers,
                         body=None if payload is None else json.dumps(payload).encode())
            with conn.getresponse() as result:
                ensure_status(result.status,kind=="stream")
                mime=result.headers.get_content_type()
                if kind=="stream" and mime!="multipart/x-mixed-replace":raise HomeError(18)
                if kind=="still" and mime not in ("image/jpeg","image/jpg"):raise HomeError(18)
                if kind=="json" and mime!="application/json":raise HomeError(11)
                yield result
        except HomeError:
            raise
        except ssl.SSLError:
            raise HomeError(5) from None
        except (OSError,http.client.HTTPException):
            raise HomeError(15 if payload is not None else 17 if kind!="json" else 4) from None
        finally:
            if conn:conn.close()

    def read(self,path,limit=262144):
        with self.request(path) as result:
            block=result.read(limit+1)
        if len(block)>limit:raise HomeError(10)
        try:return json.loads(block)
        except (ValueError,RecursionError):raise HomeError(11) from None

    def discover(self):
        # Never pass attributes, the camera access token, URLs, state history or
        # location data to the page. Discovery is only done on explicit request.
        results=self.read("/api/states",12*1024*1024)
        if not isinstance(results,list):raise HomeError(11)
        names={}
        for item in results:
            if not isinstance(item,dict):continue
            try:key=entity(item.get("entity_id"))
            except HomeError:continue
            attrs=item.get("attributes")
            label=clean(attrs.get("friendly_name"),100) if isinstance(attrs,dict) else ""
            names[key]=label or key
            if len(names)>=6000:break
        return [{"id":k,"name":v} for k,v in sorted(names.items())]

    def value(self,key):
        key=entity(key)
        if key.startswith("camera."):raise HomeError(11)
        result=self.read("/api/states/"+key)
        if not isinstance(result,dict) or result.get("entity_id")!=key:raise HomeError(11)
        text=clean(result.get("state"),37)
        if not text or text in ("unavailable","unknown"):raise HomeError(8)
        attrs=result.get("attributes")
        unit=clean(attrs.get("unit_of_measurement"),13) if isinstance(attrs,dict) else ""
        return {"text":text,"unit":unit,"power":{"on":1,"off":0}.get(text,-1),"issue":0}

    def change(self,key,before):
        domain=entity(key).partition(".")[0]
        if domain not in DOMAINS or before not in (0,1):raise HomeError(6)
        if self.value(key)["power"]!=before:raise HomeError(14)
        # One explicit on/off, never toggle or retry an uncertain POST.
        try:
            with self.request("/api/services/"+domain+"/turn_"+("off" if before else "on"),{"entity_id":key}):
                pass
            for wait in (.09,.28,.7):
                time.sleep(wait)
                result=self.value(key)
                if result["power"]==1-before:return result
        except HomeError as exc:
            if exc.code in (6,9):raise
            raise HomeError(15) from None
        raise HomeError(15)

    def camera(self,key,still,stop,send):
        if not entity(key).startswith("camera."):raise HomeError(6)
        path=("/api/camera_proxy/"+key+"?width=400&height=300") if still else ("/api/camera_proxy_stream/"+key)
        end=time.monotonic()+45
        with self.request(path,kind="still" if still else "stream",stop=stop) as response:
            if still:
                jpeg=response.read(MAX_JPEG+1)
                if len(jpeg)>MAX_JPEG:raise HomeError(10)
                if not jpeg:raise HomeError(17)
                if not stop.is_set():send(jpeg)
                return
            total=0
            while not stop.is_set() and time.monotonic()<end:
                block=response.read1(16384)
                if not block:break
                total+=len(block)
                if total>MAX_VIDEO:raise HomeError(10)
                if not stop.is_set():send(block)
            if not total:raise HomeError(17)


class Controls:
    """Single-use, short-lived, origin-bound permissions for confirmed changes."""
    def __init__(self):
        self.lock=threading.Lock()
        self.pending={}

    def grant(self,home,key,reading):
        if entity(key).partition(".")[0] not in DOMAINS or reading.get("power") not in (0,1):
            return ""
        now=time.monotonic()
        ticket=secrets.token_urlsafe(24)
        with self.lock:
            self.pending={k:v for k,v in self.pending.items() if v[0]>now}
            if len(self.pending)>=64:self.pending.pop(next(iter(self.pending)))
            self.pending[ticket]=(now+32,home.key,key,reading["power"])
        return ticket

    def handle(self,raw):
        home=Home(raw.get("auth"))
        op=raw.get("op")
        if op=="discover":return {"entities":home.discover()}
        key=entity(raw.get("entity"))
        if op=="read":
            result=home.value(key)
            if raw.get("control") is True:result["ticket"]=self.grant(home,key,result)
            return result
        if op!="change" or raw.get("confirm") is not True or not isinstance(raw.get("ticket"),str):
            raise HomeError(6)
        with self.lock:permit=self.pending.pop(raw["ticket"],None)
        if (not permit or permit[0]<time.monotonic() or not hmac.compare_digest(home.key,permit[1]) or
            key!=permit[2] or raw.get("on") is not (not permit[3])):raise HomeError(14)
        result=home.change(key,permit[3])
        result["ticket"]=self.grant(home,key,result)
        return result
