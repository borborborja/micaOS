// SIG2 is the envelope used by the watch since before the web updater.
// The installer, not the update server, selects the trust anchor and layout.
const HEADER = 132;
const LIMIT = 0x480000 + HEADER;
const hex = data => Array.from(data, b => b.toString(16).padStart(2, "0")).join("");
export const bytes = text => Uint8Array.from(atob(text), ch => ch.charCodeAt(0));
export async function digest(data) {
  return hex(new Uint8Array(await crypto.subtle.digest("SHA-256", data)));
}
function fail(message = "El paquet .mica està malmès o no és per a la 1.75C.") {
  throw Object.assign(new Error(message), {local:true});
}

// OpenSSL signs in DER. WebCrypto expects two unsigned 32-byte scalars.
// Reject negative or padded integers, overlong lengths and trailing bytes.
function rawSignature(der) {
  if (der.length < 8 || der.length > 72 || der[0] !== 48 || der[1] !== der.length-2) fail();
  let at = 2;
  const raw = new Uint8Array(64);
  for (const end of [32,64]) {
    if (der[at++] !== 2) fail();
    let n=der[at++];
    if (!n || n>33 || at+n>der.length || der[at]&128) fail();
    if (!der[at]) {
      if (n===1 || !(der[at+1]&128)) fail();
      at++;n--;
    }
    if (n>32) fail();
    raw.set(der.subarray(at,at+n),end-n);
    at+=n;
  }
  if (at!==der.length) fail();
  return raw;
}
function version(revision) {
  if (revision>=1000000000 || revision%1000===0) fail();
  const base=Math.floor(revision/1000), rc=revision%1000;
  return [Math.floor(base/10000),Math.floor(base/100)%100,base%100].join(".") + (rc===999?"":"-rc"+rc);
}
const magic = new TextEncoder().encode("MICA-S3-175C");
async function inspect(data,key) {
  if (data.length<HEADER || magic.some((n,i)=>data[i]!==n) || hex(data.subarray(48,52))!=="53494732") fail();
  const word = offset=>new DataView(data.buffer,data.byteOffset,HEADER).getUint32(offset,true);
  const size=word(12), revision=word(52), len=word(56);
  if (!size || size>LIMIT-HEADER || len<8 || len>72 || data.subarray(60+len,HEADER).some(b=>b)) fail();
  const valid=await crypto.subtle.verify({name:"ECDSA",hash:"SHA-256"},key,
    rawSignature(data.subarray(60,60+len)),data.subarray(0,56));
  if (!valid) fail("Signatura no vàlida. Cal un .mica del mateix signant que l’instal·lador.");
  return {size,revision,version:version(revision),sha256:hex(data.subarray(16,48))};
}

// The public file is the only mutable object. The initial request needs
// 132 bytes. A static host may ignore Range, so cap the read locally too.
async function fetchFile(probe,size) {
  const controller=new AbortController();
  const timer=setTimeout(()=>controller.abort(),probe?14000:120000);
  let reader;
  try {
    const response=await fetch(new URL("./latest.mica",location.href),{
      signal:controller.signal,cache:"no-store",credentials:"omit",redirect:"error",referrerPolicy:"no-referrer",
      mode:"same-origin",headers:probe?{Range:"bytes=0-131"}:{}
    });
    if (response.status===404) fail("Encara no s’ha publicat el fitxer latest.mica en aquest web.");
    const partial=probe && response.status===206;
    if (!partial && response.status!==200) fail("El servidor d’actualitzacions no està disponible.");
    // Fetch exposes decoded bytes, while Content-Length counts the transfer
    // bytes when Pages applies gzip. Still bound the decoded stream below.
    const encoding=response.headers.get("Content-Encoding")?.trim().toLowerCase();
    const identity=!encoding || encoding==="identity";
    if (partial && !identity) fail();
    const declared=identity?response.headers.get("Content-Length"):null;
    if (declared!==null && (Number(declared)>LIMIT || ((!probe || partial) && Number(declared)!==size))) fail();
    const out=new Uint8Array(size);
    reader=response.body.getReader();
    let at=0;
    for (;;) {
      const {done,value}=await reader.read();
      if (done) break;
      if (!probe && value.length>size-at) fail();
      const chunk=value.subarray(0,size-at);
      out.set(chunk,at);
      at+=chunk.length;
      if (probe && at===size) break;
    }
    if (at!==size) fail();
    const total=HEADER+new DataView(out.buffer).getUint32(12,true);
    if (partial && response.headers.get("Content-Range")!=="bytes 0-131/"+total) fail();
    if (!partial && declared!==null && Number(declared)!==total) fail();
    return out;
  } catch(error) {
    if (error.local) throw error;
    fail("No s’ha pogut llegir el paquet. Comprova la connexió i torna-ho a provar.");
  } finally {
    clearTimeout(timer);
    if(reader)await reader.cancel().catch(()=>{});
  }
}

