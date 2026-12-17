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
    $("sync").disabled=value||!online||!$("homeEditor").hidden;
    for(const k of ["pets","apps","designs","menu"]) {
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
    if(removed || busy || !["pets","apps","designs","menu"].includes(which))return;
    if(tab!==which){report("");closeHome()}
    if(matching && which!=="pets")dismissCoat();
    tab=which;
    for(const k of ["pets","apps","designs","menu"]) {
      $(k).hidden=k!==tab;
      $(k+"Tab").setAttribute("aria-pressed",k===tab);
    }
    if(tab==="designs")openDesign();else {clearTimeout(designTick);syncDisplay()}
    animate();
  }
  /*wire*/
  /*apps*/
  /*design*/
  /*casa*/
  /*pixels*/
  /*import*/
  /*creator*/
  /*paint*/
  /*coat*/
  function repaint() {
    $("dot").classList.toggle("on",!!device);
    $("sync").disabled=busy||!online||!$("homeEditor").hidden;
    $("connection").textContent=device ?
      (device.demo?(service.live?"Web · ":"Mostra · "):"")+(device.ready?format(device.free)+" per a apps i notes":"Espai no disponible") :
      online?"Mica · "+(busy?"Consultant…":"Sense dades"):"Connecta la Mica per enviar-hi canvis";
    renderApps();renderMenu();renderPetStatus();renderDesigns();
  }
  for(const name of ["pets","apps","designs","menu"])$(name+"Tab").onclick=()=>changeTab(name);
  $("cancel").onclick=()=>{if(current){current.cancel=true;report("Cancel·lant…")}};
  $("sync").onclick=()=>transact("?");
  function connect(flag) {
    if(removed)return;
    closeHome();online=!!flag;pairedVersion=undefined;
    if(current)current.cancel=true;
    refreshWhenIdle=online && active && busy;
    device=null;repaint();
    if(online && active && !busy)transact("?");
    else if(!online)report("Pots crear i previsualitzar una mascota sense connexió.");
  }
  const samples=/*EXAMPLES*/;
  const builtinApps=/*CATALOG*/;
  programs=builtinApps.map(raw=>parseApp(enc.encode(raw)));
  if(service.casaFirst)programs.sort((a,b)=>Number(b.id==="casa")-Number(a.id==="casa"));
  setupApps();setupDesigns();setupCasa();setupCreator();setupCoat();
  if(designGuest)document.addEventListener("visibilitychange",previewTick);
  changeTab(service.tab||"apps");
  repaint();
  if(online)transact("?");
  return {
    receive(line) {
      if(!removed && current && typeof line==="string" && line.startsWith("@"+current.id) && line.length<=143 && current.inbox.length<16)
        current.inbox.push(line);
    },
    connect,changeTab,
    home(){
      if(removed || busy || !active || !device?.ready)return;
      changeTab("apps");
      if(device.items.some(x=>x.id==="casa"))return (service.configureHome||configureHome)();
      programs.sort((a,b)=>Number(b.id==="casa")-Number(a.id==="casa"));
      renderApps();
      report("Instal·la Casa i confirma-ho al rellotge. Després toca Configura.");
    },
    visible(flag) {
      active=!!flag;if(!active)closeHome();
      if(tab==="designs")previewTick();
      if(active && !removed){animate();if(online && !busy)transact("?")}
    },
    close() {
      if(removed)return;
      closeHome();removed=true;active=false;displayDock?.close();
      layerEditor?.reset();
      if(designGuest)document.removeEventListener("visibilitychange",previewTick);
      if(current)current.cancel=true;
      clearTimeout(hideTimer);clearTimeout(designTick);clearTimeout(sourceTimer);stopAnimation();releasePhoto();
      root.replaceChildren();
    },
    get busy(){return busy}
  };
}
