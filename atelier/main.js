// One offline UI shared by the mobile apps, local AP and WASM simulator.
// Only static markup is interpreted as HTML. All device, file and model
// content is validated and placed in text nodes, never evaluated as code.
function makeWorkshop(host,service) {
  "use strict";
  const root=host.shadowRoot || host.attachShadow({mode:"open"});
  root.innerHTML=/*LAYOUT*/;
  const $=id=>root.getElementById(id);
  const el=(tag,cls="",value="")=>{
    const item=document.createElement(tag);item.className=cls;item.textContent=value;return item;
  };
  const button=(label,cls,act)=>{
    const b=el("button",cls,label);b.type="button";b.onclick=act;return b;
  };
  const text=new TextDecoder("utf-8",{fatal:true}),enc=new TextEncoder();
  const hex=(v,n=8)=>(v>>>0).toString(16).padStart(n,"0");
  const trimName=value=>value.trim().normalize("NFC");
  const glyphs=/^[\x20-\x7eÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·]+$/u;
  const label=(value,length)=>typeof value==="string" && trimName(value)===value && glyphs.test(value) &&
    enc.encode(value).length<=length && !value.includes("|");
  const format=(bytes,precision=1)=>{
    if(bytes<1024)return bytes+" B";
    const unit=bytes>=1048576?1048576:1024;
    return (bytes/unit).toFixed(precision).replace(".",",")+(unit===1024?" KiB":" MiB");
  };
  const concat=(a,b)=>{const bytes=new Uint8Array(a.length+b.length);bytes.set(a);bytes.set(b,a.length);return bytes};
  const delay=ms=>new Promise(resolve=>setTimeout(resolve,ms));
  function crc(bytes) {
    let v=-1;
    for(const n of bytes) {
      v^=n;
      for(let j=0;j<8;++j)v=(v>>>1)^((v&1)?0xedb88320:0);
    }
    return hex(~v);
  }
  function base64(bytes) {
    let s="";
    for(let i=0;i<bytes.length;i+=4096)s+=String.fromCharCode(...bytes.subarray(i,i+4096));
    return btoa(s);
  }
  const decode=s=>Uint8Array.from(atob(s),x=>x.charCodeAt(0));
  let tab="",active=true,removed=false,online=!!service.online,device=null,busy=false,current=null,hideTimer=0;
  let imported=null,programs=[],shelf=[],useAI=!!service.ai,refreshWhenIdle=false;
  const workshopTabs=["pets","apps","designs","menu","arrange","wifi","backup"];
  function report(message,bad=false,progress=null) {
    if(removed)return;
    clearTimeout(hideTimer);
    $("statusBox").hidden=!message;
    $("statusBox").classList.toggle("warning",bad);
    $("status").textContent=message;
    $("progress").hidden=progress===null;
    $("progress").value=progress||0;
    $("cancel").hidden=!current || current.cancel || current.op==="?";
    if(!busy && message)hideTimer=setTimeout(()=>{if(!removed&&!busy)$("statusBox").hidden=true},bad?11000:6500);
  }
  let reading=false;
  function setBusy(value,readOnly=false) {
    busy=value;reading=value&&readOnly;
    if(value && tab==="arrange"){
      endDeckDrag();
      if(!device?.layout && online)$("arrangeEmpty").textContent="Llegint l’inici…";
    }
    $("sync").disabled=value||!online||!$("homeEditor").hidden||taskPanel.shown();
    for(const k of workshopTabs) {
      $(k).inert=value;
      $(k+"Tab").disabled=value;
    }
    syncDisplay();
    service.busy?.(value);
    if(!value){
      $("cancel").hidden=true;
      if(refreshWhenIdle) {
        refreshWhenIdle=false;
        queueMicrotask(()=>{if(online&&!busy&&!removed)transact("?")});
      }
    }
  }
  function changeTab(which) {
    if(removed || busy || !workshopTabs.includes(which))return;
    if(which==="backup"&&!service.backup)return;
    if(which!==tab&&!taskPanel.canLeave())return;
    if(tab==="backup"&&which!==tab){
      if(backupPanel.dirty&&!confirm("Descarta els canvis de les còpies que no has desat?"))return;
      backupPanel.reset();
    }
    if(tab==="wifi"&&which!==tab&&wifiPanel.dirty){
      wifiPanel.notice("Desa els canvis a la Mica o prem «Desfés» abans de sortir.",true);return;
    }
    const refresh=tab && which==="arrange" && tab!==which && active && online;
    if(tab!==which){taskPanel.close();if(tab==="wifi")wifiPanel.reset();report("");closeHome();stopDeck()}
    if(matching && which!=="pets")dismissCoat();
    tab=which;
    host.classList.toggle("editingHome",tab==="arrange");
    for(const k of workshopTabs) {
      $(k).hidden=k!==tab;
      $(k+"Tab").setAttribute("aria-pressed",k===tab);
    }
    if(tab==="designs")openDesign();else {clearTimeout(designTick);syncDisplay()}
    animate();
    showConnection();
    store?.refresh();
    if(tab==="backup"){
      if(!backupPanel)backupPanel=MicaCopies.panel($("backupRemote"),backupBridge);
      if(online&&active&&device)backupPanel.load();
    }
    if(refresh){transact("?")}
    else if(tab==="arrange")renderDeck();
  }
  const wifiPanel=MicaWireless.remote($("wifiRemote"),{
    async request(op,bytes){
      if(!online)throw Error("Connecta la Mica i torna a obrir les xarxes.");
      if(busy||!active||removed)throw Error("Acaba primer la transferència i torna-hi.");
      if(!device?.demo && pairedVersion && /^0\.9\.0-rc(?:[0-9]|1[01])$/.test(pairedVersion))
        throw Error("Actualitza micaOS a la RC12 per gestionar les xarxes.");
      setBusy(true);
      try{
        if(arrangeCheck)await arrangeCheck;
        const result=await requestStudio(op,op==="N"&&service.networkLabels?"2":"",bytes);
        if(op==="W")service.networkChanged?.(result);
        return result;
      }finally{setBusy(false);report("")}
    }
  });
  $("wifiTab").hidden=!service.keys;
  $("backupTab").hidden=!service.backup;
  let backupPanel;
  const backupBridge={
    android:service.backupKey,pending:service.pendingBackup,
    async request(op,bytes){
      if(!service.backup||!online||!active||removed)throw Error("Connecta la Mica i obre Còpies.");
      if(busy)throw Error("Acaba primer la transferència i torna-hi.");
      if(pairedVersion&&/^0\.9\.0-rc(?:[0-9]|1[0-2])$/.test(pairedVersion))
        throw Error("Actualitza micaOS a la RC13 per gestionar les còpies.");
      setBusy(true);
      try{
        if(arrangeCheck)await arrangeCheck;
        return await requestStudio(op,"",bytes);
      }finally{setBusy(false);report("")}
    }
  };
  /*wire*/
  /*arrange*/
  /*apps*/
  /*design*/
  /*casa*/
  /*tasks*/
  /*pixels*/
  const {detailHeader,detailLimit,detailed,petSize,mpxInfo,drawDetail}=MicaPet;
  /*detail*/
  /*import*/
  /*creator*/
  /*paint*/
  /*coat*/
  let store=null;
  /*POCKET_CATALOGUE*/
  function showConnection() {
    $("dot").classList.toggle("on",!!device);
    $("sync").hidden=tab==="backup";
    $("sync").disabled=busy||!online||!$("homeEditor").hidden||taskPanel.shown();
    $("connection").textContent=tab==="arrange" && device?.ready ?
      (deckVirtual?"Rellotge virtual":service.wide?"Mica · Wi-Fi":"Mica · Bluetooth") : device ?
      (device.demo?(service.live?"Web · ":"Mostra · "):"")+(device.ready?format(device.free)+" per a apps i notes":"Espai no disponible") :
      online?"Mica · "+(busy?"Consultant…":"Sense dades"):"Connecta la Mica per enviar-hi canvis";
  }
  function repaint() {
    showConnection();
    renderApps();renderMenu();renderPetStatus();renderDesigns();renderDeck();store?.refresh();
  }
  for(const name of workshopTabs)$(name+"Tab").onclick=()=>changeTab(name);
  $("cancel").onclick=()=>{if(current){current.cancel=true;report("Cancel·lant…")}};
  $("sync").onclick=()=>transact("?");
  function connect(flag,sameWatch=false,pets=null) {
    if(removed)return;
    taskPanel.close();closeHome();
    if(sameWatch && deckDirty())stopDeck();
    else resetDeck();
    if(pets)service.pets=pets;
    online=!!flag;pairedVersion=undefined;wifiPanel.reset();backupPanel?.reset();
    if(current)current.cancel=true;
    refreshWhenIdle=online && active && busy;
    device=null;repaint();
    if(online && active && !busy)transact("?");
    else if(!online && tab==="pets")report("Pots crear i previsualitzar una mascota sense connexió.");
  }
  const samples=/*EXAMPLES*/;
  const builtinApps=/*CATALOG*/;
  programs=builtinApps.map(raw=>parseApp(enc.encode(raw)));
  if(service.appFirst)programs.sort((a,b)=>Number(b.id===service.appFirst)-Number(a.id===service.appFirst));
  if(service.casaFirst)programs.sort((a,b)=>Number(b.id==="casa")-Number(a.id==="casa"));
  setupDeck();setupApps();setupDesigns();setupCasa();setupCreator();setupCoat();
  if(designGuest)document.addEventListener("visibilitychange",previewTick);
  changeTab(service.tab||"apps");
  repaint();
  if(online)transact("?");
  return {
    receive(line) {
      if(!removed && current && typeof line==="string" && line.startsWith("@"+current.id) && line.length<=143 && current.inbox.length<28)
        current.inbox.push(line);
    },
    connect,changeTab(which){
      changeTab(which);
      if(service.web&&which===tab&&which==="store"&&!busy)store?.openList();
    },
    home(){
      if(removed || busy || !active || !device?.ready)return;
      changeTab("apps");
      if(device.items.some(x=>x.id==="casa"))return (service.configureHome||configureHome)();
      programs.sort((a,b)=>Number(b.id==="casa")-Number(a.id==="casa"));
      renderApps();
      report("Instal·la Casa i confirma-ho al rellotge. Després toca Configura.");
    },
    visible(flag) {
      active=!!flag;if(!active){taskPanel.close();closeHome();stopDeck();wifiPanel.reset();backupPanel?.reset()}
      if(tab==="designs")previewTick();
      if(active && !removed){animate();if(online && !busy)transact("?")}
    },
    close() {
      if(removed)return;
      taskPanel.close();closeHome();resetDeck();wifiPanel.reset();backupPanel?.reset();document.removeEventListener("visibilitychange",deckVisibility);removed=true;active=false;displayDock?.close();
      layerEditor?.reset();
      if(designGuest)document.removeEventListener("visibilitychange",previewTick);
      if(current)current.cancel=true;
      clearTimeout(hideTimer);clearTimeout(designTick);clearTimeout(sourceTimer);stopAnimation();releasePhoto();
      host.classList.remove("editingHome");root.replaceChildren();
    },
    get busy(){return busy},
    get dirtyTasks(){return taskPanel.dirty()},
    get dirtyBackup(){return !!backupPanel?.dirty},
    get dirtyWifi(){return wifiPanel.dirty},
    get dirtyHome(){return deckDirty()},
    get homeDraft(){return deckDirty()?{...deck}:null},
    get tab(){return tab}
  };
}
