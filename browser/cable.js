// A user may explicitly keep an approved Web Serial port between views.
// 'usb' is still the exclusive lease for a single operation. A shortcut
// outside a session opens a one-shot port, as in the offline installer.
let serialPeer=null;
const activeWatch=()=>radio?.verified&&!radio.upgradeOnly?radio:serialPeer?.verified?serialPeer:null;
const modeOf=dev=>dev.ble?"Bluetooth":"USB";
const hasSerial=()=>!!(navigator.serial?.requestPort&&BOARD_HASH);
const hasBluetooth=()=>!!(navigator.bluetooth?.requestDevice&&BOARD_HASH);

function updateCableInfo(dev,version,status){
  if(!["wifi","ai","clock"].every(k=>/^[01]$/.test(status[k]))||
      !/^(?:-1|[0-9]{1,2}|100)$/.test(status.battery))throw Error("Falten dades de la Mica. Revisa la connexió USB.");
  dev.info={...status,version,battery:Number(status.battery)};
}
function cableState(dev){
  const info=dev.info;
  return "micaOS "+info.version+(info.battery>=0?" · "+info.battery+" %":"")+
    (info.usb==="1"?" · "+webText("Endollada"):"")+(info.clock==="1"?"":" · "+webText("Hora pendent"));
}
function idleCable(dev){
  clearTimeout(dev.idle);
  if(dev.keep||dev.closed||dev!==serialPeer)return;
  dev.idle=setTimeout(()=>{
    if(dev!==serialPeer)return;
    if(dev.working||dev.exchanging||physicalStudio&&studio?.busy)return idleCable(dev);
    disconnectCable(dev,"USB desconnectat després de 10 minuts d’inactivitat.");
  },600000);
}
async function disconnectCable(dev=serialPeer,reason=""){
  if(!dev||dev!==serialPeer)return;
  const wasStudio=physicalStudio,working=dev.working||wasStudio&&studio?.busy;
  serialPeer=null;dev.verified=false;dev.stop=true;
  dev.abortable=!!working;
  const closing=releaseUSB(dev);
  // Reviewing a virtual profile holds the lease without a running task.
  // An unplug also cancels its expiry timer, so dispose of the plan here.
  if(usb===dev&&!dev.working)finishUSB(dev);
  if(!working)feedback("usbReport");
  clearDeviceState(dev);
  if(wasStudio){
    // Unlike a Bluetooth device ID, a port is not a reusable watch identity.
    studio?.close();studio=null;physicalStudio=false;
  }
  if(wasStudio&&tab==="studio")showTab("transfer");
  controlsBLE();
  const msg=reason||"Mica desconnectada.";
  feedback("cableReport",msg,!!reason);
  if(reason||tab!=="transfer")feedback("watchNotice",msg+(working?" Revisa el resultat al canell.":""),!!reason);
  await closing;
}
function leaveCable(){
  if(usb||physicalStudio&&studio?.busy)return;
  if((linkDirty||physicalStudio&&(studio?.dirtyHome||studio?.dirtyBackup||studio?.dirtyWifi||studio?.dirtyTasks))&&
      !confirm("Desconnecta l’USB i descarta els canvis pendents del rellotge?"))return;
  disconnectCable();
}
function cableError(e){
  if(e.name==="NotFoundError")return "No s’ha triat cap port. Connecta un cable de dades i torna-hi.";
  if(e.name==="NetworkError"||e.name==="InvalidStateError")return "Tanca l’instal·lador i qualsevol altre programa que utilitzi aquest port USB.";
  if(e.name==="SecurityError"||e.name==="NotAllowedError")return "Permet l’accés al port USB de la Mica en aquest navegador.";
  return e.message||"Revisa el cable i torna a connectar la Mica.";
}
async function connectCable(){
  if(serialPeer||usb||radio||linkBusy||profileBusy||!hasSerial())return;
  try{safeToReplace()}catch(e){feedback("cableReport",e.message,true);return}
  feedback("watchNotice");
  feedback("usbReport");
  feedback("linkReportUSB");
  $("linkAdviceUSB").replaceChildren();
  show("linkAdviceUSB",false);show("timeOnlyUSB",false);
  const dev=beginUSB();
  dev.persistent=true;
  dev.appearance={name:"Mica"};
  controlsBLE();
  try{
    feedback("cableReport","Tria el port USB de la Mica.");
    await usbSession(dev);
    feedback("cableReport","Comprovant la placa, la versió i l’empremta del firmware…");
    await boardStatus(dev);
    if(dev.closed||dev!==usb||dev.port.connected===false)throw cancelled();
    if(wristDraft){
      if(!confirm("Ja tens un esborrany pendent per Bluetooth. Vols descartar-lo i continuar per USB?"))throw cancelled();
      wristDraft=null;
    }
    serialPeer=dev;dev.verified=true;dev.working=false;dev.abortable=true;
    dev.dropped=()=>disconnectCable(dev,"S’ha perdut la connexió USB. Comprova el cable.");
    dev.port.addEventListener?.("disconnect",dev.dropped);
    dev.reader.closed?.then(dev.dropped,dev.dropped);
    idleCable(dev);
    feedback("cableReport","Connexió USB verificada.");
  }catch(e){feedback("cableReport",cableError(e),true)}
  finally{
    await closeUSB(dev);
    controlsBLE();
    if(serialPeer===dev)showTab("start");
  }
}
function refreshCable(){
  const dev=serialPeer;
  $("connectUSB").disabled=!!(radio||usb||dev)||!hasSerial();
  $("inspect").disabled=!hasSerial()||!!radio||!!usb;
  $("inspect").textContent=webText(dev?"Revisa els canvis":"Connecta i revisa");
  $("checkLinkUSB").disabled=!!usb||!!radio||!hasSerial();
  $("syncUSB").disabled=$("disconnectUSB").disabled=!!usb||!!studio?.busy;
  $("usbDeviceName").textContent=dev?dev.appearance.name+" · USB":"";
  $("usbDeviceInfo").textContent=dev?cableState(dev):"";
  show("usbConnected",!!dev);show("usbIntro",!dev);
  show("usbReviewHelp",!dev);
  show("usbNetworks",!dev);
  show("usbFirst",!dev);
  show("usbRecovery",!dev);
  feedback("cableHelp",radio?"Desconnecta primer el Bluetooth de la web.":!hasSerial()?
    "Aquest navegador no ofereix USB. Obre Mica Web a Chrome o Edge en un ordinador, o tria el panell Wi-Fi.":"");
  $("usbTab").classList.toggle("paired",!!dev);
  $("connectBLE").disabled=!!radio||!!usb||!!dev||!hasBluetooth();
  $("usbBlocksBLE").hidden=!dev;
}
function setupCable(){
  $("connectUSB").onclick=connectCable;
  $("disconnectUSB").onclick=leaveCable;
  $("syncUSB").onclick=async()=>{
    if(!serialPeer||usb)return;
    const dev=beginUSB();
    feedback("usbReport");
    feedback("cableReport","Sincronitzant l’hora…");
    refreshManager();
    try{
      await boardStatus(dev);
      await configureBoard(dev,{});
      await boardStatus(dev,false);
      if(dev.info.clock!=="1")throw Error("La Mica no ha confirmat l’hora.");
      feedback("cableReport","Hora sincronitzada i verificada.");
    }catch(e){feedback("cableReport",cableError(e),true)}
    finally{await closeUSB(dev)}
  };
}

function clearCableNotes(){
  $("cableRecordings").replaceChildren();
  feedback("cableNotesInfo");
}
