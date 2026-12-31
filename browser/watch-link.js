// Bind each operation to one verified device. The public JSON never contains
// credentials or a phone profile. The lock is configured only at the wrist.
let snapshotLink=null,linkBusy=false,linkDirty=false,linkSub="",copyPanel=null,linkLost=false;
let stopCopy=false;
const linkWatching=()=>tab==="watchPrefs"||tab==="backup";
const hostFor=()=>tab==="backup"?$("readFromWatch"):$("watchSettingsLinks");
function mayLeaveDevice(next){
  if(linkBusy)return false;
  if(linkWatching()&&linkDirty&&!confirm("Descarta els canvis que encara no has desat a la Mica?"))return false;
  if(linkWatching()&&next!==tab)resetDevice();
  return true;
}
function resetDevice(){
  linkDirty=false;linkLost=false;snapshotLink=null;
  $("grabFiles").checked=false;$("filesHint").hidden=true;
  $("watchOptions").replaceChildren();
  copyPanel?.reset();copyPanel=null;$("webCopy").replaceChildren();
}
function clearDeviceState(dev){
  dev.reply?.(null);
  upgradeView.lost(dev);
  if(!dev.ble)clearCableNotes();
  if(snapshotLink?.peer===dev||dev.port&&snapshotLink?.peer===dev.port){
    resetDevice();linkLost=true;
    if(linkWatching())linkNotice("S’ha perdut la connexió. Torna a llegir el rellotge.",true);
  }
}
function linkNotice(msg,bad=false){
  const area=$("linkNotice");
  area.classList.toggle("danger",bad);area.hidden=!msg;area.textContent=webText(msg);
}
function linkControls(dev){
  for(const id of ["watchSettingsLinks","readFromWatch"]){
    const place=$(id);
    const ble=place.querySelector(".linkBLE"),cable=place.querySelector(".linkUSB");
    if(!ble)continue;
    ble.textContent=webText(dev?.ble?"Llegeix per Bluetooth":"Connecta per Bluetooth");
    ble.disabled=linkBusy||!!usb||!!serialPeer||btBusy()||!hasBluetooth();
    ble.hidden=!!serialPeer;cable.hidden=!!radio?.verified;
    cable.className="linkUSB "+(serialPeer||!hasBluetooth()?"pk-primary":"pk-secondary");
    cable.disabled=linkBusy||!!radio||!navigator.serial||!BOARD_HASH;
    place.querySelector(".cableTip").textContent=dev?webText("Connexió actual")+" · "+modeOf(dev)+" · "+dev.appearance.name:
      webText(hasSerial()?"Connecta el cable a la Mica engegada i desbloquejada.":"Per utilitzar el cable, obre Mica Web a Chrome o Edge en un ordinador.");
  }
}
async function waitPacket(dev,request,timeout){
  connectedBLE(dev);
  if(dev.reply)throw Error("Hi ha una altra lectura en curs.");
  let resolve,timer;
  const pending=new Promise(done=>resolve=done);
  dev.reply=reply=>{
    if(!reply){resolve(null);return}
    const matches=request[0]===37?reply.length>=20&&request.subarray(0,6).every((v,i)=>reply[i]===v):MicaWire.match(reply,request);
    if(matches)resolve(reply.slice());
  };
  try{
    await writeGATT(dev,request);
    timer=setTimeout(()=>resolve(null),timeout);
    const result=await pending;connectedBLE(dev);return result;
  }finally{clearTimeout(timer);dev.reply=null}
}
async function wiredPacket(dev,request,timeout){
  let frame;
  await serialCommand(dev,MicaWire.serial(request).slice(0,-1),line=>{
    if(!line.startsWith("MICA BK "))return false;
    const candidate=Uint8Array.from(atob(line.slice(8)),c=>c.charCodeAt(0));
    if(!MicaWire.match(candidate,request))return false;
    frame=candidate;return true;
  },timeout);
  return frame;
}
async function withLink(cable,peer,task,progress=linkNotice,upgrade=false){
  if(linkBusy||usb||btBusy()||studio?.busy||profileBusy||houseBusy||voiceBusy||call||notes.busy()||media)
    throw Error("Acaba les connexions o operacions en curs.");
  if(cable){
    safeToReplace(true);
    if(!BOARD_HASH||!navigator.serial)throw Error("El navegador no admet la connexió USB.");
  }else if(!radio?.verified||radio.upgradeOnly&&!upgrade||peer&&radio!==peer)throw Error("Torna a llegir la Mica per Bluetooth.");
  const dev=cable?beginUSB():radio;
  linkBusy=true;dev.working=true;stopCopy=false;
  $("grabFiles").disabled=true;$("stopCopy").hidden=tab!=="backup";
  const wire=MicaWire.session(cable,cable?(request,timeout)=>wiredPacket(dev,request,timeout):
    (request,timeout)=>waitPacket(dev,request,timeout),progress,()=>stopCopy||!!dev.stop||upgradeView.cancelled(dev));
  try{
    if(cable){
      micUI();linkControls(serialPeer);progress(serialPeer?"Comprovant la Mica…":"Tria la Mica i deixa-la a l’esfera.");
      if(!dev.port)await usbSession(dev);
      if(peer&&dev.port!==peer)throw Error("El port ha canviat. Torna a llegir el rellotge abans de restaurar.");
      await boardStatus(dev,true,upgrade);
    }else{
      controlsBLE();linkControls(dev);connectedBLE(dev);
    }
    const result=await task(wire,dev);
    if(!cable)connectedBLE(dev);
    else if(dev.closed||usb!==dev)throw cancelled();
    return result;
  }finally{
    await wire.close();
    if(cable&&usb===dev)await closeUSB(dev);
    else if(!cable&&radio===dev){dev.working=false;controlsBLE();nextIdle(dev)}
    $("grabFiles").disabled=false;$("stopCopy").hidden=true;
    linkBusy=false;refreshManager();
  }
}
async function readWatch(cable){
  if(linkBusy||linkDirty&&!confirm("Descarta els canvis pendents i torna a llegir la Mica?"))return;
  const files=tab==="backup"&&$("grabFiles").checked;
  try{
    if(!cable&&!radio?.verified){
      linkNotice("Tria la Mica i comprova el PIN al rellotge.");
      await connectBLE();
      if(!radio?.verified||!linkWatching())throw Error("Sense connexió. No s’ha llegit cap ajust.");
    }
    const received=await withLink(cable,null,async(wire,dev)=>{
      const {state,entries}=await wire.collect(files);
      const settings=MicaSettingsCopy.fields(state);
      const shortcuts=tab==="watchPrefs"&&(!linkSub||linkSub==="buttons")&&MicaButtons.keys.every(key=>key in settings);
      const apps=shortcuts?(await dev.client.request("?","3")).items:null;
      return {cable,peer:cable?dev.port:dev,state:settings,apps,entries:files?entries:null};
    });
    resetDevice();snapshotLink=received;
    if(cable&&serialPeer&&received.state.name){serialPeer.appearance.name=received.state.name;refreshManager()}
    if(tab==="backup")showCopy(received);else physicalOptions(received);
    linkNotice(webText("Ajustos llegits")+" · "+received.state.name+" · "+(cable?"USB":"Bluetooth"));
    (tab==="backup"?$("webCopy"):$("watchOptions")).scrollIntoView({block:"start"});
  }catch(e){linkNotice(!cable?describeBLE(e):e.name==="NotFoundError"?"No s’ha triat la Mica.":e.message,true)}
}
async function applyTo(snapshot,selected,entries){
  if(!snapshot||snapshot!==snapshotLink)throw Error("Torna a llegir la Mica abans d’aplicar els canvis.");
  const clean=Object.keys(selected).length?MicaSettingsCopy.fields(selected):{};
  const {cable,peer}=snapshot;
  await withLink(cable,peer,async(wire,dev)=>{
    await wire.restore(clean,entries);
    if(!cable&&["face","pixel","color","lang","name"].some(k=>k in clean))await queryAppearance(dev);
  });
  Object.assign(snapshot.state,clean);
  if(cable&&serialPeer&&clean.name){serialPeer.appearance.name=clean.name;refreshManager()}
  if(entries?.size)snapshot.entries=null;
  linkNotice("La Mica ha confirmat la restauració.");
}
function showCopy(snapshot){
  copyPanel?.reset();$("webCopy").replaceChildren();
  copyPanel=MicaSettingsCopy.panel($("webCopy"),{
    translate:webText,
    title:snapshot?webText("Mica física")+" · "+snapshot.state.name:webText("Rellotge virtual"),
    archive:snapshot&&MicaArchive,entries:snapshot?.entries,
    state:()=>snapshot?snapshot.state:settings(),
    description:snapshot?"Desa els ajustos llegits del canell o tria quins vols restaurar-hi.":
      "Només el perfil virtual. Per desar o restaurar els ajustos del canell, primer llegeix la Mica a dalt.",
    confirm:snapshot?"Vols restaurar aquests ajustos al rellotge físic? Hauràs de confirmar el codi al canell.":
      "Vols canviar els ajustos seleccionats al rellotge virtual?",
    action:snapshot?"Restaura a la Mica":"Restaura al perfil virtual",
    success:snapshot?"Ajustos restaurats al rellotge.":"Ajustos aplicats al rellotge virtual.",
    async restore(selected,entries){
      if(snapshot){
        $("backupDevice").scrollIntoView({block:"start"});
        await applyTo(snapshot,selected,entries);return;
      }
      if(snapshotLink||linkLost||linkBusy||tab!=="backup")throw Error("El destí ha canviat.");
      requireApplied();
      const old=settings();
      try{putSettings(g,{...old,...selected})}
      catch(e){putSettings(g,old);throw e}
      loadSettings();go(20);touchProfile();updateOverview();
    }
  });
}
function manageTransfers(next,sub){
  if(!linkWatching()){
    resetDevice();return;
  }
  linkSub=sub||"";
  hostFor().after($("linkNotice"));linkNotice("");
  if(tab==="backup"){
    if(!snapshotLink&&!copyPanel&&!linkLost&&!activeWatch())showCopy(null);
    if(snapshotLink)showCopy(snapshotLink);
  }else{
    $("physicalTitle").textContent=webText(MicaDesk.sectionName[sub]||"Ajustos del rellotge");
    if(snapshotLink)physicalOptions(snapshotLink);
  }
}
async function watchLog(dev){
  const report={events:[]};let stream=0,after=0;
  for(let page=0;page<20;page++){
    const request=new Uint8Array(14);
    request[0]=37;request[1]=1;MicaWire.put(request,2,MicaWire.nonce());
    MicaWire.put(request,6,stream);MicaWire.put(request,10,after);
    let response;
    for(let i=0;i<3&&!response;i++)response=await waitPacket(dev,request,3500);
    if(!response)throw Error("No s’ha rebut el registre. Comprova la versió i l’enllaç.");
    if(!(response[18]&1)){
      if(!page)return null;
      throw Error("S’ha aturat el diagnòstic al rellotge.");
    }
    const parsed=MicaReport.parse(response);
    if(!page){
      stream=MicaWire.get(response,6);
      report.first=parsed.first;report.status=parsed.status;report.uptime=parsed.uptime;
    }else if(parsed.first!==after||MicaWire.get(response,6)!==stream)throw Error("Ha canviat el registre. Torna’l a llegir.");
    report.events.push(...parsed.events);
    after=parsed.first+parsed.events.length;
    if(!(response[18]&2)||report.events.length>=192){report.events=report.events.slice(0,192);return report}
  }
  throw Error("El registre ha canviat durant la lectura.");
}
async function downloadLog(cable){
  try{
    if(cable){
      const state=await withLink(true,serialPeer?.port,async(wire,dev)=>{
        const info=dev.info;
        return {version:info.version,battery:info.battery,usb:info.usb==="1",clockOK:info.clock==="1",
          storageOK:info.nvs==="1",flashBytes:+info.flash,psramBytes:+info.ram,paired:info.ai==="1"};
      },s=>feedback("webReport",s));
      MicaSettingsCopy.download(MicaReport.report("usb",state,null),"Mica-estat.json");
      feedback("webReport","Estat USB desat. Per incloure els esdeveniments del rellotge, utilitza Bluetooth o el panell Wi-Fi.");
      return;
    }
    if(!radio?.verified){
      feedback("webReport","Tria la Mica i comprova el PIN al rellotge.");
      await connectBLE();
      if(!radio?.verified||tab!=="diagnosis")throw Error("No s’ha pogut connectar a la Mica.");
    }
    const dev=radio;
    const report=await withLink(false,dev,()=>watchLog(dev));
    const state={version:dev.info.version,battery:dev.info.battery,paired:dev.info.ai==="1",clockOK:dev.info.clock==="1"};
    MicaSettingsCopy.download(MicaReport.report("bluetooth",state,report),"Mica-estat.json");
    feedback("webReport",report?"Informe preparat · "+report.events.length+" esdeveniments.":"Informe d’estat. Activa Diagnòstic a la Mica per incloure els últims esdeveniments.");
  }catch(e){feedback("webReport",cable?cableError(e):describeBLE(e),true)}
}
function setupTransfers(){
  const {el,button}=MicaDesk;
  $("grabFiles").onchange=()=>{$("filesHint").hidden=!$("grabFiles").checked};
  $("stopCopy").onclick=()=>{stopCopy=true;linkNotice("Aturant la transferència…")};
  for(const name of ["watchSettingsLinks","readFromWatch"]){
    $(name).append(button("Llegeix per Bluetooth",()=>readWatch(false),"pk-primary linkBLE"),
      button("Llegeix per USB",()=>readWatch(true),"pk-secondary linkUSB"),el("p","pk-hint cableTip"));
  }
  const msg=el("p","pk-hint");
  msg.hidden=true;msg.id="linkNotice";msg.setAttribute("role","status");$("watchSettingsLinks").after(msg);
  $("webLogs").onclick=()=>downloadLog(!!serialPeer);
  $("webLogsCable").onclick=()=>downloadLog(true);
}
// Read and write only the values the user changed. Device-dependent app
// identifiers are never remapped onto a different installed slot.
function physicalOptions(snapshot){
  const {el,button}=MicaDesk,{labels,titles,limits,refs}=MicaSettingsCopy;
  const box=$("watchOptions"),state=snapshot.state;
  const groups={appearance:["name","lang","face","pixel","color"],display:["brightness","volume","idle","dark","aod","raise","cover","economy","dnd","lightTone","lightLevel"],
    wifi:["order"],buttons:["shortcut","triple","hold","swipes"],alarm:["zone","daily","alarm","alarmSound"],
    weather:["weather","city","lat","lon"],voice:["speech"]};
  const form=el("form","watch-settings"),inputs=new Map(),save=button(webText("Desa a la Mica"),null);
  const target=el("div","pk-card");
  target.append(el("h3","",state.name),el("p","pk-hint",webText("Rellotge físic")+" · "+(snapshot.cable?"USB":"Bluetooth")));
  form.append(target);
  const collect=()=>{
    const fields={};
    for(const [k,control] of inputs){
      let next=control.value;
      if(refs[k]&&next.startsWith("app.")){
        const id=next.slice(4);
        if(state[k]!==16||state[refs[k]]!==id){fields[k]=16;fields[refs[k]]=id}
        continue;
      }
      if(control.type==="checkbox")next=Number(control.checked);
      else if(k==="alarm")next=control.valueAsNumber/60000;
      else if(k==="lat"||k==="lon")next=Math.round(control.valueAsNumber*10000);
      else if(!["name","city"].includes(k))next=Number(next);
      else next=next.trim();
      if(state[k]===next)continue;
      fields[k]=next;
      if(refs[k])fields[refs[k]]=next===16?state[refs[k]]:"";
    }
    return fields;
  };
  const changed=()=>{linkDirty=Object.keys(collect()).length>0;save.disabled=!linkDirty};
  for(const [group,keys] of Object.entries(groups)){
    if(linkSub&&group!==linkSub)continue;
    const card=el("fieldset","pk-card");
    card.append(el("h3","",webText(MicaDesk.sectionName[group])));
    for(const key of keys){
      if(!Object.hasOwn(state,key))continue;
      const title=el("label","",webText(labels[key])),v=state[key];
      let choices=titles[key];
      if(refs[key])choices=[...MicaButtons.names,...v===16?[state[refs[key]]]:[]];
      if(key==="face")choices=MicaButtons.clockNames.map((name,i)=>name||(i===v?"Personalitzada "+(v-3):null));
      if(key==="lightLevel")choices=[null,"Baixa","Mitjana","Alta"];
      const field=el(choices?"select":"input");
      if(choices){
        choices.forEach((s,i)=>{if(s)field.add(new Option(refs[key]&&i===16?s:webText(s),String(i)))});
        field.value=String(v);
      }else if(key==="city"||key==="name"){
        field.type="text";field.value=v;field.required=key==="name";field.maxLength=key==="city"?32:24;
      }else if(key==="alarm"){
        field.type="time";field.value=MicaSettingsCopy.value(key,state);field.required=true;
      }else if(key==="lon"||key==="lat"){
        field.type="number";field.step="0.0001";field.required=true;field.min=-limits[key]/10000;field.max=limits[key]/10000;
        field.value=String(v/10000);
      }else if(limits[key]){
        const number=el("output");
        field.type="range";field.min=0;field.max=limits[key];field.value=String(v);
        field.oninput=()=>{number.value=MicaSettingsCopy.value(key,{[key]:Number(field.value)})};
        field.oninput();title.append(number);
      }else{
        field.type="checkbox";field.checked=!!v;title.classList.add("check");
      }
      field.name=key;inputs.set(key,field);
      if(field.type==="checkbox")title.prepend(field);else title.append(field);
      card.append(title);
    }
    if(group==="wifi")card.append(button(webText("Gestiona les xarxes"),()=>activeWatch()?showTab("studio","wifi",true):showTab("transfer"),"pk-secondary"));
    if(group==="buttons"&&snapshot.apps)MicaButtons.show(k=>refs[k]?inputs.get(k):null,state,snapshot.apps);
    if(group==="display")card.append(el("p","pk-hint",webText("Amb la pantalla ambient desactivada, l’esfera queda negra durant el repòs.")));
    form.append(card);
  }
  save.type="submit";save.id="savePhysical";form.autocomplete="off";
  form.oninput=changed;form.onchange=changed;
  const notice=el("p","pk-hint");notice.setAttribute("role","status");
  form.append(notice,save,button(webText("Desfés els canvis"),()=>physicalOptions(snapshot),"pk-secondary"));
  form.onsubmit=async event=>{
    event.preventDefault();
    if(linkBusy||!linkDirty)return;
    const change=collect(),summary=Object.keys(change).map(k=>labels[k]).filter(Boolean).map(webText).join(", ");
    if(!confirm(webText("Desa aquests canvis a la Mica física?")+"\n"+summary))return;
    form.inert=true;notice.textContent="";
    try{
      const data=MicaSettingsCopy.fields(change);
      $("linkNotice").scrollIntoView({block:"center"});
      await applyTo(snapshot,data);
      if(snapshotLink===snapshot){physicalOptions(snapshot);linkNotice(webText("Ajustos confirmats al rellotge")+" · "+summary)}
    }catch(e){notice.textContent=e.message;linkNotice(e.message,true)}
    finally{form.inert=false}
  };
  changed();box.replaceChildren(form);
}
