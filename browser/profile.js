// MWEB1 is authenticated with a per-file random IV. The non-exportable key
// stays in this tab. The local service is a compare-and-swap ciphertext store.
let profileKey=null,profileSalt="",revision="",importing="",saveTimer,saveWork=null,profileBusy=false;
let changeId=0,savedId=0,conflict=false,vaultDamaged=false;
const vault=(op,data={})=>api("/web/vault",{op,...data});
function profileData(){
  const voice=voiceOptions();
  if(voice.url)validateGateway(voice.url);
  return {version:1,preferences:settings(),radio:{...wifi},voice,
    files:snapshotRecord(g),pets:collection,calendars:agenda.subscriptions()};
}
const seal=(key,salt)=>sealArchive(key,salt,profileData());
// The frame loop checks for watch-side edits once a second. If a change
// was already included in this save it must not trigger a second write.
function storedSnapshot(key,salt){
  const payload=profileData();
  seenSettings=JSON.stringify(payload.preferences);
  seenRevision=g.webRevision();
  return sealArchive(key,salt,payload);
}
function checkedPets(pets){
  const invalid=()=>new Error("La col·lecció de mascotes no és vàlida.");
  if(!pets||typeof pets.items!=="object"||!pets.items||Object.keys(pets.items).length>8)throw invalid();
  const items={};
  for(const [id,p] of Object.entries(pets.items)){
    if(!/^[a-f0-9]{8}$/.test(id)||typeof p?.payload!=="string"||p.payload.length>1048576)throw invalid();
    const raw=decode(p.payload);mpxInfo(raw);
    if(crc(raw)!==id)throw invalid();
    items[id]={payload:p.payload,recipe:p.recipe?checkRecipe(p.recipe):null};
  }
  return {items,selected:typeof pets.selected==="string"&&Object.hasOwn(items,pets.selected)?pets.selected:""};
}
async function validated(data,overlays=new Map()){
  const bad=()=>new Error("El perfil conté dades incompatibles. Es conserva la sessió actual.");
  if(data?.version!==1||!Array.isArray(data.files)||![10,14,16].includes(data.files.length)||!data.radio||!data.voice)throw bad();
  const network=MicaWireless.credentials(MicaWireless.profile(data.radio)),shelf=checkedPets(data.pets);
  const v=data.voice;
  if(!["talk","agent"].includes(v.engine)||!Object.keys(voiceOptions()).every(k=>typeof v[k]==="string"&&v[k].length<=1024&&
    !/[\x00-\x1f\x7f]/.test(v[k])))throw bad();
  if(v.url)validateGateway(v.url);
  const guest=await createSimulator(program,localTime(0));
  for(const [slot,raw] of data.files.entries()){
    if(raw==="")continue;
    if(typeof raw!=="string"||raw.length>([8,14,15].includes(slot)?1048576+32:70000))throw bad();
    const file=decode(raw);
    scratch(guest,slot).set(file);
    if(!guest.webLoad(slot,file.length))throw bad();
  }
  for(const [slot,bytes] of overlays){
    scratch(guest,slot).set(bytes);
    if(!guest.webPackage(slot,bytes.length))throw bad();
  }
  if(!guest.webMount())throw bad();
  putSettings(guest,{swipes:0,...MicaButtons.defaults,...data.preferences});
  if(homeConfigured(guest))parseHouse(record(guest,guest.webHome()));
  return {guest,network,shelf,voice:v,calendars:MicaCalendar.sources(data.calendars??[])};
}
function activeChanges(){return changeId!==savedId}
function profileLabel(){
  const locked=!!revision&&!profileKey;
  $("profileLink").textContent=webText(vaultDamaged?"Recupera el perfil":locked?"Obre el perfil":profileKey?"El meu perfil":"Desa el perfil");
  $("saveState").textContent=webText(vaultDamaged?"Perfil malmès":conflict?"Revisa la còpia":saveWork?"Desant…":locked?"Perfil bloquejat":
    profileKey?(activeChanges()?"Canvis pendents":"Perfil xifrat al Mac"):activeChanges()?"Canvis sense desar":"Només en aquesta sessió");
  $("saveState").dataset.dirty=String(activeChanges()||conflict);
  $("welcomeBack").textContent=vaultDamaged?"Recupera el perfil":"Obre el perfil desat";
  show("welcomeBack",locked);
}
function profileView(){
  const locked=!!revision&&!profileKey,load=!!importing||locked,active=!!profileKey&&!importing;
  const s=settings(),home=currentHome(),apps=Array.from({length:8},(_,i)=>record(g,i)).filter(Boolean).length;
  $("profileTitle").textContent=webText(importing?"Importa una còpia":locked?"Obre la teva Mica":active?"El teu perfil":"Desa la teva Mica");
  $("saveInfo").textContent=webText(importing?"Introdueix la contrasenya de la còpia. Podràs revisar el canvi abans d’aplicar-lo.":
    direct?"Els canvis duren fins que tanques la pestanya. Desa un fitxer .micaweb xifrat o importa una còpia de Mica Web.":
    locked?"Hi ha un perfil xifrat en aquest Mac. Obre’l per recuperar els ajustos i les apps.":
    active?"El desament automàtic està activat en aquesta pestanya. Bloqueja el perfil abans de deixar el Mac.":
    "Xifra el que has preparat i recupera-ho quan vulguis. Els canvis aplicats es desaran automàticament en aquest Mac.");
  $("profileItems").replaceChildren(node("b",webText("Sessió actual")+" · "+s.name),
    node("p",[s.daily?"Alarma "+pad(Math.floor(s.alarm/60))+":"+pad(s.alarm%60):"",
      agenda.subscriptions().length?agenda.subscriptions().length+" subscripcions amb les dades d’accés":"",
      wifi.ssid?"Wi-Fi · "+MicaWireless.profile(wifi).length:"",home?home.tiles.length+" entitats":"",record(g,8)?"Mascota personalitzada":"",
      apps+(apps===1?" app":" apps")].filter(Boolean).join(" · ")));
  show("phraseRow",!active);show("repeatRow",!active&&!load);show("keepPhrase",!active&&!load);
  show("cancelLoad",!!importing);show("lock",active);
  show("export",!importing);show("import",!importing);show("removeProfile",active&&!!revision);
  $("persist").textContent=webText(importing?"Revisa la còpia":locked?"Desbloqueja":active?"Desa ara":"Desa i xifra");
  const recover=vaultDamaged&&!importing;
  show("persist",!recover&&(!direct||!!importing));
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
    const content=await storedSnapshot(profileKey,profileSalt);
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
  if(studio?.dirtyHome)throw Error("Obre Taller → Inici. Sincronitza els canvis o prem Desfés abans de continuar.");
  if(prefsDirty)throw Error("Obre Ajustos i aplica o descarta els canvis pendents.");
  if(houseDirty)throw Error("Obre Casa i desa o cancel·la els canvis pendents.");
}
function safeToReplace(allowCable=false){
  if(radio)throw Error("Desconnecta primer el rellotge físic a Bluetooth.");
  if(serialPeer&&!allowCable)throw Error("Desconnecta primer el rellotge físic per USB.");
  if(notes.busy())throw Error("Atura primer la nota de veu.");
  if(usb||houseBusy||lookup||voiceBusy||call||media||studio?.busy)throw Error("Acaba les connexions i els canvis en curs abans de substituir el perfil.");
}
async function loadProfile(){
  safeToReplace();
  const copy=!!importing;
  const envelope=copy?{content:importing,revision}:await vault("read");
  const {key,salt,data}=await decrypt(envelope.content,$("phrase").value);
  if(copy&&data?.kind==="design")return importDesign(data);
  const next=await validated(data),house=parseHouse(record(next.guest,next.guest.webHome()));
  safeToReplace();
  if(copy||activeChanges()||prefsDirty||houseDirty||studio?.dirtyHome||wristDraft||notes.count()||agenda.hasData()){
    const summary=[copy?"Importa aquest perfil?":"Substitueix la sessió actual?",
      "Rellotge · "+data.preferences.name,
      "OpenClaw · "+(data.voice.url||"sense configurar"),"Casa · "+(house?.url||"sense configurar"),
      direct&&next.calendars.length?"Les subscripcions del fitxer es conservaran, sense consultar-les en aquest mode.":copy&&next.calendars.length?"En acceptar, Mica Web podrà consultar amb les credencials desades aquests calendaris · "+next.calendars.map(c=>new URL(c.url).host).join(", "):"",
      house&&!house.tls?"ATENCIÓ · Aquest perfil utilitza HTTP sense xifrar.":"",
      notes.count()?"Les notes de veu de la pestanya es perdran.":"",
      agenda.hasData()?"Es perdran les cites i els esborranys de l’agenda de la pestanya.":"",
      "Els canvis de la sessió actual es perdran.",vaultDamaged?"Es conservarà el fitxer malmès i es desarà la còpia importada.":copy&&revision?"També se substituirà el perfil desat en aquest Mac.":""].filter(Boolean).join("\n");
    if(!confirm(summary)){feedback("profileReport","S’ha conservat la sessió actual.");return}
  }
  if(bridgeState.running&&[...(next.voice.engine==="talk"?talkFields:[]),"url","session","engine","port","host"].some(k=>(bridgeState.saved[k]||"")!==(next.voice[k]||""))){
    throw Error("El pont utilitza una altra configuració. Atura’l a Veu abans de carregar aquest perfil.");
  }
  if(direct){
    dropStagedLink();
  }else if(copy){
    revision=(await vault(vaultDamaged?"restore":"save",{revision,content:importing,confirm:vaultDamaged})).revision;
    vaultDamaged=false;
  }
  else revision=envelope.revision;
  clearEditor();tickets.clear();clearTurn();wifi=next.network;collection=next.shelf;
  installGuest(next.guest);setVoice(next.voice);
  profileKey=direct?null:key;profileSalt=direct?"":salt;importing="";changeId=savedId=0;conflict=false;
  agenda.restore(next.calendars);profileView();updateOverview();showTab("start");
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
    const when=changeId;
    const content=await storedSnapshot(key,salt);
    revision=(await vault("save",{revision:"",content})).revision;
    profileKey=key;profileSalt=salt;savedId=when;
  }else{
    if(conflict)throw Error("Exporta una còpia i torna a obrir el perfil del Mac.");
    await saveNow();
  }
  profileView();feedback("profileReport","Perfil xifrat i desat al Mac.");
}
async function exportProfile(){
  requireApplied();
  const when=changeId;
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
  if(direct)savedId=when;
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
  if(wristDraft&&!confirm("Reinicia la Mica? Es perdrà l’esborrany de l’inici del rellotge desconnectat."))return;
  if(notes.count()&&!confirm("Reinicia la Mica? Les notes es conservaran només en aquesta pestanya."))return;
  const fresh=await validated(profileData());
  safeToReplace();installGuest(fresh.guest,true);clearTurn();
  if(tab==="studio")openStudio("apps");
  notify("Rellotge reiniciat. S’han conservat les apps i els ajustos aplicats.");
}
function setupProfiles(){
  profileAction("persist",protect);profileAction("export",exportProfile);
  profileAction("lock",async()=>{
    safeToReplace();
    if(conflict)throw Error("Exporta la còpia abans de tancar. El fitxer del Mac podria haver canviat.");
    const pending=[
      studio?.dirtyHome||wristDraft?"Es perdrà l’esborrany de l’inici.":"",
      prefsDirty||houseDirty?"Es perdran els camps que encara no hagis aplicat.":"",
      notes.count()?"Les notes de veu que no hagis baixat es perdran.":"",
      agenda.dirty()?"Es perdran les cites sense exportar i els esborranys. Pots baixar les cites en format .ics a Agenda.":""
    ].filter(Boolean);
    if(pending.length&&!confirm(["Vols bloquejar el perfil?",...pending].join("\n\n")))return;
    await saveNow();safeToReplace();
    // The user has reviewed the temporary data above. A second, generic
    // browser prompt could otherwise cancel the reload after dropping the key.
    window.removeEventListener("beforeunload",preventLoss);
    notes.clear();agenda.clear();profileKey=null;location.reload();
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
      if(file.size>archiveLimit)throw Error("Fitxer massa gran.");
      const content=await file.text();
      if(!content.startsWith("MWEB1."))throw Error("Selecciona un perfil xifrat .micaweb.");
      wipePass();importing=content;profileView();feedback("profileReport");$("phrase").focus();
    }catch(e){feedback("profileReport",e.message,true)}
    finally{$("archive").value=""}
  };
  $("cancelLoad").onclick=()=>{importing="";wipePass();profileView();feedback("profileReport")};
  $("restart").onclick=()=>{if(!profileBusy)resetWatch().catch(warn)};
}
