// Byte-identical frames go to the watch implementation compiled to WASM.
// Storage uses a private, per-instance byte store. No Web Bluetooth or disk.
function studioTransport(g,panel=false){
  const dec=new TextDecoder(),encoder=new TextEncoder();
  const string=(address,n)=>{
    const bytes=new Uint8Array(g.memory.buffer,address,n);
    const end=bytes.indexOf(0);
    return dec.decode(end<0?bytes:bytes.slice(0,end));
  };
  function send(data) {
    if(data.length>172)throw Error("Paquet massa gran");
    new Uint8Array(g.memory.buffer,g.shopBuffer(),172).set(data);
    if(!g.shopSend(data.length,panel))throw Error("Desbloqueja el rellotge o acaba el canvi pendent.");
  }
  function read() {
    const lines=[];
    for(let i=0;i<16;i++){
      const address=g.shopRead(panel);
      if(!address)break;
      lines.push(string(address,144));
    }
    return lines;
  }
  function post(bytes){
    if(bytes[1]!==43)return send(bytes);
    const digits=bytes.length>65535+23?6:4,head=19+digits,step=162-digits;
    send(bytes.slice(0,head));
    const key=dec.decode(bytes.slice(2,10));
    for(let i=head;i<bytes.length;i+=step) {
      const prefix=encoder.encode("@:"+key+(i-head).toString(16).padStart(digits,"0"));
      const n=Math.min(step,bytes.length-i),chunk=new Uint8Array(prefix.length+n);
      chunk.set(prefix);chunk.set(bytes.slice(i,i+n),prefix.length);send(chunk);
    }
    send(encoder.encode("@="+key));
  }
  return {send,read,post,string};
}
function workshopDemo(g,el,go,canvas){
  const controls=document.querySelector(".actions"),box=el("workshop"),host=el("tryStudio");
  const source=studioTransport(g);
  const tip=el("studioTip"),normalTip=tip.textContent;
  const cameraTip="Càmera de mostra. Toca «Mira» al rellotge i després «Usa el Wi-Fi». Toca la imatge per ampliar-la. Atura el vídeo i llisca a l’esquerra per provar les captures del pati.";
  let page=null,launched=false,before=false,leavingApp=false;
  let pendingHome=false;
  let initial=location.hash.match(/^#crea\/([a-z][a-z0-9_]{0,11})$/)?.[1];
  const bringWatch=()=>{
    if(matchMedia("(max-width:880px)").matches)canvas.scrollIntoView({block:"center",behavior:"smooth"});
  };
  function toggle(value){
    el("leaveStudio").disabled=el("showFace").disabled=el("showApps").disabled=value;
    // The local inventory is read first. Deep links can only select a
    // bundled example once, never fetch a file or install it.
    if(!value && pendingHome){
      pendingHome=false;queueMicrotask(()=>page?.home());
    }
    if(!value && initial){
      const choice=[...host.shadowRoot.querySelectorAll("[data-design]")].find(b=>b.dataset.design===initial);
      initial=null;
      choice?.click();
    }
  }
  function start(tab) {
    if(g.pocketState()&1)g.pocketAction(0,0);
    go(20);
    launched=true;controls.hidden=true;box.hidden=false;
    if(page){page.changeTab(tab);page.visible(true)}
    else page=makeWorkshop(host,{
      tab,pets:{extended:true},preview:g,appFirst:location.hash.slice(1),dock:MicaStage.attach,online:true,casaFirst:["#casa","#camera"].includes(location.hash),cameraFirst:location.hash==="#camera",send:source.send,read:source.read,wait:50,busy:toggle,
      approval(){host.scrollTop=0;bringWatch()},
      open(slot){go(11+slot);bringWatch()},
      changedPet(){
        g.getSettings();
        el("name").value=source.string(g.nickname(),25);
        el("name").setAttribute("aria-invalid","false");el("badname").hidden=true;
      },
      reveal(){host.scrollTop=0},
      changed(op){
        host.scrollTop=0;
        if(["P","H","F","S","L"].includes(op))go(20);
        else if(op==="A"||op==="M")go(21);
      }
    });
    host.scrollTop=0;
    if(location.hash==="#camera" && !page?.busy)bringWatch();
    else if(matchMedia("(max-width:880px)").matches)
      (tab==="arrange"?host:el("toolbox")).scrollIntoView({block:"start"});
  }
  el("arrangeHome").onclick=()=>start("arrange");
  el("tryApps").onclick=()=>start("apps");
  el("sampleHouse").onclick=()=>{pendingHome=true;start("apps")};
  el("tryDesigns").onclick=()=>start("designs");
  el("tryPets").onclick=el("phoneStudio").onclick=()=>start("pets");
  function showDestination(route) {
    // An app can still be entering when the user requests the watch face.
    // Wait for the firmware's leave callback before accepting a new operation.
    if(g.shopPage()>=0){
      host.inert=leavingApp=true;
      host.setAttribute("aria-busy","true");
    }
    MicaStage.live();go(route);bringWatch();
  }
  function finishExit(){
    host.inert=leavingApp=false;
    host.removeAttribute("aria-busy");
  }
  el("showFace").onclick=()=>showDestination(20);
  el("showApps").onclick=()=>showDestination(21);
  function leave() {
    if(page?.busy)return;
    finishExit();
    page?.visible(false);launched=false;
    box.hidden=true;
    controls.hidden=!!(g.pocketState()&1) || !!g.portalStage();
    if(before){before=false;canvas.removeAttribute("data-app");canvas.removeAttribute("data-value")}
  }
  el("leaveStudio").onclick=()=>{
    if(page?.dirtyTasks&&!confirm("Descarta les tasques que encara no has desat a la Mica?"))return;
    leave();go(20);bringWatch()
  };
  function refresh(){
    if(launched){
      if(g.portalStage() || (g.pocketState()&1)){leave();return}
      controls.hidden=true;
    }
    const slot=g.shopPage(),frame=g.shopFrame();
    if(frame && canvas.dataset.frame!==String(frame))canvas.dataset.frame=String(frame);
    else if(!frame && canvas.hasAttribute("data-frame"))canvas.removeAttribute("data-frame");
    const help=location.hash==="#camera" && slot===0 && source.string(g.shopTitle(),23)==="Casa"?cameraTip:normalTip;
    if(tip.textContent!==help)tip.textContent=help;
    if(leavingApp && slot===-1)finishExit();
    if(slot!==-1) {
      const title=slot===-2?"Confirma al rellotge":source.string(g.shopTitle(),23);
      const value=slot===-2?"":source.string(g.shopValue(),48);
      if(el("page").textContent!==title)el("page").textContent=title;
      if(canvas.dataset.app!==String(slot))canvas.dataset.app=String(slot);
      if(canvas.dataset.value!==value)canvas.dataset.value=value;
      before=true;
    } else if(before) {
      before=false;
      canvas.removeAttribute("data-app");canvas.removeAttribute("data-value");
      el("page").textContent=g.portalStage()?"Panell web":(g.state()&512)?"Aplicacions":"Mica";
    }
  }
  refresh.homePending=()=>!!page?.dirtyHome;
  refresh.reset=()=>{
    if(launched||page?.busy)throw Error("Acaba el canvi del Taller abans de continuar.");
    page?.close();page=null;
    before=pendingHome=false;finishExit();
    canvas.removeAttribute("data-app");canvas.removeAttribute("data-value");
  };
  return refresh;
}
