// Same authenticated service as Mica Pocket. All GATT writes are ordered,
// acknowledged and bounded by the 172-byte Studio transport. A disconnected
// write is never replayed on a new device or redirected to the WASM watch.
const gattID=last=>"818fc000-7191-4918-b703-491a2a69010"+last;
let radio=null,physicalStudio=false,wristDraft=null;
const btBusy=()=>!!radio&&(radio.working||!!radio.plan);
const missingBLE="Utilitza un navegador amb Web Bluetooth, activa el Bluetooth i dona-li permís al sistema.";
const physicalTip=dev=>"Rellotge físic · "+dev.appearance.name+" · "+modeOf(dev)+". Confirma els canvis al canell.";
function connectedBLE(dev){
  if(dev!==radio||!dev.device?.gatt.connected)throw Error("La Mica s’ha desconnectat.");
}
async function timedBLE(dev,operation,ms=12000){
  let timer;
  try{
    const result=await Promise.race([operation,new Promise((_,fail)=>{
      timer=setTimeout(()=>{fail(Error("S’ha acabat el temps d’espera del Bluetooth."));disconnectBLE(dev)},ms);
    })]);
    connectedBLE(dev);
    return result;
  }finally{clearTimeout(timer)}
}
function describeBLE(error){
  if(error.name==="NotFoundError")return "No s’ha triat la Mica. Comprova que tingui el Bluetooth actiu i que Pocket estigui desconnectat.";
  if(error.name==="SecurityError"||error.name==="NotAllowedError")return missingBLE;
  if(error.name==="AbortError")return "S’ha cancel·lat l’operació.";
  if(error.name==="NetworkError"||error.name==="InvalidStateError"||error.name==="NotSupportedError")
    return "No hi ha resposta de la Mica. Desbloqueja-la, revisa l’aparellament i la versió de micaOS.";
  return error.message||"Revisa el Bluetooth del dispositiu i del rellotge.";
}
function nextIdle(dev){
  clearTimeout(dev.idle);
  if(dev.keep)return;
  dev.idle=setTimeout(()=>{
    if(radio!==dev)return;
    if(dev.working||dev.plan||physicalStudio&&studio?.busy){nextIdle(dev);return}
    disconnectBLE(dev,"Bluetooth desconnectat després de 10 minuts d’inactivitat.");
  },600000);
}
async function writeGATT(dev,bytes,pairing=false){
  connectedBLE(dev);
  if(dev.upgradeOnly&&(bytes[0]!==126||!"VU?DFX".includes(String.fromCharCode(bytes[1]))))
    throw Error("Aquesta connexió només permet actualitzar el firmware.");
  if(!bytes.length||bytes.length>172||dev.writing)throw Error("El canal Bluetooth està ocupat o el paquet és massa llarg.");
  if(!dev.verified&&!pairing&&(!dev.checking||bytes[0]!==64||bytes[1]!==73))throw Error("Cal comprovar la Mica abans d’enviar dades.");
  dev.writing=true;nextIdle(dev);
  try{
    await timedBLE(dev,dev.writer.writeValueWithResponse(bytes),pairing?65000:12000);
  }finally{dev.writing=false}
}
function nameRecord(next){
  return "H"+next.pixel+next.color+next.face+next.lang+":"+next.name;
}
function receivedBLE(dev,event){
  if(dev!==radio)return;
  const data=event.target.value;
  if(!data||data.byteLength>174||data.byteLength<1)return;
  const tag=data.getUint8(0);
  if(tag===126||tag===37){
    if(dev.verified&&dev.reply)dev.reply(new Uint8Array(data.buffer,data.byteOffset,data.byteLength));
    return;
  }
  if(tag===67 && data.byteLength===4 && data.getUint8(1)===58 && data.getUint16(2)===0x3936){
    dev.calendar=true;return;
  }
  if(tag!==64&&tag!==72){
    if(dev.verified){
      const bytes=new Uint8Array(data.buffer,data.byteOffset,data.byteLength);
      if(!watchFiles.receive(dev,tag,bytes))wristPacket(dev,tag,bytes);
    }
    return;
  }
  if(data.byteLength>143||data.byteLength<2)return;
  let line;try{line=text.decode(data)}catch{return}
  if(tag===64){
    if(dev.inbox.length<28&&/^@[0-9a-f]{8}/.test(line))dev.inbox.push(line);
    return;
  }
  if(!/^H[01][0-4][0-9][0-3]:/.test(line)||!label(line.slice(6),24))return;
  dev.appearance={pixel:+line[1],color:+line[2],face:+line[3],lang:+line[4],name:line.slice(6)};
  dev.seen++;
  if(dev.verified)displayBLE(dev);
}
async function queryAppearance(dev,update=null){
  const first=dev.seen;
  await writeGATT(dev,enc.encode(update?nameRecord(update):"H?"),!dev.verified);
  const until=Date.now()+6500;
  while(first===dev.seen){
    connectedBLE(dev);
    if(Date.now()>until)throw Error("No s’ha rebut l’aparença. Desbloqueja la Mica i revisa el PIN.");
    await delay(45);
  }
  return dev.appearance;
}
async function verifyAppearance(dev,desired){
  if(nameRecord(await queryAppearance(dev))!==nameRecord(desired))
    throw Error("El nom o l’esfera no coincideixen amb els que s’han enviat.");
}
async function sendClock(dev){
  if(dev.stop)throw cancelled();
  await writeGATT(dev,enc.encode("T"+Math.floor(Date.now()/1000)));
}
function displayBLE(dev){
  refreshManager();
  $("bleName").textContent=dev.appearance.name;
  if(physicalStudio)$("studioTip").textContent=physicalTip(dev);
  $("bleLink").textContent="Bluetooth";$("connectDevice").title=dev.appearance.name+" · Bluetooth";
  const state=dev.info;
  const face=MicaButtons.clockNames[dev.appearance.face]||"personalitzada "+(dev.appearance.face-3);
  $("bleInfo").textContent=webText("Esfera")+" "+face+(state.battery>=0?" · "+state.battery+" %":"")+" · micaOS "+state.version;
  $("bleMeta").textContent=[state.wifi==="1"?"Wi-Fi desat":"Sense Wi-Fi",state.ai==="1"?"Pont vinculat":"Sense pont",
    state.clock==="1"?"Hora configurada":"Falta l’hora"].map(webText).join(" · ");
}
async function readDeviceInfo(dev,upgrade=false){
  const lines=await dev.client.request("I");
  const parts=lines[0]?.split("|")||[];
  const [kind,proto,version,wifi,ai,clock,power,digest]=parts;
  const previous=MicaUpgrade.previous(version,digest);
  const matches=version===$("version").textContent&&digest===BOARD_HASH;
  if(lines.length!==1||parts.length!==8||kind!=="I"||proto!=="1"||![wifi,ai,clock].every(v=>/^[01]$/.test(v))||
     !/^(?:-1|[0-9]{1,2}|100)$/.test(power)||!BOARD_HASH||
     !matches&&!(upgrade&&previous)){
    show("previousUpdate",previous);
    const reason=previous?"Tens una beta anterior. Obre «Actualització i formatatge» per actualitzar-la per Bluetooth o USB.":
      "El firmware no coincideix amb aquesta edició. Obre Mica Web de la mateixa versió o actualitza la Mica per Wi-Fi o USB.";
    if(dev.verified)disconnectBLE(dev,reason);
    throw Error(reason);
  }
  dev.upgradeOnly=!matches;
  dev.info={version,wifi,ai,clock,battery:+power,slot:digest};
  return dev.info;
}
function homeDestination(){
  const ready=!!activeWatch(),pending=!ready&&!!wristDraft;
  show("pendingWrist",pending);$("discardWrist").disabled=!!radio;
  $("arrangeWrist").textContent=pending?"Torna a connectar la Mica per continuar l’esborrany":"Arrossega les pàgines del rellotge connectat";
  show("arrangeWrist",ready||pending);show("homeSummary",!ready&&!pending);
}
function controlsBLE(){
  const ready=!!radio?.verified,working=!!radio?.working,review=!!radio?.plan;
  show("bleIntro",!ready);show("bleDevice",ready);show("previewTag",ready);
  $("bleTab").classList.toggle("paired",ready);
  $("connectBLE").disabled=!!radio||!navigator.bluetooth?.requestDevice||!BOARD_HASH;
  for(const id of ["refreshBLE","bleTime","bleRead","bleWear","bleArrange","bleWifi","bleStudio","bleKeys","listFiles","clipPicker","readFileBLE","reviewBLE","bt-selections"])
    $(id).disabled=working||review||!!call?.wrist;
  wristUI();
  show("bt-review",review);show("writeBLE",review&&!working);show("cancelBLE",review);
  show("reviewBLE",!review);
  $("cancelBLE").textContent=working?"Atura l’enviament":"Cancel·la";
  if(!working)show("bt-progress",false);
  homeDestination();
  if(!ready){$("bleLink").textContent="Connecta";$("connectDevice").title="Bluetooth o USB"}
  micUI();refreshManager();
}
function clearPlanBLE(dev){
  clearTimeout(dev.expires);
  dev.profile?.home?.fill(0);
  dev.plan=dev.profile=null;
  dev.completed=[];dev.stop=false;
  $("bt-review").replaceChildren();
}
function disconnectBLE(dev=radio,reason=""){
  if(!dev||radio!==dev)return;
  const wasWrist=physicalStudio,wasSending=dev.plan&&dev.working||wasWrist&&studio?.busy;
  radio=null;watchFiles.stop(dev);$("watchFiles").open=false;disableWrist();dev.client?.cancel();clearTimeout(dev.idle);
  clearDeviceState(dev);refreshManager();
  clearPlanBLE(dev);dev.stop=true;
  if(wasWrist){
    const draft=studio?.homeDraft;
    if(dev.verified && dev.device?.id && draft)wristDraft={peer:dev.device.id,draft};
    studio?.close();studio=null;physicalStudio=false;
  }
  dev.inbox.length=0;
  dev.device?.removeEventListener("gattserverdisconnected",dev.dropped);
  dev.reader?.removeEventListener("characteristicvaluechanged",dev.receive);
  try{dev.device?.gatt.disconnect()}catch{}
  $("bt-selections").replaceChildren();
  $("quickBLE").open=$("cloneBLE").open=false;
  for(const id of ["bleName","bleInfo","bleMeta"])$(id).textContent="";
  controlsBLE();
  if(wasWrist&&tab==="studio")showTab("ble");
  if(reason){
    const message=reason+(wristDraft?" Torna a connectar el mateix rellotge per revisar l’esborrany de l’inici.":"")+(wasSending?" S’ha tallat una operació. Torna a llegir l’inventari abans de repetir-la.":"");
    feedback("bleReport",message,!!wasSending);
    if(tab!=="ble")feedback("watchNotice",message,!!wasSending);
  }
}
function bleService(dev){
  return {
    send:bytes=>writeGATT(dev,bytes),
    read:async()=>{connectedBLE(dev);return dev.inbox.splice(0)},
    wait:35
  };
}
async function connectBLE(upgrade=false){
  if(serialPeer)throw Error("Desconnecta l’USB abans de connectar per Bluetooth.");
  if(radio||usb||houseBusy||profileBusy||call||notes.busy()||media||studio?.busy||voiceBusy)throw Error("Acaba les connexions o canvis en curs.");
  feedback("watchNotice");
  if(!navigator.bluetooth?.requestDevice||!BOARD_HASH)throw Error(missingBLE);
  const dev=radio={ble:true,working:true,verified:false,completed:[],inbox:[],seen:0};
  show("previousUpdate",false);
  controlsBLE();
  feedback("bleReport","Tria micaOS i revisa el PIN al rellotge.");
  try{
    dev.device=await navigator.bluetooth.requestDevice({filters:[{services:[gattID(0)]}]});
    if(dev!==radio)return;
    dev.dropped=()=>disconnectBLE(dev,"S’ha perdut la connexió Bluetooth amb la Mica.");
    dev.device.addEventListener("gattserverdisconnected",dev.dropped);
    const server=await timedBLE(dev,dev.device.gatt.connect(),75000);
    const service=await timedBLE(dev,server.getPrimaryService(gattID(0)),60000);
    dev.writer=await timedBLE(dev,service.getCharacteristic(gattID(1)));
    dev.reader=await timedBLE(dev,service.getCharacteristic(gattID(2)));
    if(!dev.writer.properties.write||!dev.reader.properties.notify||!dev.writer.writeValueWithResponse)
      throw Error("El dispositiu no admet el protocol Bluetooth de micaOS.");
    dev.receive=e=>receivedBLE(dev,e);
    dev.reader.addEventListener("characteristicvaluechanged",dev.receive);
    await timedBLE(dev,dev.reader.startNotifications(),60000);
    feedback("bleReport","Autoritza l’aparellament i comprova les sis xifres de l’esfera.");
    // The first encrypted write allows the OS to present its pairing dialog.
    await queryAppearance(dev);
    dev.client=studioClient(bleService(dev),(msg,bad,value)=>{
      if(dev!==radio)return;
      feedback("bleReport",msg,bad);show("bt-progress",value!=null);
      if(value!=null)$("bt-progress").value=value;
      if(msg&&dev.plan&&value==null)$("bleReport").scrollIntoView({block:"nearest"});
    });
    dev.checking=true;
    feedback("bleReport","Comprovant la versió de micaOS…");
    await readDeviceInfo(dev,upgrade);connectedBLE(dev);
    if(dev.upgradeOnly){
      dev.checking=false;dev.verified=true;dev.working=false;
      return;
    }
    if(wristDraft && wristDraft.peer!==dev.device.id){
      if(!confirm("Has triat una altra Mica. Vols descartar l’esborrany de l’inici de la Mica anterior i continuar?")){
        disconnectBLE(dev,"Has conservat l’esborrany.");return;
      }
      wristDraft=null;
    }
    dev.checking=false;dev.verified=true;dev.working=false;
    displayBLE(dev);controlsBLE();transferOptions("bt-");
    if(notebookIntent&&tab==="ble"){notebookIntent=false;queueMicrotask(fromWrist)}
    feedback("bleReport","Connexió establerta. La versió i l’empremta del firmware coincideixen amb les de Mica Web.");
  }catch(e){
    disconnectBLE(dev);
    if(dev.device&&e.name==="NotFoundError")throw Error("Falta el servei Bluetooth de micaOS. Obre Apps → Bluetooth → Connecta al rellotge i torna-ho a provar.");
    if(dev.checking&&e.name==="NetworkError")throw Error("Revisa la versió de micaOS i la connexió Bluetooth. Cal una mida de paquet MTU de 177 bytes o més.");
    throw e;
  }
}
async function reviewBLE(dev){
  requireApplied();
  dev.profile=freezeProfile("bt-");dev.completed=[];
  try{
    const board=await physical(dev);connectedBLE(dev);
    dev.plan=transferPlan(dev,board);
    const list=node("ul","");
    for(const line of dev.plan.summary)list.append(node("li",line));
    $("bt-review").replaceChildren(node("b",webText("Mica física")+" · "+dev.appearance.name),list,
      node("p",webText("Revisa els codis a l’esfera abans d’acceptar cada canvi."),"small"));
    dev.expires=setTimeout(()=>{
      if(dev===radio&&!dev.working){clearPlanBLE(dev);controlsBLE();feedback("bleReport","La revisió ha caducat. Torna a revisar els canvis.")}
    },120000);
    controlsBLE();$("bt-review").scrollIntoView({block:"nearest"});
    return "Encara no s’ha escrit cap dada al rellotge.";
  }catch(e){if(radio===dev)clearPlanBLE(dev);throw e}
}
async function runBLE(id,action){
  const dev=radio;
  if(!dev?.verified||dev.working||studio?.busy||usb||profileBusy||houseBusy||voiceBusy||call||notes.busy()||media||
    (!!dev.plan!==(id==="writeBLE")))return;
  dev.working=true;
  controlsBLE();feedback("bleReport","Consultant el rellotge físic…");
  try{
    connectedBLE(dev);
    const message=await action(dev);
    connectedBLE(dev);
    displayBLE(dev);feedback("bleReport",message);
  }catch(e){
    if(dev===radio){
      const what=dev.completed.length?" Canvis confirmats · "+dev.completed.join(", ")+". Revisa la resta al rellotge.":"";
      feedback("bleReport",describeBLE(e)+what,true);
    }
  }finally{
    if(dev===radio){
      if(id==="writeBLE")clearPlanBLE(dev);
      dev.working=false;controlsBLE();
      if(id==="reviewBLE"&&dev.plan)$("writeBLE").scrollIntoView({block:"nearest"});
    }
  }
}
function setupBluetooth(){
  watchFiles.setup();controlsBLE();
  $("wristEnabled").onchange=()=>{
    if(!$("wristEnabled").checked)disableWrist();
    else if(radio?.verified&&bridgeState.running&&tab==="ble"&&!document.hidden)nextIdle(radio);
    else $("wristEnabled").checked=false;
    wristUI();
  };
  if(!navigator.bluetooth?.requestDevice||!BOARD_HASH)
    feedback("bleReport",!BOARD_HASH?"Falta generar la imatge d’aquesta edició de micaOS.":missingBLE,true);
  $("connectBLE").onclick=()=>connectBLE().catch(e=>feedback("bleReport",describeBLE(e),true));
  $("disconnectBLE").onclick=()=>disconnectBLE(radio,"Bluetooth desconnectat.");
  $("discardWrist").onclick=()=>{
    if(!radio && wristDraft && confirm("Descarta els canvis de l’inici que encara no has sincronitzat?")){
      wristDraft=null;homeDestination();
      feedback("bleReport","Esborrany descartat. No s’ha enviat cap canvi.");
    }
  };
  $("bleKeys").onclick=()=>showTab("studio","menu",true);
  $("bleWifi").onclick=()=>showTab("studio","wifi",true);
  $("bleArrange").onclick=()=>showTab("studio","arrange",true);
  $("bleStudio").onclick=()=>showTab("studio","apps",true);
  $("toVirtual").onclick=()=>switchStudio(false);
  $("toWrist").onclick=()=>activeWatch()?switchStudio(true):showTab(hasBluetooth()?"ble":"transfer");
  const button=(id,fn)=>$(id).onclick=()=>runBLE(id,fn);
  button("refreshBLE",async dev=>{
    await queryAppearance(dev);await readDeviceInfo(dev);
    return "Dades del rellotge actualitzades.";
  });
  button("bleTime",async dev=>{
    await sendClock(dev);await readDeviceInfo(dev);
    if(dev.info.clock!=="1")throw Error("La Mica no ha confirmat l’hora.");
    return "S’ha sincronitzat l’hora amb el Mac.";
  });
  button("bleRead",async dev=>{
    if(prefsDirty)throw Error("Aplica o descarta els canvis pendents a Ajustos.");
    let appearance=await queryAppearance(dev);
    if(MicaButtons.customFace(appearance.face))appearance=mappedDial(appearance,(await dev.client.request("?")).faces,localFaces());
    if(!confirm("Aplica el nom, el personatge, l’esfera, el color i l’idioma de "+appearance.name+" a la Mica virtual?"))return "Sense canvis.";
    putSettings(g,{...settings(),...appearance});loadSettings();go(20);touchProfile();
    return "Aparença copiada a la Mica virtual.";
  });
  button("bleWear",async dev=>{
    if(prefsDirty)throw Error("Aplica o descarta els canvis pendents a Ajustos.");
    let o=settings();
    if(MicaButtons.customFace(o.face))o=mappedDial(o,localFaces(),(await dev.client.request("?")).faces);
    if(!confirm("Aplica el nom «"+o.name+"», el personatge, l’esfera, el color i l’idioma al rellotge físic «"+dev.appearance.name+"»?"))return "Sense canvis.";
    await queryAppearance(dev,o);await verifyAppearance(dev,o);
    return "Aparença verificada al rellotge físic.";
  });
  button("reviewBLE",reviewBLE);
  button("writeBLE",async dev=>{
    clearTimeout(dev.expires);
    await applyBoard(dev);
    await queryAppearance(dev);
    return "Configuració rebuda. S’han verificat la versió, l’estat del rellotge i els canvis del Taller. Comprova les connexions a l’esfera.";
  });
  $("cancelBLE").onclick=()=>{
    if(!radio?.plan)return;
    if(radio.working){radio.stop=true;radio.client.cancel();return}
    clearPlanBLE(radio);controlsBLE();feedback("bleReport","Revisió cancel·lada sense canvis.");
  };
}
