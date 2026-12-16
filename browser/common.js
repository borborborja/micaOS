// The session key only authorizes this loopback origin. None of the user's
// service credentials are put in sessionStorage, query strings or URLs.
const $=id=>document.getElementById(id);
const all=s=>[...document.querySelectorAll(s)];
const uiButton=(caption,cls,act)=>{
  const b=document.createElement("button");
  b.type="button";b.className=cls;b.textContent=caption;b.onclick=act;return b;
};
const node=(tag,value,cls="")=>{
  const n=document.createElement(tag);n.className=cls;n.textContent=value;return n;
};
const show=(id,visible)=>{$(id).hidden=!visible};
function feedback(id,message="",bad=false){
  const n=$(id);n.classList.toggle("bad",bad);n.hidden=!message;n.textContent=message;
}
let tipTimer;
function notify(msg,bad=false,ms=6500){
  clearTimeout(tipTimer);feedback("watchFeedback",msg,bad);
  if(ms)tipTimer=setTimeout(()=>feedback("watchFeedback"),ms);
}
function warn(e){notify(e.message||"Revisa la configuració.",true)}
function bringWatch(){
  if(matchMedia("(max-width:880px)").matches)$("stage").scrollIntoView({block:"start"});
  else if($("stage").getBoundingClientRect().bottom>innerHeight+18)$("stage").scrollIntoView({block:"nearest"});
}
function operation(button,report,act){
  $(button).onclick=async()=>{
    if($(button).disabled)return;
    $(button).disabled=true;
    try{await act()}catch(e){feedback(report,e.message||"No s’ha pogut completar l’operació.",true)}
    finally{$(button).disabled=false}
  };
}
const program=decode($("program").textContent);
$("program").remove();
if(location.protocol!=="http:"||location.hostname!=="127.0.0.1"||!isSecureContext)
  throw Error("Obre Mica Web amb l’app del Mac o amb «Obre-Mica-Web.command». El fitxer HTML sol no pot connectar els serveis.");
const session=location.hash.slice(1)||sessionStorage.getItem("mica-panel")||"";
history.replaceState(null,"","/mica");
if(!/^[a-zA-Z0-9_-]{43}$/.test(session))throw Error("Falta la sessió local. Obre Mica Web amb el llançador del Mac.");
sessionStorage.setItem("mica-panel",session);
let bridgeState={},g,source,tab="",studio=null,houseBusy=false,usb=null,media=null,call=null;
const randomID=()=>[...crypto.getRandomValues(new Uint8Array(16))].map(x=>hex(x,2)).join("");
const cancelled=()=>new DOMException("Operació cancel·lada.","AbortError");
function problem(message,issue){return Object.assign(new Error(message),{issue})}
async function request(path,data,{generation=bridgeState.generation||"",signal,keepalive=false}={}){
  let r;
  try{
    r=await fetch(path,{method:"POST",headers:{"X-Mica-Session":session,"X-Mica-Profile":generation,
      "Content-Type":"application/json"},body:JSON.stringify(data),credentials:"omit",cache:"no-store",
      redirect:"error",signal,keepalive,referrerPolicy:"no-referrer"});
  }catch(e){
    if(signal?.aborted)throw cancelled();
    throw Error("S’ha perdut el pont local. Torna a obrir Mica Web des del Mac.");
  }
  if(!r.ok){
    let info={};try{info=await r.json()}catch{}
    throw Object.assign(problem(info.error||"Sessió local caducada. Torna a obrir Mica Web.",info.issue),{status:r.status});
  }
  return r;
}
async function api(path,data={},opts){return (await request(path,data,opts)).json()}
// The same three-byte frame envelope as the TLS link. Fetch chunks can end
// anywhere, even in the middle of a marker or a two-byte sample.
async function packets(path,data,opts,handle){
  const response=await request(path,data,opts);
  if(response.headers.get("content-type")!=="application/octet-stream")throw Error("Format del pont incorrecte.");
  const reader=response.body.getReader();
  let block=new Uint8Array();
  try{
    for(;;){
      const {done,value}=await reader.read();
      if(done)break;
      block=block.length?concat(block,value):value;
      let at=0;
      while(at+3<=block.length){
        if(opts.signal?.aborted)throw cancelled();
        const length=block[at+1]*256+block[at+2];
        if(length>16384)throw Error("Fragment massa gran.");
        if(at+3+length>block.length)break;
        const kind=String.fromCharCode(block[at]);
        const payload=block.subarray(at+3,at+length+3);
        if(await handle(kind,payload)===false)return;
        at+=length+3;
      }
      block=block.slice(at);
    }
    if(block.length)throw Error("S’ha tallat la connexió amb la Mica.");
  }finally{await reader.cancel().catch(()=>{});reader.releaseLock()}
}
function finishRemote(id){return api("/web/end",{id},{keepalive:true}).catch(()=>{})}
const scratch=(guest=g)=>new Uint8Array(guest.memory.buffer,guest.webBuffer(),65536);
function cText(guest,ptr,cap){
  if(!ptr)return "";
  const data=new Uint8Array(guest.memory.buffer,ptr,cap),zero=data.indexOf(0);
  return text.decode(zero<0?data:data.subarray(0,zero));
}
function putText(guest,ptr,cap,value){
  const bytes=enc.encode(value);
  if(bytes.length>=cap||bytes.includes(0))throw Error("Aquest camp és massa llarg.");
  const data=new Uint8Array(guest.memory.buffer,ptr,cap);
  data.fill(0);data.set(bytes);
}
function clip(value,max){
  const out=new Uint8Array(max),{written}=enc.encodeInto(value,out);
  return text.decode(out.subarray(0,written));
}
function record(guest,slot,body=true){
  if(slot<0||slot>=14)return null;
  const n=guest.webSize(slot);
  const skip=body&&n>24?(new Uint8Array(guest.memory.buffer,guest.webFile(slot),3)[2]===50?36:24):0;
  if(n<=skip)return null;
  return new Uint8Array(guest.memory.buffer,guest.webFile(slot)+skip,n-skip);
}
const isHome=bytes=>bytes?.length>=5&&bytes[0]===77&&bytes[1]===72&&bytes[2]===65&&bytes[3]===49&&bytes[4]===10;
function snapshotRecord(guest){
  if(!guest.webFlush())throw Error("Acaba el canvi pendent al rellotge abans de desar.");
  const files=Array.from({length:14},(_,i)=>{const a=record(guest,i,false);return a?base64(a):""});
  return files.slice(10).some(Boolean)?files:files.slice(0,10);
}
