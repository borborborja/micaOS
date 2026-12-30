// This part of MWEB1 is shared by the standalone file and the Mac client.
const prefsKeys=["pixel","color","face","lang","zone","idle","dark","shortcut","volume","alarm","daily","aod","economy","dnd","weather","lat","lon","brightness","speech","triple","hold","swipes","lightTone","lightLevel","alarmSound"];
function cText(guest,ptr,cap){
  if(!ptr)return "";
  const data=new Uint8Array(guest.memory.buffer,ptr,cap),zero=data.indexOf(0);
  return text.decode(zero<0?data:data.subarray(0,zero));
}
function settings(guest=g){
  const ptr=guest.getSettings();
  const data=new Int32Array(guest.memory.buffer,ptr,prefsKeys.length);
  return {...Object.fromEntries(prefsKeys.map((k,i)=>[k,data[i]])),
    pages:cText(guest,guest.homeOrder(),21),
    ...Object.fromEntries(MicaButtons.ids.map((k,i)=>[k,cText(guest,guest.keyApp(i),13)])),name:cText(guest,guest.nickname(),25),city:cText(guest,guest.cityName(),33)};
}
function record(guest,slot,body=true){
  if(slot<0||slot>=16)return null;
  const n=guest.webSize(slot);
  const skip=body&&n>24?(new Uint8Array(guest.memory.buffer,guest.webFile(slot),3)[2]===50?36:24):0;
  if(n<=skip)return null;
  return new Uint8Array(guest.memory.buffer,guest.webFile(slot)+skip,n-skip);
}
const isHome=bytes=>bytes?.length>=5&&bytes[0]===77&&bytes[1]===72&&bytes[2]===65&&bytes[3]===49&&bytes[4]===10;
const isTasks=b=>b?.length>=4&&b[0]===77&&b[1]===84&&b[2]===83&&b[3]===49;
const isTimer=b=>b?.length===32&&b[0]===77&&b[1]===80&&b[2]===79&&b[3]===49;
const appBody=b=>isHome(b)?enc.encode(builtinApps[0]):isTimer(b)?enc.encode(builtinApps[1]):isTasks(b)?enc.encode(builtinApps[2]):b;
const descriptor=enc.encode("Mica Web 1");
const b64url=bytes=>base64(bytes).replace(/=/g,"").replace(/\+/g,"-").replace(/\//g,"_");
const fromURL=s=>{
  const b=decode(s.replace(/-/g,"+").replace(/_/g,"/"));
  if(b64url(b)!==s)throw Error("La codificació del perfil és incorrecta.");
  return b;
};
async function derive(phrase,salt){
  if([...phrase].length<10||phrase.length>256)throw Error("Tria una contrasenya de com a mínim 10 caràcters.");
  const secret=enc.encode(phrase);
  try{
    const material=await crypto.subtle.importKey("raw",secret,"PBKDF2",false,["deriveKey"]);
    return await crypto.subtle.deriveKey({name:"PBKDF2",salt:fromURL(salt),hash:"SHA-256",iterations:600000},
      material,{name:"AES-GCM",length:256},false,["encrypt","decrypt"]);
  }finally{secret.fill(0)}
}
// Eight saved animations and the active watch file can each reach 768 KiB
// before the two base64 encodings. Keep a bound on the entire profile too.
const archiveLimit=14*1024*1024;
async function sealArchive(key,salt,payload){
  const iv=crypto.getRandomValues(new Uint8Array(12)),body=enc.encode(JSON.stringify(payload));
  try{
    if(body.length>10*1024*1024)throw Error("El perfil és massa gran. Exporta alguna mascota per fer lloc.");
    const sealed=await crypto.subtle.encrypt({name:"AES-GCM",iv,additionalData:descriptor,tagLength:128},key,body);
    return ["MWEB1",salt,b64url(iv),b64url(new Uint8Array(sealed))].join(".");
  }finally{body.fill(0)}
}

// Only design settings have a portable meaning in the offline edition.
// Ignore test alarms, weather coordinates, networks, messages and audio.
const designKeys=["name","pixel","color","face","lang","swipes","pages",...MicaButtons.keys,...MicaButtons.ids];

const scratch=(guest=g,slot=-1)=>new Uint8Array(guest.memory.buffer,guest.webBuffer(),[8,14,15].includes(slot)?768*1024+24:65536);
function putText(guest,ptr,cap,value){
  const bytes=enc.encode(value);
  if(bytes.length>=cap||bytes.includes(0))throw Error("Aquest camp és massa llarg.");
  const data=new Uint8Array(guest.memory.buffer,ptr,cap);
  data.fill(0);data.set(bytes);
}
function putSettings(guest,o,epoch=localTime(o.zone)){
  const ptr=guest.getSettings();
  if(o)o={lightTone:0,lightLevel:3,alarmSound:0,...o};
  if(!o || typeof o.name!=="string" || !o.name.trim() || typeof o.city!=="string" ||
     /[\x00-\x1f\x7f]/.test(o.name+o.city)||!prefsKeys.every(k=>Number.isSafeInteger(o[k])) ||
     prefsKeys.some(k=>k!=="lat"&&k!=="lon"&&k!=="alarm"&&(o[k]<0||o[k]>255)) ||
     o.alarm<0||o.alarm>=1440||Math.abs(o.lat)>900000||Math.abs(o.lon)>1800000 ||
     ["daily","aod","economy","dnd","weather"].some(k=>o[k]>1))
    throw Error("Revisa el nom i els valors del rellotge.");
  MicaButtons.checked(o);
  if(!MicaButtons.validPages(o.pages===undefined?"":o.pages))throw Error("La distribució de l’inici no és vàlida.");
  putText(guest,guest.homeOrder(),21,o.pages||"");
  MicaButtons.ids.forEach((key,i)=>putText(guest,guest.keyApp(i),13,o[key]));
  putText(guest,guest.nickname(),25,o.name);putText(guest,guest.cityName(),33,o.city);
  const fields=new Int32Array(guest.memory.buffer,ptr,prefsKeys.length);
  prefsKeys.forEach((key,i)=>fields[i]=o[key]);
  const apply=guest.demoRestore||guest.applySettings;
  if(!apply(epoch))throw Error("Desbloqueja la Mica i revisa els valors. El nom admet fins a 24 bytes de text.");
  guest.webAwake?.();
}
async function decrypt(content,pass){
  if(typeof content!=="string"||content.length>archiveLimit||
    !/^MWEB1\.[a-zA-Z0-9_-]{22}\.[a-zA-Z0-9_-]{16}\.[a-zA-Z0-9_-]{24,}$/.test(content))
    throw Error("Tria una còpia .micaweb vàlida.");
  const [,salt,nonce,body]=content.split(".");
  const key=await derive(pass,salt);
  let plain;
  try{
    plain=new Uint8Array(await crypto.subtle.decrypt({name:"AES-GCM",iv:fromURL(nonce),additionalData:descriptor,tagLength:128},key,fromURL(body)));
    return {key,salt,data:JSON.parse(text.decode(plain))};
  }catch{throw Error("Contrasenya incorrecta o còpia alterada. El perfil actual es conserva.")}
  finally{plain?.fill(0)}
}
const invalidDesign=()=>new Error("El disseny és incompatible. La teva Mica es conserva.");
function readDesign(data){
  const source=data?.design;
  if(data?.kind!=="design"||data.version!==1||!source||typeof source!=="object"||
    !Array.isArray(data.files)||![14,16].includes(data.files.length)||!designKeys.every(k=>k==="pages"||Object.hasOwn(source,k))||
    !Number.isInteger(source.face)||source.face<0||source.face>9||!Number.isInteger(source.pixel)||
    source.pixel<0||source.pixel>1||typeof source.name!=="string"||!source.name.trim())throw invalidDesign();
  const design=MicaButtons.checked(Object.fromEntries(designKeys.filter(k=>Object.hasOwn(source,k)).map(k=>[k,source[k]])));
  if(Object.hasOwn(design,"pages")&&(!MicaButtons.validPages(design.pages) ||
      design.pages&&!design.pages.includes(String(design.face))))throw invalidDesign();
  const files=data.files.map((packed,slot)=>{
    if(packed==="")return null;
    if(typeof packed!=="string"||packed.length>([8,14,15].includes(slot)?1048576+32:70000))throw invalidDesign();
    const bytes=decode(packed);
    if(!bytes.length||isHome(bytes)||isTasks(bytes)||isTimer(bytes)||base64(bytes)!==packed)throw invalidDesign();
    return bytes;
  });
  return {design,files};
}
