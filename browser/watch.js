// The watch and USB installer share these settings. Only the SSID and its
// key live outside the simulated radio, so the watch cannot change Mac Wi-Fi.
const prefsKeys=["pixel","color","face","lang","zone","idle","dark","shortcut","volume","alarm","daily","aod","economy","dnd","weather","lat","lon","brightness","speech","triple","hold","swipes"];
const zones=["Europe/Madrid","UTC","Europe/London","America/New_York","America/Los_Angeles","Asia/Tokyo","Australia/Sydney","America/Chicago"].map(timeZone=>
  new Intl.DateTimeFormat("en-GB",{timeZone,year:"numeric",month:"2-digit",day:"2-digit",hour:"2-digit",minute:"2-digit",second:"2-digit",hourCycle:"h23"}));
const localTime=zone=>{
  if(!zones[zone])throw Error("La zona horària és incorrecta.");
  const d=Object.fromEntries(zones[zone].formatToParts(new Date()).map(x=>[x.type,+x.value]));
  return Date.UTC(d.year,d.month-1,d.day,d.hour,d.minute,d.second)/1000;
};
let wifi={ssid:"",password:""},collection={items:{},selected:""},prefsDirty=false,chosenColor=0;
function settings(guest=g){
  const ptr=guest.getSettings();
  const data=new Int32Array(guest.memory.buffer,ptr,prefsKeys.length);
  return {...Object.fromEntries(prefsKeys.map((k,i)=>[k,data[i]])),
    ...Object.fromEntries(MicaButtons.ids.map((k,i)=>[k,cText(guest,guest.keyApp(i),13)])),name:cText(guest,guest.nickname(),25),city:cText(guest,guest.cityName(),33)};
}
function putSettings(guest,o){
  const ptr=guest.getSettings();
  if(!o || typeof o.name!=="string" || !o.name.trim() || typeof o.city!=="string" ||
     /[\x00-\x1f\x7f]/.test(o.name+o.city)||!prefsKeys.every(k=>Number.isSafeInteger(o[k])) ||
     prefsKeys.some(k=>k!=="lat"&&k!=="lon"&&k!=="alarm"&&(o[k]<0||o[k]>255)) ||
     o.alarm<0||o.alarm>=1440||Math.abs(o.lat)>900000||Math.abs(o.lon)>1800000 ||
     ["daily","aod","economy","dnd","weather"].some(k=>o[k]>1))
    throw Error("Revisa el nom i els valors del rellotge.");
  MicaButtons.checked(o);
  MicaButtons.ids.forEach((key,i)=>putText(guest,guest.keyApp(i),13,o[key]));
  putText(guest,guest.nickname(),25,o.name);putText(guest,guest.cityName(),33,o.city);
  const fields=new Int32Array(guest.memory.buffer,ptr,prefsKeys.length);
  prefsKeys.forEach((key,i)=>fields[i]=o[key]);
  if(!guest.applySettings(localTime(o.zone)))throw Error("Desbloqueja la Mica i revisa els valors. El nom admet fins a 24 bytes de text.");
  guest.webAwake();
}
function checkWifi(ssid,password,open=false){
  if(typeof ssid!=="string" || typeof password!=="string" || /[\x00-\x1f\x7f]/.test(ssid+password) ||
     enc.encode(ssid).length>32 || (!ssid&&password))throw Error("Escriu un nom de xarxa de fins a 32 bytes.");
  const n=enc.encode(password).length;
  if(ssid && (!password?!open:n<8||n>64||(n===64&&!/^[a-f0-9]{64}$/i.test(password))))
    throw Error("Revisa la contrasenya de la xarxa. Si no en té, indica que és oberta.");
  return {ssid,password};
}
const pad=v=>String(v).padStart(2,"0");
const markColor=i=>{
  chosenColor=i;
  [...$("colors").children].forEach((b,k)=>b.setAttribute("aria-pressed",k===i));
};
function ranges(){
  $("bright").value=$("brightness").value+" / 8";
  $("volumeText").value=$("volume").value+" %";
}
function loadSettings(){
  const o=settings();
  for(const key of prefsKeys){
    const c=$(key);
    if(!c)continue;
    if(key==="alarm")c.value=pad(Math.floor(o.alarm/60))+":"+pad(o.alarm%60);
    else if(c.type==="checkbox")c.checked=!!o[key];
    else if(c.tagName==="SELECT")c.selectedIndex=o[key];
    else c.value=key==="lat"||key==="lon"?o[key]/10000:o[key];
  }
  const catalog=MicaButtons.catalog(g,(p,n)=>cText(g,p,n));
  MicaButtons.show($,o,catalog.apps,catalog.faces);
  $("ptt").checked=!!(o.speech&2);$("name").value=o.name;$("city").value=o.city;
  $("ssid").value=wifi.ssid;$("wifiKey").value=wifi.password;
  $("openNetwork").checked=!!wifi.ssid&&!wifi.password;
  markColor(o.color);ranges();prefsDirty=false;
}
function applyPreferences(){
  const o=settings();
  for(const key of prefsKeys){
    const c=$(key);
    if(!c)continue;
    if(!c.checkValidity()){c.reportValidity();throw Error("Revisa els camps marcats.")}
    if(key==="alarm"){const [h,m]=c.value.split(":").map(Number);o.alarm=h*60+m}
    else if(c.type==="checkbox")o[key]=+c.checked;
    else if(c.tagName==="SELECT")o[key]=c.selectedIndex;
    else if(key==="lat"||key==="lon"){
      if(!c.value&&$("weather").checked)throw Error("Introdueix les coordenades del municipi.");
      o[key]=Math.round(Number(c.value)*10000);
    }else o[key]=+c.value;
  }
  MicaButtons.read($,o);
  o.name=trimName($("name").value);o.city=trimName($("city").value);
  o.color=chosenColor;o.speech=(o.speech&1)|($("ptt").checked?2:0);
  const network=checkWifi($("ssid").value,$("wifiKey").value,$("openNetwork").checked);
  putSettings(g,o);wifi=network;prefsDirty=false;loadSettings();go(20);touchProfile();
  feedback("settingsInfo","Ajustos aplicats. "+(profileKey?"El perfil es desarà al Mac.":"Desa el perfil per conservar-los."));
}
function setupSettings(){
  ["Menta","Préssec","Cel","Corall","Lavanda"].forEach((name,i)=>{
    const b=uiButton("","",()=>{markColor(i);prefsDirty=true});
    b.title=name;b.setAttribute("aria-label",name);b.style.setProperty("--tone",accents[i]);$("colors").append(b);
  });
  $("preferences").oninput=()=>{prefsDirty=true;ranges();feedback("settingsInfo")};
  $("wifiKey").oninput=()=>{$("openNetwork").checked=false};
  $("ssid").oninput=()=>{$("wifiKey").value="";$("openNetwork").checked=false};
  $("openNetwork").onchange=()=>{if($("openNetwork").checked)$("wifiKey").value=""};
  operation("apply","settingsInfo",applyPreferences);
  $("discard").onclick=()=>{loadSettings();feedback("settingsInfo","S’han recuperat els ajustos del rellotge virtual.")};
  for(const b of all("[data-reply]"))b.onclick=()=>{
    try{
      if(call)throw Error("Acaba la pregunta abans de canviar la sortida.");
      const o=settings();o.speech=(o.speech&2)|Number(b.dataset.reply);
      putSettings(g,o);updateReply(o.speech);touchProfile();
    }catch(e){feedback("voiceReport",e.message,true)}
  };
}
async function petLibrary(op,id,item){
  const shelf=collection.items;
  if(op==="list")return Object.keys(shelf).reverse();
  if(op==="selected")return collection.selected;
  if(!/^[a-f0-9]{8}$/.test(id))throw Error("Mascota incorrecta.");
  if(op==="read")return shelf[id];
  if(op==="select")collection.selected=id;
  else if(op==="put")shelf[id]=item;
  else if(op==="del"){
    delete shelf[id];if(collection.selected===id)collection.selected="";
  }else throw Error("Operació desconeguda.");
  touchProfile();
}
function switchStudio(physical){
  if(studio?.busy||physicalStudio===physical)return;
  if(!confirm("Canvia el destí del Taller? Es tancarà l’editor. Conserva els dissenys abans de canviar."))return;
  openStudio("apps",physical);
}
function openStudio(sub,physical=false){
  if(physical&&!radio?.verified){showTab("ble");return}
  if(physical!==physicalStudio){
    studio?.close();studio=null;physicalStudio=physical;
  }
  $("toVirtual").setAttribute("aria-pressed",!physical);$("toWrist").setAttribute("aria-pressed",physical);
  $("studioTip").classList.toggle("physical",physical);
  $("studioTip").textContent=physical?physicalTip(radio):
    "Confirma els canvis a l’esfera virtual. Desa el perfil per conservar les apps, els dissenys desats i la mascota adoptada.";
  if(studio){
    if(sub)studio.changeTab(sub);
    studio.visible(true);return;
  }
  if(physical){
    const dev=radio;
    studio=makeWorkshop($("studio"),{
      tab:sub||"apps",preview:g,online:true,library:petLibrary,keys:true,firmware:dev.info.version,...bleService(dev),
      busy(){queueMicrotask(micUI)},
      approval(){notify("Comprova el codi i confirma al rellotge físic.",false,10000)},
      changed(){notify("Canvi verificat al rellotge físic.")}
    });
    return;
  }
  studio=makeWorkshop($("studio"),{
    tab:sub||"apps",preview:g,online:true,live:true,library:petLibrary,
    send:source.send,read:source.read,wait:50,
    open(slot){go(11+slot);bringWatch()},
    configureHome(){showTab("home")},
    approval(){g.webAwake();bringWatch()},
    busy(){queueMicrotask(micUI)},
    changedPet(){if(!prefsDirty)loadSettings()},
    changed(op){
      if(op==="-"&&g.webHome()<0&&previousHost){clearEditor();tickets.clear()}
      if(["P","F","S","-"].includes(op))go(20);
      else if(op==="A"||op==="M")go(21);
      touchProfile();updateOverview();
    }
  });
}
const canvas=$("screen"),ctx=canvas.getContext("2d",{alpha:false});
let frame,buffer,prev=0,display=0,clockAt=0,viewKey="",readyWatch=false,seenSettings="",seenRevision=0;
function view(state){
  const voice=g.voiceState(),page=g.shopPage(),tile=g.webHomePage();
  const panel=g.panelPage(),swipes=g.swipes();
  const key=[panel,swipes,g.dial(),g.inventoryRevision(),state&0x6fff_ff03,voice,page,tile,!!g.shopFrame(),g.webHomeTask(),!!call,!!media,!!bridgeState.running,tab].join();
  if(key===viewKey)return;viewKey=key;
  let title="Rellotge",tip="Llisca des de la vora esquerra per tornar enrere.";
  if(state&(1<<19)){title="Apagat";tip="Prem Reinicia per tornar a engegar la Mica."}
  else if(state&4096){title="Bloquejat";tip="Mantén premut PWR durant un segon per desbloquejar-la."}
  else if(state&(1<<30)){title="Alarma";tip="Toca l’esfera per tancar o ajornar l’avís."}
  else if(page===-2){
    title="Revisa el canvi";tip="Comprova el nom i el codi. Confirma o cancel·la el canvi a l’esfera.";
  }else if(state&(1<<29)){
    title="Petició de l’assistent";tip="Revisa la petició a l’esfera i decideix si l’autoritzes.";
  }else if(panel){
    title=["","Dreceres","Dreceres BOOT","Avisos","Avís"][panel];
    tip=panel<3?"Toca una opció. Per tornar a l’esfera, llisca cap amunt des de la vora inferior.":
      "Els avisos del mòbil arriben al rellotge físic amb Mica Pocket. Llisca des de la vora inferior per sortir.";
  }else if(page===8){
    title="Llanterna";tip="Toca la llum per veure els controls. Llisca des de baix per sortir.";
  }else if(tile>=0){
    title="Casa";const action=g.webHomeTask();
    tip=action>=100?"Toca la imatge per ampliar-la. Toca Atura o llisca per tancar la càmera.":
      g.webHomeId()?"Llisca cap a l’esquerra per veure la següent entitat. Tota ordre necessita confirmació.":
      "Toca «Mira» o «Actualitza» i confirma «Usa el Wi-Fi». S’utilitzarà la connexió del Mac.";
  }else if(page>=0)title=source.string(g.shopTitle(),23);
  else if(state&(1<<26)){title="Resposta";tip="Llisca per llegir la resta de la resposta."}
  else if(state&1024){
    title="Assistent";
    tip=!bridgeState.running?"Obre Veu i connecta l’assistent abans de parlar.":
      voice&4?"Tria la sortida. Al navegador el micròfon sempre s’activa per torns.":
      voice&64?"Toca Llegeix per veure tota la resposta.":
      "Mantén premuda la mascota per parlar. Deixa-la anar per enviar la pregunta.";
  }else if(state&2048){title="Gravadora";tip="Les notes de la gravadora requereixen el dispositiu. Per parlar al Mac, obre Veu."}
  else if(g.portalStage()){title="Punt d’accés";tip="El punt d’accés requereix la placa. Pots personalitzar la Mica des d’Ajustos."}
  else if(state&256){
    const face=g.dial();
    title=face<4?["Esfera · Mica","Esfera · Halo","Esfera · Agulles","Esfera · Matriu"][face]:
      "Esfera · "+(MicaButtons.catalog(g,source.string).faces[face-4]||"Mica");
    tip=(swipes===2?"Llisca avall per veure els avisos. ":"Llisca avall per obrir les dreceres. ")+
      (homeConfigured()&&currentHome()?.pin?"Llisca a l’esquerra per obrir Casa.":
        swipes===1?"Llisca amunt per veure els avisos.":"Llisca amunt per obrir les apps.");
  }else if(state&512){title="Aplicacions";tip="Desplaça el menú amunt o avall i toca una aplicació."}
  $("view").textContent=title;$("hint").textContent=tip;
  canvas.dataset.panel=String(panel);canvas.dataset.voice=String(voice);canvas.dataset.page=String(page);
  updateReply(voice);
}
function draw(dt=7){
  if(!readyWatch)return;
  const at=g.render(dt);
  if(!frame||buffer!==g.memory.buffer||at!==frame.data.byteOffset){
    buffer=g.memory.buffer;frame=new ImageData(new Uint8ClampedArray(buffer,at,466*466*4),466,466);
  }
  ctx.putImageData(frame,0,0);
  const state=g.state()>>>0;
  if(display!==state){canvas.dataset.state=String(state);display=state}
  canvas.dataset.frames=String(g.shopFrame());
  canvas.dataset.house=String(g.webHomePage());
  canvas.dataset.step=String(g.webHomeTask());
  view(state);
  voiceTick();homeTick();
}
function renderLoop(now){
  if(!document.hidden&&readyWatch&&now-prev>=23){
    try{
      if(now-clockAt>1000){
        const o=settings();
        if(now-clockAt>3500||Math.floor(now/15000)!==Math.floor(clockAt/15000))g.webSync(localTime(o.zone));
        clockAt=now;
        if(!((g.state()>>>0)&((1<<19)|4096)))g.webAwake();
        const raw=JSON.stringify(o),rev=g.webRevision();
        if(seenSettings!==raw||seenRevision!==rev){
          seenSettings=raw;seenRevision=rev;viewKey="";
          if(!prefsDirty&&tab==="settings")loadSettings();
          touchProfile();updateOverview();
        }
      }
      draw(Math.max(1,Math.min(100,Math.round(now-prev))));prev=now;
    }catch(e){
      readyWatch=false;endCall();cancelMedia();
      feedback("issue","S’ha interromput el rellotge virtual. Prem Reinicia per recuperar la sessió.",true);
    }
  }
  requestAnimationFrame(renderLoop);
}
function go(where){
  if(!readyWatch||usb||g.shopPage()===-2)return;
  if(call&&where!==0)endCall();
  if(media&&where!==11+g.webHome())cancelMedia();
  g.action(where);draw();
}
function installGuest(guest){
  endCall();cancelMedia();studio?.close();studio=null;physicalStudio=false;
  g=guest;source=studioTransport(g);readyWatch=true;
  viewKey="";display=clockAt=prev=0;
  $("build").textContent=$("version").textContent=source.string(g.buildNumber(),24);
  draw();loadSettings();seenSettings=JSON.stringify(settings());seenRevision=g.webRevision();feedback("issue");
}
function setupControls(){
  const el=$;
  all("[data-go]").forEach(b=>b.onclick=()=>{go(+b.dataset.go);bringWatch()});
  /*WATCH_INPUT*/
}
