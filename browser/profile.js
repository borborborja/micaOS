// MWEB1 is authenticated with a per-file random IV. The non-exportable key
// stays in this tab. The local service is a compare-and-swap ciphertext store.
let profileKey=null,profileSalt="",revision="",importing="",saveTimer,saveWork=null,profileBusy=false;
let changeId=0,savedId=0,conflict=false,vaultDamaged=false;
const descriptor=enc.encode("Mica Web 1");
const vault=(op,data={})=>api("/web/vault",{op,...data});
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
function profileData(){
  const voice=voiceOptions();
  if(voice.url)validateGateway(voice.url);
  return {version:1,preferences:settings(),radio:{...wifi},voice,
    files:snapshotRecord(g),pets:collection};
}
async function seal(key,salt){
  const iv=crypto.getRandomValues(new Uint8Array(12)),body=enc.encode(JSON.stringify(profileData()));
  try{
    if(body.length>1179600)throw Error("El perfil és massa gran. Exporta alguna mascota per fer lloc.");
    const sealed=await crypto.subtle.encrypt({name:"AES-GCM",iv,additionalData:descriptor,tagLength:128},key,body);
    return ["MWEB1",salt,b64url(iv),b64url(new Uint8Array(sealed))].join(".");
  }finally{body.fill(0)}
}
async function decrypt(content,pass){
  if(typeof content!=="string"||content.length>1600000||
    !/^MWEB1\.[a-zA-Z0-9_-]{22}\.[a-zA-Z0-9_-]{16}\.[a-zA-Z0-9_-]{24,1572864}$/.test(content))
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
function checkedPets(pets){
  const invalid=()=>new Error("La col·lecció de mascotes no és vàlida.");
  if(!pets||typeof pets.items!=="object"||!pets.items||Object.keys(pets.items).length>8)throw invalid();
  const items={};
  for(const [id,p] of Object.entries(pets.items)){
    if(!/^[a-f0-9]{8}$/.test(id)||typeof p?.payload!=="string"||p.payload.length>70000)throw invalid();
    const raw=decode(p.payload);mpxInfo(raw);
    if(crc(raw)!==id)throw invalid();
    items[id]={payload:p.payload,recipe:p.recipe?checkRecipe(p.recipe):null};
  }
  return {items,selected:typeof pets.selected==="string"&&Object.hasOwn(items,pets.selected)?pets.selected:""};
}
async function validated(data){
  const bad=()=>new Error("El perfil conté dades incompatibles. Es conserva la sessió actual.");
  if(data?.version!==1||!Array.isArray(data.files)||![10,14].includes(data.files.length)||!data.radio||!data.voice)throw bad();
  const {ssid,password}=data.radio;
  const network=checkWifi(ssid,password,!password),shelf=checkedPets(data.pets);
  const v=data.voice;
  if(!["talk","agent"].includes(v.engine)||!Object.keys(voiceOptions()).every(k=>typeof v[k]==="string"&&v[k].length<=1024&&
    !/[\x00-\x1f\x7f]/.test(v[k])))throw bad();
  if(v.url)validateGateway(v.url);
  const guest=await createSimulator(program,localTime(0));
  for(const [slot,raw] of data.files.entries()){
    if(raw==="")continue;
    if(typeof raw!=="string"||raw.length>70000)throw bad();
    const file=decode(raw);
    scratch(guest).set(file);
    if(!guest.webLoad(slot,file.length))throw bad();
  }
  if(!guest.webMount())throw bad();
  putSettings(guest,{swipes:0,...MicaButtons.defaults,...data.preferences});
  if(homeConfigured(guest))parseHouse(record(guest,guest.webHome()));
  return {guest,network,shelf,voice:v};
}
function activeChanges(){return changeId!==savedId}
function profileLabel(){
  const locked=!!revision&&!profileKey;
  $("profileLink").textContent=vaultDamaged?"Recupera el perfil":locked?"Obre el perfil":profileKey?"El meu perfil":"Desa el perfil";
  $("saveState").textContent=vaultDamaged?"Perfil malmès":conflict?"Revisa la còpia":saveWork?"Desant…":locked?"Perfil bloquejat":
    profileKey?(activeChanges()?"Canvis pendents":"Perfil xifrat al Mac"):activeChanges()?"Canvis sense desar":"Només en aquesta sessió";
  $("saveState").dataset.dirty=String(activeChanges()||conflict);
  $("welcomeBack").textContent=vaultDamaged?"Recupera el perfil":"Obre el perfil desat";
  show("welcomeBack",locked);
}
function profileView(){
  const locked=!!revision&&!profileKey,load=!!importing||locked,active=!!profileKey&&!importing;
  const s=settings(),home=currentHome();
  $("profileTitle").textContent=importing?"Importa una còpia":locked?"Obre la teva Mica":active?"El teu perfil":"Desa la teva Mica";
  $("saveInfo").textContent=importing?"Introdueix la contrasenya de la còpia. Podràs revisar el canvi abans d’aplicar-lo.":
    locked?"Hi ha un perfil xifrat en aquest Mac. Obre’l per recuperar els ajustos i les apps.":
    active?"El desament automàtic està activat en aquesta pestanya. Bloqueja el perfil abans de deixar el Mac.":
    "Xifra el que has preparat i recupera-ho quan vulguis. Els canvis aplicats es desaran automàticament en aquest Mac.";
  $("profileItems").replaceChildren(node("b","Sessió actual · "+s.name),
    node("p",[s.daily?"Alarma "+pad(Math.floor(s.alarm/60))+":"+pad(s.alarm%60):"",
      wifi.ssid?"Wi-Fi configurat":"",home?home.tiles.length+" entitats":"",record(g,8)?"Mascota personalitzada":"",
      Array.from({length:8},(_,i)=>record(g,i)).filter(Boolean).length+" apps"].filter(Boolean).join(" · ")));
  show("phraseRow",!active);show("repeatRow",!active&&!load);show("keepPhrase",!active&&!load);
  show("cancelLoad",!!importing);show("lock",active);
  show("export",!importing);show("import",!importing);show("removeProfile",active&&!!revision);
  $("persist").textContent=importing?"Revisa la còpia":locked?"Desbloqueja":active?"Desa ara":"Desa i xifra";
  const recover=vaultDamaged&&!importing;
  show("persist",!recover);
  if(recover){
    $("profileTitle").textContent="Recupera la teva Mica";
    $("saveInfo").textContent="El fitxer del Mac està malmès. Importa una còpia .micaweb amb la contrasenya original. El fitxer malmès es conservarà a part.";
    show("phraseRow",false);show("export",false);
  }
  profileLabel();
}
async function saveNow(){
  clearTimeout(saveTimer);
  if(!profileKey||conflict)return;
  if(saveWork){await saveWork;if(activeChanges())return saveNow();return}
  const when=changeId;
  saveWork=(async()=>{
    const content=await seal(profileKey,profileSalt);
    const saved=await vault("save",{revision,content});
    revision=saved.revision;savedId=when;
  })();
  profileLabel();
  try{await saveWork}
  catch(e){if(e.status===409)conflict=true;feedback("profileReport",e.message,true);throw e}
  finally{saveWork=null;profileLabel()}
}
function touchProfile(){
  changeId++;profileLabel();
  if(profileKey&&!profileBusy&&!conflict){
    clearTimeout(saveTimer);
    saveTimer=setTimeout(()=>saveNow().catch(e=>notify(e.message,true)),450);
  }
}
function requireApplied(){
  if(prefsDirty)throw Error("Obre Ajustos i aplica o descarta els canvis pendents.");
  if(houseDirty)throw Error("Obre Casa i desa o cancel·la els canvis pendents.");
}
function safeToReplace(){
  if(radio)throw Error("Desconnecta primer el rellotge físic a Bluetooth.");
  if(usb||houseBusy||lookup||voiceBusy||call||media||studio?.busy)throw Error("Acaba les connexions i els canvis en curs abans de substituir el perfil.");
}
async function loadProfile(){
  safeToReplace();
  const copy=!!importing;
  const envelope=copy?{content:importing,revision}:await vault("read");
  const {key,salt,data}=await decrypt(envelope.content,$("phrase").value);
  const next=await validated(data),house=parseHouse(record(next.guest,next.guest.webHome()));
  safeToReplace();
  if(copy||activeChanges()||prefsDirty||houseDirty){
    const summary=[copy?"Importa aquest perfil?":"Substitueix la sessió actual?",
      "Rellotge · "+data.preferences.name,
      "OpenClaw · "+(data.voice.url||"sense configurar"),"Casa · "+(house?.url||"sense configurar"),
      house&&!house.tls?"ATENCIÓ · Aquest perfil utilitza HTTP sense xifrar.":"",
      "Els canvis de la sessió actual es perdran.",vaultDamaged?"Es conservarà el fitxer malmès i es desarà la còpia importada.":copy&&revision?"També se substituirà el perfil desat en aquest Mac.":""].filter(Boolean).join("\n");
    if(!confirm(summary)){feedback("profileReport","S’ha conservat la sessió actual.");return}
  }
  if(bridgeState.running&&[...(next.voice.engine==="talk"?talkFields:[]),"url","session","engine","port","host"].some(k=>(bridgeState.saved[k]||"")!==(next.voice[k]||""))){
    throw Error("El pont utilitza una altra configuració. Atura’l a Veu abans de carregar aquest perfil.");
  }
  if(copy){
    revision=(await vault(vaultDamaged?"restore":"save",{revision,content:importing,confirm:vaultDamaged})).revision;
    vaultDamaged=false;
  }
  else revision=envelope.revision;
  clearEditor();tickets.clear();clearTurn();wifi=next.network;collection=next.shelf;
  installGuest(next.guest);setVoice(next.voice);
  profileKey=key;profileSalt=salt;importing="";changeId=savedId=0;conflict=false;
  profileView();updateOverview();showTab("start");
  notify("Perfil obert. Les càmeres i el micròfon continuen apagats.");
}
function passForExport(){
  const pass=$("phrase").value;
  if(pass!==$("repeat").value)throw Error("Les dues contrasenyes han de coincidir.");
  return pass;
}
async function protect(){
  if(importing||revision&&!profileKey){await loadProfile();return}
  requireApplied();
  if(!profileKey){
    const salt=b64url(crypto.getRandomValues(new Uint8Array(16)));
    const key=await derive(passForExport(),salt);
    const content=await seal(key,salt);
    revision=(await vault("save",{revision:"",content})).revision;
    profileKey=key;profileSalt=salt;savedId=changeId;
  }else{
    if(conflict)throw Error("Exporta una còpia i torna a obrir el perfil del Mac.");
    await saveNow();
  }
  profileView();feedback("profileReport","Perfil xifrat i desat al Mac.");
}
async function exportProfile(){
  requireApplied();
  let content;
  if(revision&&!profileKey){
    if(activeChanges())throw Error("Desbloqueja el perfil primer. La còpia desada no inclou els canvis d’aquesta sessió.");
    content=(await vault("read")).content;
  }else if(profileKey)content=await seal(profileKey,profileSalt);
  else{
    const salt=b64url(crypto.getRandomValues(new Uint8Array(16)));
    content=await seal(await derive(passForExport(),salt),salt);
  }
  const link=document.createElement("a");
  link.href=URL.createObjectURL(new Blob([content],{type:"application/octet-stream"}));
  link.download="Mica-"+new Date().toISOString().slice(0,10)+".micaweb";link.click();
  setTimeout(()=>URL.revokeObjectURL(link.href),4000);
  feedback("profileReport","Còpia xifrada preparada. Desa-la en un lloc segur.");
}
function wipePass(){$("phrase").value=$("repeat").value=""}
function profileAction(id,fn){
  $(id).onclick=async()=>{
    if(profileBusy)return;
    const buttons=all('[data-page="profile"] button');
    profileBusy=true;micUI();buttons.forEach(b=>b.disabled=true);
    clearTimeout(saveTimer);feedback("profileReport");
    try{if(saveWork)await saveWork;await fn()}
    catch(e){feedback("profileReport",e.message,true)}
    finally{
      wipePass();profileBusy=false;micUI();buttons.forEach(b=>b.disabled=false);profileLabel();
      if(profileKey&&!conflict&&activeChanges())saveNow().catch(e=>notify(e.message,true));
    }
  };
}
async function resetWatch(){
  requireApplied();safeToReplace();
  const fresh=await validated(profileData());
  installGuest(fresh.guest);clearTurn();
  if(tab==="studio")openStudio("apps");
  notify("Rellotge reiniciat. S’han conservat les apps i els ajustos aplicats.");
}
function setupProfiles(){
  profileAction("persist",protect);profileAction("export",exportProfile);
  profileAction("lock",async()=>{
    safeToReplace();
    if(conflict)throw Error("Exporta la còpia abans de tancar. El fitxer del Mac podria haver canviat.");
    if((prefsDirty||houseDirty)&&!confirm("Es perdran els camps que encara no hagis aplicat. Bloqueja el perfil?"))return;
    await saveNow();profileKey=null;location.reload();
  });
  profileAction("removeProfile",async()=>{
    safeToReplace();
    if(!confirm("Vols esborrar del Mac el perfil xifrat? La sessió actual quedarà oberta sense desament automàtic."))return;
    revision=(await vault("delete",{confirm:true,revision})).revision;
    profileKey=null;profileSalt="";conflict=false;touchProfile();profileView();
    feedback("profileReport","S’ha esborrat la còpia local. El pont conserva la seva pròpia vinculació.");
  });
  $("import").onclick=()=>{$("archive").value="";$("archive").click()};
  $("archive").onchange=async()=>{
    const file=$("archive").files[0];
    if(!file)return;
    try{
      if(file.size>1600000)throw Error("Fitxer massa gran.");
      const content=await file.text();
      if(!content.startsWith("MWEB1."))throw Error("Selecciona un perfil xifrat .micaweb.");
      wipePass();importing=content;profileView();feedback("profileReport");$("phrase").focus();
    }catch(e){feedback("profileReport",e.message,true)}
    finally{$("archive").value=""}
  };
  $("cancelLoad").onclick=()=>{importing="";wipePass();profileView();feedback("profileReport")};
  $("restart").onclick=()=>{if(!profileBusy)resetWatch().catch(warn)};
}