export async function releases(bundle,base) {
  const authority=bytes(bundle.key), envelope=bytes(bundle.envelope);
  if (await digest(authority)!==base.update.key || envelope.length!==HEADER) fail();
  const key=await crypto.subtle.importKey("spki",authority,{name:"ECDSA",namedCurve:"P-256"},false,["verify"]);
  const factory=await inspect(envelope,key);
  const part=base.parts[3];
  if (factory.version!==base.version || factory.revision!==base.update.revision ||
      part.sha256!==factory.sha256 || part.size!==factory.size) fail();
  // No version below the bundled release or the newest release in this session.
  // Never downgrade on a stale cache, re-signed build or local file selection.
  let selected=factory, cached=null, origin=bundle.files?"embedded":"web";
  function guard(next) {
    if(next.revision<selected.revision)fail("El fitxer és d’una versió anterior. Conserva la versió més recent.");
    if(next.revision===selected.revision && next.sha256!==selected.sha256)
      fail("La mateixa versió té una empremta diferent. No s’ha canviat el sistema.");
  }
  async function check(data) {
    const next=await inspect(data,key);
    guard(next);
    const image=data.subarray(HEADER);
    if (image.length!==next.size || image.length<=32 || image[0]!==0xe9 ||
        image[3]>>4!==5 || image[12]!==9 || image[13] || image[23]!==1 ||
        await digest(image)!==next.sha256 || await digest(image.subarray(0,-32))!==hex(image.subarray(-32))) fail();
    return next;
  }
  return {
    get origin(){return origin;},
    get manifest(){
      const stable=selected.revision===factory.revision ? base.channel==="stable" : selected.revision%1000===999;
      return {...base,version:selected.version,channel:stable?"stable":"candidate",
        update:{...base.update,revision:selected.revision},
        parts:base.parts.map((p,i)=>i===3?{...p,sha256:selected.sha256,size:selected.size}:p)};
    },
    async latest(){
      if(bundle.files)fail("Obre la versió web o tria un fitxer .mica.");
      const next=await inspect(await fetchFile(true,HEADER),key);
      guard(next);
      if(selected.revision%1000===999 && next.revision%1000!==999)
        fail("El canal estable no admet candidates automàticament.");
      selected=next;cached=null;origin="web";
    },
    async choose(file){
      if(!file || file.size<=HEADER || file.size>LIMIT || !/\.mica$/i.test(file.name))
        fail("Tria un sol fitxer .mica signat per a la Waveshare 1.75C.");
      const data=new Uint8Array(await file.arrayBuffer());
      selected=await check(data);
      cached=data;origin="file";
    },
    async package(){
      if(cached)return cached;
      let data;
      if(origin==="embedded"){
        data=new Uint8Array(HEADER+selected.size);
        data.set(envelope);data.set(bytes(bundle.files[part.path]),HEADER);
      }else data=await fetchFile(false,HEADER+selected.size);
      const final=await check(data);
      if(final.revision!==selected.revision || final.sha256!==selected.sha256)
        fail("La versió ha canviat durant la descàrrega. Torna a cercar.");
      cached=data;
      return data;
    },
    async image(){return (await this.package()).subarray(HEADER).slice();}
  };
}
