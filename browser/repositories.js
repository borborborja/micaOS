// Static catalogue adapter for Studio. The access point does not have WAN
// access. On the stand-alone web, remote repositories are opt-in per session.
const MicaRepositories=(()=>{
  const builtin="https://raw.githubusercontent.com/borborborja/micaOS/main/catalogue/index.micarepo";
  const [index,assets]=/*BUILTIN_STORE*/[];
  const bytes=new TextEncoder(),text=new TextDecoder("utf-8",{fatal:true});
  function address(value){
    const bad=()=>Error("Escriu una adreça HTTPS pública sense usuari, clau ni paràmetres.");
    let input=value.trim();
    if(!input.includes("://"))input="https://"+input;
    if(input.length>192||!/^https:\/\/[a-z0-9.-]+(?::[0-9]{1,5})?(?:\/[a-z0-9._~/-]*)?$/i.test(input)||
        /\/\.\.?(\/|$)|\/\//.test(input.substring(8)))throw bad();
    let url;
    try{url=new URL(input)}catch{throw bad()}
    const h=url.hostname;
    if(!h.includes(".")||h.length>80||h.includes("..")||h.endsWith(".")||h.startsWith(".")||
       /\.(?:local|localhost|home|internal|lan)$|^[0-9.]+$/.test(h)||url.port==="0")throw bad();
    if(!url.pathname.endsWith(".micarepo"))url.pathname=url.pathname.replace(/\/?$/,"/index.micarepo");
    if(url.href.length>192)throw bad();
    return url.href;
  }
  function valid(s,n){
    return !!s&&s.trim()===s&&bytes.encode(s).length<=n&&
      /^[\x20-\x7eÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·]+$/u.test(s)&&!s.includes("|");
  }
  function parse(url,s){
    const bad=()=>Error("Índex de catàleg no vàlid. Tria un fitxer .micarepo de micaOS.");
    const lines=s.replace(/\r\n/g,"\n").replace(/\n$/,"").split("\n"),head=lines.shift();
    const prefix="MICA-REPO|1|",name=head.slice(prefix.length);
    if(bytes.encode(s).length>20480||!lines.length||lines.length>64||!head.startsWith(prefix)||!valid(name,36))throw bad();
    const seen=new Set(),hash=/^[0-9a-f]{64}$/;
    const items=lines.map(line=>{
      const fields=line.split("|"),[kind,id,rev,length,crc,digest,tone,title,subtitle,icon,preview]=fields;
      const pet=kind==="pet",size=Number(length),revision=Number(rev),tint=Number(tone);
      if(fields.length!==11||!["face","app","pet"].includes(kind)||!/^[a-z][a-z0-9_]{0,11}$/.test(id)||
         seen.has(kind+":"+id)||!/^[1-9]\d{0,4}$/.test(rev)||revision>65535||!/^[1-9]\d{0,5}$/.test(length)||
         (pet?size<17666||size>786432:size>12288)||!/^[a-f0-9]{8}$/.test(crc)||!hash.test(digest)||
         !/^[0-4]$/.test(tone)||!valid(title,pet?24:22)||subtitle&&!valid(subtitle,30)||
         icon!=="-"&&!/^[0-9a-f]{16}$/.test(icon)||preview!=="-"&&!hash.test(preview))throw bad();
      seen.add(kind+":"+id);
      return {kind,id,revision,size,crc,digest,tint,title,subtitle,icon,preview};
    });
    return {name,url,builtin:url===builtin,items};
  }
  async function get(url,limit,cancel=new AbortController(),timeout=15000){
    const timer=setTimeout(()=>cancel.abort(),timeout);
    try{
      const response=await fetch(url,{signal:cancel.signal,redirect:"error",credentials:"omit",
        referrerPolicy:"no-referrer",cache:"no-store",mode:"cors"});
      if(response.status!==200||!response.body||response.headers.has("content-range")||
         Number(response.headers.get("content-length"))>limit)throw Error();
      const reader=response.body.getReader(),out=new Uint8Array(limit);
      let used=0;
      for(;;){
        const {value,done}=await reader.read();
        if(done)break;
        if(value.length>limit-used){await reader.cancel();throw Error()}
        out.set(value,used);used+=value.length;
      }
      return out.subarray(0,used);
    }catch{throw Error("No s’ha pogut llegir el repositori. Comprova l’adreça, la connexió i si el servidor permet l’accés des del navegador.")}
    finally{clearTimeout(timer);cancel.abort()}
  }
  function create(remote){
    const included=parse(builtin,index),repos=new Map([[builtin,included]]);
    const list=()=>Array.from(repos.values(),r=>({url:r.url,builtin:r.builtin,name:r.name,count:r.items.length}));
    return async (op,args={})=>{
      if(op==="section")return;
      if(op==="list")return list();
      const url=args.url===undefined?builtin:address(args.url),current=repos.get(url);
      if(op==="open"&&current)return current;
      if(!remote&&!["preview","read"].includes(op))throw Error("Aquest catàleg funciona sense internet.");
      if(op==="add"||op==="refresh"){
        if(op==="add"&&current)throw Error("Aquest repositori ja és a la llista.");
        if(!current&&repos.size>=12)throw Error("Treu un repositori per fer lloc.");
        if(!crypto.subtle)throw Error("Obre Mica Web des d’un fitxer local o per HTTPS per comprovar els paquets.");
        const next=parse(url,text.decode(await get(url,20480)));
        repos.set(url,next);return next;
      }
      if(op==="reset"){repos.set(builtin,included);return list()}
      if(op==="remove"&&url!==builtin){repos.delete(url);return list()}
      const preview=op==="preview",digest=args.digest;
      const item=current?.items.find(i=>i[preview?"preview":"digest"]===digest);
      if(!item||(!preview&&op!=="read")||!/^[0-9a-f]{64}$/.test(digest))throw Error("Torna a triar el paquet.");
      if(current===included&&Object.hasOwn(assets,digest))return assets[digest];
      if(!remote||current===included)throw Error("Imatge no disponible.");
      const path=new URL("data/"+digest+(preview?".png":".bin"),url);
      const data=await get(path.href,preview?98304:item.size);
      const actual=Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256",data)),n=>n.toString(16).padStart(2,"0")).join("");
      if(actual!==digest||repos.get(url)!==current||(!preview&&data.length!==item.size))throw Error("El contingut no coincideix amb l’índex.");
      if(preview){
        const hdr=new DataView(data.buffer,data.byteOffset,data.byteLength);
        if(data.length<24||hdr.getUint32(0)!==0x89504e47||hdr.getUint32(4)!==0x0d0a1a0a||
           hdr.getUint32(12)!==0x49484452||hdr.getUint32(16)>1024||hdr.getUint32(20)>1024)throw Error("Miniatura no vàlida.");
      }
      let out="";
      for(let i=0;i<data.length;i+=4096)out+=String.fromCharCode(...data.subarray(i,i+4096));
      return btoa(out);
    };
  }
  return {create,address,valid,fetchBytes:get};
})();
