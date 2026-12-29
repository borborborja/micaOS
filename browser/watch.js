// The watch and USB installer share these settings. Only the SSID and its
// key live outside the simulated radio, so the watch cannot change Mac Wi-Fi.
const zones=["Europe/Madrid","UTC","Europe/London","America/New_York","America/Los_Angeles","Asia/Tokyo","Australia/Sydney","America/Chicago"].map(timeZone=>
  new Intl.DateTimeFormat("en-GB",{timeZone,year:"numeric",month:"2-digit",day:"2-digit",hour:"2-digit",minute:"2-digit",second:"2-digit",hourCycle:"h23"}));
const localTime=zone=>{
  if(!zones[zone])throw Error("La zona horària és incorrecta.");
  const d=Object.fromEntries(zones[zone].formatToParts(new Date()).map(x=>[x.type,+x.value]));
  return Date.UTC(d.year,d.month-1,d.day,d.hour,d.minute,d.second)/1000;
};
let wifi={ssid:"",password:""},collection={items:{},selected:""},prefsDirty=false,chosenColor=0,loadedFace=0;
const taskBridge=direct?{}:{
  taskSources:async()=>agenda.subscriptions().filter(s=>s.kind==="dav").map(({id,url,name,login})=>({id,url,name,login})),
  taskRequest(req,signal){
    if(req.saved){
      const s=agenda.subscriptions().find(x=>x.kind==="dav"&&x.id===req.saved&&x.url===req.url&&x.login===req.login);
      if(!s)throw Error("La subscripció ha canviat. Torna-la a triar.");
      req={...req,login:s.login,password:s.password};
    }
    return api("/web/tasks",req,{signal});
  }
};
function wifiFields(row){
  $("ssid").value=row?.ssid||"";$("wifiKey").value=row?.password||"";
  $("openNetwork").checked=!!row&&!row.secured;
  $("wifiEditTitle").textContent=row?"Edita la xarxa":"Nova xarxa";
  $("keepWifi").textContent=row?"Actualitza la llista":"Afegeix a la llista";
}
function collectNetwork(){
  if(!$("ssid").value&&!$("wifiKey").value)return;
  const row=MicaWireless.make($("ssid").value,$("wifiKey").value,$("openNetwork").checked);
  const old=wifiList.state.rows.find(x=>x.ssid===row.ssid);
  if(!old||old.password!==row.password)wifiList.upsert(row);
}
const wifiList=MicaWireless.list($("wifiList"),{
  profile:true,
  before(){try{collectNetwork();return true}catch(e){feedback("wifiNote",e.message,true);return false}},
  add(){wifiFields();$("ssid").focus()},
  edit(row){wifiFields(row);$("wifiKey").focus()},
  removed(row){if(row.ssid===$("ssid").value)wifiFields()},
  changed(){
    prefsDirty=true;
    feedback("wifiNote","Aplica els ajustos per conservar la llista al perfil.");
  }
});
const pad=v=>String(v).padStart(2,"0");
const markColor=i=>{
  chosenColor=i;
  [...$("colors").children].forEach((b,k)=>b.setAttribute("aria-pressed",k===i));
};
function ranges(){
  $("bright").value=$("brightness").value+" / 8";
  $("volumeText").value=$("volume").value+" %";
  $("lampValue").value=$("lightLevel").value+" / 3";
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
  const rows=MicaWireless.profile(wifi);
  wifiList.restore({enabled:true,last:0,status:0,rows});
  wifiFields(rows[0]);feedback("wifiNote");
  markColor(o.color);ranges();prefsDirty=false;loadedFace=o.face;
}
function applyPreferences(){
  const o=settings();
  for(const key of prefsKeys){
    const c=$(key);
    if(!c)continue;
    // A home edit can change the active face while a different preference
    // is still being edited. Don't put back the stale dropdown selection.
    if(key==="face" && c.selectedIndex===loadedFace)continue;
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
  collectNetwork();
  const network=MicaWireless.credentials(wifiList.state.rows);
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
  operation("keepWifi","wifiNote",()=>{
    if(!$("ssid").value)throw Error("Falta el nom de la xarxa.");
    collectNetwork();wifiFields();$("ssid").focus();
    feedback("wifiNote","Xarxa preparada. Prem «Aplica al rellotge virtual» per conservar la llista al perfil.");
  });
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
  openStudio(studio?.tab==="arrange"?"arrange":"apps",physical);
}
function openStudio(sub,physical=false){
  if(physical&&!radio?.verified){showTab("ble");return}
  if(physical!==physicalStudio){
    studio?.close();studio=null;physicalStudio=physical;
  }
  $("toVirtual").setAttribute("aria-pressed",!physical);$("toWrist").setAttribute("aria-pressed",physical);
  $("studioTip").classList.toggle("physical",physical);
  $("studioTip").textContent=physical?physicalTip(radio):
    "Desa el perfil per conservar l’inici, les apps, els dissenys i la mascota.";
  if(studio){
    if(sub)studio.changeTab(sub);
    studio.visible(true);return;
  }
  if(physical){
    const dev=radio;
    const homeDraft=wristDraft?.peer===dev.device.id?wristDraft?.draft:null;
    wristDraft=null;
    studio=makeWorkshop($("studio"),{...taskBridge,
      homeDraft,backup:true,
      tab:sub||"apps",preview:g,dock:MicaStage.attach,online:true,library:petLibrary,keys:true,firmware:dev.info.version,...bleService(dev),
      networkChanged(state){if(radio===dev){dev.info.wifi=String(+(state.enabled&&state.rows.length>0));displayBLE(dev)}},
      layout(state){if(radio===dev){dev.appearance.face=Number(state.face);displayBLE(dev)}},
      busy(){queueMicrotask(micUI)},
      approval(){notify("Comprova el codi i confirma al rellotge físic.",false,10000)},
      changed(){notify("Canvi verificat al rellotge físic.")}
    });
    return;
  }
  studio=makeWorkshop($("studio"),{...taskBridge,
    tab:sub||"apps",preview:g,dock:MicaStage.attach,online:true,live:true,library:petLibrary,
    send:source.send,read:source.read,wait:50,
    open(slot){go(11+slot);bringWatch()},
    configureHome(){showTab("home")},
    approval(){g.webAwake();bringWatch()},
    busy(){queueMicrotask(micUI)},
    changedPet(){if(!prefsDirty)loadSettings()},
    changed(op){
      if(op==="-"&&g.webHome()<0&&previousHost){clearEditor();tickets.clear()}
      if(["P","F","S","-","L"].includes(op))go(20);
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
  const home=MicaStage.home(g,state);
  const key=[home.key,g.wifiPage(),g.wifiVersion(),g.calendarView(),g.calendarDay(),g.calendarSize(),g.dayPage(),g.dayCount(),g.noteState(),g.noteCount(),g.noteIndex(),panel,swipes,g.dial(),g.inventoryRevision(),state&0x6fff_ff03,voice,page,tile,!!g.shopFrame(),g.webHomeTask(),!!call,!!media,!!bridgeState.running,tab].join();
  if(key===viewKey)return;viewKey=key;
  let title="Rellotge",tip="Llisca des de la vora esquerra per tornar enrere.";
  if(state&(1<<19)){title="Apagat";tip="Prem Reinicia per tornar a engegar la Mica."}
  else if(state&4096){title="Bloquejat";tip="Mantén premut PWR durant un segon per desbloquejar-la."}
  else if(state&(1<<30)){title="Alarma";tip="Toca l’esfera per tancar o ajornar l’avís."}
  else if(page===-2){
    title="Revisa el canvi";tip="Comprova el nom i el codi. Confirma o cancel·la el canvi a l’esfera.";
  }else if(state&(1<<29)){
    title="Petició de l’assistent";tip="Revisa la petició a l’esfera i decideix si l’autoritzes.";
  }else if(home.mode || home.widget){
    title=home.label;tip=home.tip;
  }else if(panel){
    title=["","Dreceres","Dreceres BOOT","Notificacions","Notificació","Esborra les notificacions"][panel]||"Notificacions";
    tip=panel<3?"Toca una opció. Per tornar a l’esfera, llisca cap amunt des de la vora inferior.":
      "Les notificacions del mòbil arriben al rellotge físic amb Mica Pocket. Llisca des de la vora inferior per sortir.";
  }else if(page===8){
    title="Llanterna";tip="Toca la llum per veure els controls. Llisca des de baix per sortir.";
  }else if(tile>=0){
    title="Casa";const action=g.webHomeTask();
    tip=action>=100?"Toca la imatge per ampliar-la. Toca Atura o llisca per tancar la càmera.":
      g.webHomeId()?"Llisca cap a l’esquerra per veure la següent entitat. Tota ordre necessita confirmació.":
      "Toca «Mira» o «Actualitza» i confirma «Usa el Wi-Fi». S’utilitzarà la connexió del Mac.";
  }else if(page>=0)title=source.string(g.shopTitle(),23);
  else if(state&(1<<26)){title="Resposta";tip="Llisca per canviar de pàgina o toca «Torna» per sortir."}
  else if(state&1024){
    title="Assistent";
    tip=!bridgeState.running?"Obre Veu i connecta l’assistent abans de parlar.":
      voice&4?"Tria la sortida. Al navegador el micròfon sempre s’activa per torns.":
      voice&64?"Toca Llegeix per veure tota la resposta.":
      "Mantén premuda la mascota per parlar. Deixa-la anar per enviar la pregunta.";
  }else if(g.wifiPage()){
    title="Wi-Fi · Simulació";tip="Xarxes de mostra. Les connexions reals del simulador passen pel Mac.";
  }else if(g.calendarView()>=0){
    title="Calendari · "+["Mes","Setmana","Dia","Llista","Cita"][g.calendarView()];
    tip="Toca un dia o una cita. Llisca de costat per canviar de període i toca la data de dalt per tornar a avui.";
  }else if(g.dayPage()>=0){
    const day=g.dayPage();
    title=day===0?"Avui":day<=g.dayCount()?"Agenda":"Notificació";
    tip=day===0?"Toca la targeta o llisca per les cites i les notificacions. Des d’Inici pots editar l’agenda.":
      day<=g.dayCount()?"Toca Nota de reunió per preparar la gravadora. Tu decideixes quan començar.":
      "Treu elimina només aquest avís de la Mica.";
  }else if(state&2048){
    const mode=g.noteState();
    title=["Notes · Mac","Confirma al Mac","Gravant","En pausa","Reproduint"][mode];
    tip=mode===1?"Toca Activa el micro per gravar en aquesta pestanya. Demana permís abans de gravar altres persones.":
      mode===2?"Toca + per afegir una marca. Si surts de Notes, la gravació s’atura i es queda aquí.":
      mode===3?"Reprèn quan vulguis. Al cap de 15 minuts de pausa es desa la nota a la pestanya.":
      mode===4?"Toca −15 s o +15 s per moure’t per la nota.":
      g.webNoteRoom()<24000?"Has omplert les notes. Baixa-les i elimina’n alguna al rellotge.":
      g.noteCount()?"Baixa les notes abans de tancar. Canvia de nota amb les fletxes de l’esfera.":
      "Àudio local i temporal. Demana permís abans de gravar. Baixa les notes abans de tancar.";
  }
  else if(g.portalStage()){title="Punt d’accés";tip="El punt d’accés requereix la placa. Pots personalitzar la Mica des d’Ajustos."}
  else if(state&256){
    const face=g.dial();
    title="Esfera · "+(MicaButtons.clockNames[face]||MicaButtons.catalog(g,source.string).faces[face-4]||"Mica");
    tip="Mantén premuda l’esfera per editar l’inici. "+
      (swipes===2?"Llisca avall per veure les notificacions.":"Llisca avall per obrir les dreceres.");
  }else if(state&512){title="Aplicacions";tip="Desplaça el menú amunt o avall i toca una aplicació."}
  $("view").textContent=title;$("hint").textContent=tip;
  canvas.dataset.calendar=String(g.calendarView());canvas.dataset.date=String(g.calendarDay());
  canvas.dataset.calendarSize=String(g.calendarSize());
  canvas.dataset.wifi=String(g.wifiPage());canvas.dataset.wifiVersion=String(g.wifiVersion());canvas.dataset.wifiCount=String(g.wifiCount());
  canvas.dataset.today=String(g.dayPage());
  canvas.dataset.panel=String(panel);canvas.dataset.voice=String(voice);canvas.dataset.page=String(page);
  updateReply(voice);
}
function draw(dt=7){
  if(!readyWatch)return;
  const wasEditing=!!(g.homeState()&255);
  const at=g.render(dt);
  if(wasEditing && !(g.homeState()&255))observeSettings(settings());
  if(!frame||buffer!==g.memory.buffer||at!==frame.data.byteOffset){
    buffer=g.memory.buffer;frame=new ImageData(new Uint8ClampedArray(buffer,at,466*466*4),466,466);
  }
  ctx.putImageData(frame,0,0);
  const state=g.state()>>>0;
  MicaStage.overview(g,state);
  notes.tick(state);agenda.tick(state);
  MicaStage.reserve(notes.busy()||!!call||!!media||!!usb||!!(state&((1<<12)|(1<<18)|(1<<29)|(1<<30)))||g.shopPage()===-2);
  if(display!==state){canvas.dataset.state=String(state);display=state}
  canvas.dataset.frames=String(g.shopFrame());
  canvas.dataset.house=String(g.webHomePage());
  canvas.dataset.step=String(g.webHomeTask());
  view(state);
  voiceTick();homeTick();
}
function observeSettings(o){
  const raw=JSON.stringify(o),rev=g.webRevision();
  if(seenSettings===raw&&seenRevision===rev)return;
  seenSettings=raw;seenRevision=rev;viewKey="";
  if(!prefsDirty&&tab==="settings")loadSettings();
  touchProfile();updateOverview();
}
function renderLoop(now){
  if(!document.hidden&&readyWatch&&now-prev>=23){
    try{
      if(now-clockAt>1000){
        const o=settings();
        if(now-clockAt>3500||Math.floor(now/15000)!==Math.floor(clockAt/15000))g.webSync(localTime(o.zone));
        clockAt=now;
        if(!((g.state()>>>0)&((1<<19)|4096)))g.webAwake();
        observeSettings(o);
      }
      draw(Math.max(1,Math.min(100,Math.round(now-prev))));prev=now;
    }catch(e){
      readyWatch=false;notes.stop();endCall();cancelMedia();
      feedback("issue","S’ha interromput el rellotge virtual. Prem Reinicia per recuperar la sessió.",true);
    }
  }
  requestAnimationFrame(renderLoop);
}
function go(where){
  if(!readyWatch||usb||g.shopPage()===-2)return;
  if(where===1&&g.state()&2048)return;
  if(notes.busy()&&where!==1)notes.stop();
  if(call&&where!==0)endCall();
  if(media&&where!==11+g.webHome())cancelMedia();
  MicaStage.live();g.action(where);draw();
}
function installGuest(guest,keepSession=false){
  if(keepSession)notes.carry(guest);
  else{notes.clear();agenda.clear()}
  endCall();cancelMedia();resetKeyboard();studio?.close();studio=null;physicalStudio=false;wristDraft=null;
  homeDestination();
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
