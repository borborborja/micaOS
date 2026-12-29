// A draft belongs to one open Workshop connection. No storage, secrets or
// network settings are needed to change the order of the home carousel.
const tileNames={D:"Avui",W:"Temps",A:"Notificacions",L:"Notes de veu",R:"Rellotges",B:"Bateria",V:"Assistent",H:"Casa",P:"Pomodoro",T:"Tasques"};
const widgetApp={P:"pomodoro",T:"tasques"};
const tileAvailable=c=>!widgetApp[c] || device?.items.some(a=>a.id===widgetApp[c]);
const deckClock=code=>/^\d$/.test(code);
const deckVirtual=!!service.preview && !service.keys;
const deckSlot=(faces,code)=>faces.find(item=>item.slot===Number(code)+6);
const deckName=(code,faces)=>tileNames[code]||MicaButtons.clockNames[code]||deckSlot(faces,code)?.title||"Esfera";
const deckIds=faces=>[4,5,6,7].map(n=>deckSlot(faces,n)?.crc||"-").join(",");
const deckSummary=order=>{
  const widgets=order.replace(/\d/g,"").length,clocks=order.length-widgets;
  return clocks+(clocks===1?" esfera":" esferes")+" · "+widgets+(widgets===1?" giny":" ginys");
};
let deck=service.homeDraft||null,deckTimer=0,deckUntil=0,arrangeCheck=null,deckDrag=null,deckActions="",deckCategory="widgets";
let deckReported=false,wantedWidget="";
function stageWidget(code){
  if(busy||!online||!tileAvailable(code)||!taskPanel.canLeave())return;
  wantedWidget=code;changeTab("arrange");service.reveal?.();
}
function deckNotice(){
  const dirty=deckDirty();
  if(dirty===deckReported)return;
  deckReported=dirty;
  $("arrangeTab").classList.toggle("unsaved",dirty);
  $("arrangeTab").setAttribute("aria-label",dirty?"Inici, canvis pendents":"Inici");
  service.pendingHome?.(dirty);
}
async function readDeck(target){
  const legacy=/^0\.9\.0-rc(\d+)$/.exec(pairedVersion);
  if(legacy && +legacy[1]<10){target.oldLayout=true;return}
  const state=await requestStudio("K","4");
  if(state.ids!==deckIds(target.faces) || (state.pin!=="0" && !target.items.some(app=>app.id==="casa")))
    throw Error("El catàleg ha canviat. Actualitza la llista abans de continuar.");
  target.layout=state;
  service.layout?.(state);
}
function matchesDeck(state,sent){
  return !!state && state.pages===sent.order && state.face===sent.face && state.ids===sent.ids &&
    state.pin===(sent.order.includes("H")?"2":sent.pin==="0"?"0":"1");
}
function deckDirty(){return !!deck && (deck.order!==deck.base.order || deck.face!==deck.base.face)}
function deckConflict(){return !!deck && !!device?.layout && deck.base.stamp!==device.layout.stamp}
function canKeepDeck(){
  if(!deckConflict() || ![...deck.order].every(tileAvailable) || (deck.order.includes("H") && device.layout.pin==="0"))return false;
  return [...deck.order].every(code=>!MicaButtons.customFace(+code) ||
    deckSlot(deck.faces,code)?.crc===deckSlot(device.faces,code)?.crc);
}
function acceptDeck(state){
  deck={base:state,face:state.face,order:state.order,faces:device.faces};
  deckActions="";
}
function stopDeck(){
  clearTimeout(deckTimer);
  endDeckDrag();
  deckActions="";
}
function resetDeck(){
  stopDeck();deck=null;wantedWidget="";deckNotice();
  $("arrangeLibrary").hidden=true;
  $("arrangeAnnounce").textContent="";
}
function deckOpen(){return !removed && active && online && tab==="arrange" && !document.hidden}
function deckVisibility(){
  if(document.hidden)stopDeck();
  else if(deckOpen() && !busy)transact("?");
}
// A short read while the editor is in use, never a background service.
// Watch ink changes in WASM can be observed without waking the guest.
function scheduleDeckCheck(){
  clearTimeout(deckTimer);
  if(!deckOpen() || !device?.layout || deckConflict())return;
  deckUntil=Date.now()+120000;
  let observed=previewKey();
  function previewKey(){
    const g=service.preview;
    return deckVirtual && g?.homeState?[g.dial(),g.inventoryRevision(),g.homeState()&255].join("/"):"";
  }
  function schedule(){
    if(deckOpen() && !deckConflict() && (deckVirtual || Date.now()<deckUntil))
      deckTimer=setTimeout(check,deckVirtual?620:10000);
  }
  function check(){
    if(!deckOpen() || !device?.layout || deckConflict())return;
    if(deckDrag || busy || current || arrangeCheck){schedule();return}
    const key=previewKey();
    if(key && (observed===key || (service.preview.homeState()&255))){schedule();return}
    const target=device;
    arrangeCheck=requestStudio("K","4").then(state=>{
      if(!deckOpen() || target!==device || busy || deckDrag)return;
      observed=key;
      if(state.stamp===target.layout.stamp)return;
      if(state.ids!==deckIds(target.faces) || (state.pin!=="0" && !target.items.some(a=>a.id==="casa"))){
        // Inventory and layout must be from the same watch. Refresh the pair.
        transact("?");return;
      }
      target.layout=state;
      service.layout?.(state);
      renderDeck();
      if(!deckConflict())announceDeck("S’ha actualitzat l’inici des del rellotge.");
    }).catch(()=>{
      // A locked or temporarily busy watch is left alone. Every write also
      // checks the original stamp in firmware before review and at commit.
      if(deckOpen() && target===device && !busy)$("arrangeCount").textContent="Actualitza";
    }).finally(()=>{arrangeCheck=null;if(!busy)schedule()});
  }
  schedule();
}
function saveDeck(){
  if(!deckDirty() || !device?.layout || deckConflict() || busy || deckDrag)return;
  const {order,face,base}=deck;
  if(!MicaButtons.validPages(order) || !order.includes(face))return;
  const bytes=enc.encode("L1|"+base.stamp+"|"+face+"|"+order);
  transact("L","",bytes,{order,face,ids:base.ids,pin:base.pin});
}
function announceDeck(message){$("arrangeAnnounce").textContent=message}
function deckEditable(){return deck && device?.layout && !deckConflict() && !busy && online && !removed}
function canDropPage(code){return !deckClock(code) || /\d/.test(deck.order.replace(code,""))}
function deckFocus(code,selector){
  const target=[...$("arrangeList").children].find(row=>row.dataset.code===code)?.querySelector(selector);
  target?.focus({preventScroll:true});
  if(target)target.scrollIntoView({block:"nearest"});
}
function putDeckPage(code,index,focus=false){
  if(!deckEditable())return;
  const rest=deck.order.replace(code,""),name=deckName(code,deck.faces);
  if(index<0){
    if(!deck.order.includes(code) || !canDropPage(code))return;
    deck.order=rest;
    if(deck.face===code)deck.face=rest.match(/\d/)[0];
  }else{
    if(index>rest.length)return;
    const updated=rest.slice(0,index)+code+rest.slice(index);
    if(!MicaButtons.validPages(updated) || updated===deck.order)return;
    deck.order=updated;
  }
  deckActions="";
  renderDeck();
  announceDeck(index<0?name+" ja no és a l’inici.":name+", posició "+(index+1)+" de "+deck.order.length+".");
  if(focus)deckFocus(index<0?deck.face:code,".deckGrip");
}
function deckSelector(faces){
  const codes=faces?"0123456789":Object.keys(tileNames).join("");
  return [...codes].filter(c=>tileAvailable(c) && !deck.order.includes(c) && (c!=="H" || deck.base.pin!=="0") &&
    (!MicaButtons.customFace(+c) || deckSlot(deck.faces,c)));
}
function setupDeck(){
  // Keep the viewport overlays out of the Workshop size container.
  root.append($("arrangeBin"));
  $("arrangeAdd").onclick=()=>{
    if(!deckEditable())return;
    const panel=$("arrangeLibrary");
    if(panel.hidden && !deckSelector(deckCategory==="faces").length)
      deckCategory=deckSelector(true).length?"faces":"widgets";
    panel.hidden=!panel.hidden;
    renderDeckBank();
    if(!panel.hidden && $("arrangeList").getBoundingClientRect().top>innerHeight-200)
      $("arrangeTitle").scrollIntoView({block:"start"});
  };
  $("arrangeWidgets").onclick=()=>{
    deckCategory="widgets";renderDeckBank();
    if($("arrangeList").getBoundingClientRect().top>innerHeight-170)$("arrangeTitle").scrollIntoView({block:"start"});
  };
  $("arrangeFaces").onclick=()=>{deckCategory="faces";renderDeckBank()};
  $("arrangeUndo").onclick=()=>{
    if(!deckEditable())return;
    acceptDeck(device.layout);renderDeck();
    announceDeck("S’ha recuperat l’ordre del rellotge.");
  };
  $("arrangeReload").onclick=()=>{
    if(busy || !device?.layout)return;
    resetDeck();transact("?");
  };
  $("arrangeKeep").onclick=()=>{
    if(busy || !canKeepDeck())return;
    // Preserve the clock selected on the wrist unless the editor picked a
    // different one or hid the wrist selection. Saving still needs consent.
    if(deck.face===deck.base.face && deck.order.includes(device.layout.face))deck.face=device.layout.face;
    deck.base=device.layout;deck.faces=device.faces;
    renderDeck();scheduleDeckCheck();report("");
    announceDeck("Esborrany conservat. Revisa’l abans de sincronitzar.");
  };
  $("arrangeSync").onclick=saveDeck;
  $("arrange").addEventListener("pointerdown",beginDeckDrag);
  $("arrange").addEventListener("pointermove",moveDeckDrag);
  $("arrange").addEventListener("pointerup",endDeckDrag);
  $("arrange").addEventListener("pointercancel",()=>endDeckDrag());
  $("arrange").addEventListener("lostpointercapture",e=>{
    if(deckDrag?.id===e.pointerId)endDeckDrag();
  });
  $("arrange").addEventListener("keydown",e=>{
    if(e.key==="Escape"){
      e.preventDefault();e.stopPropagation();
      endDeckDrag();deckActions="";$("arrangeLibrary").hidden=true;renderDeck();
    }
  });
  document.addEventListener("visibilitychange",deckVisibility);
}
function renderDeckBank(){
  const bank=$("arrangeLibrary"),faces=deckCategory==="faces";
  $("arrangeAdd").setAttribute("aria-expanded",!bank.hidden);
  $("arrangeAdd").textContent=bank.hidden?"＋ Afegeix":"Tanca";
  if(bank.hidden)return;
  const options=deckSelector(faces);
  for(const [id,title,isFace] of [["arrangeFaces","Esferes",true],["arrangeWidgets","Ginys",false]]){
    $(id).textContent=title+" · "+deckSelector(isFace).length;
    $(id).setAttribute("aria-pressed",faces===isFace);
  }
  const choices=$("arrangeChoices");
  choices.replaceChildren();
  for(const code of options){
    const title=deckName(code,deck.faces);
    const add=button("","deckChoice",e=>{
      if(deck.order.includes(code))return;
      putDeckPage(code,deck.order.length,e.detail===0);
    });
    add.dataset.code=code;
    add.setAttribute("aria-label","Afegeix "+title);
    add.append(deckIcon(code),el("span","",title),el("span","deckPlus","+"));
    choices.append(add);
  }
  const tip=options.length?"Arrossega a la llista o toca per afegir al final.":
    faces?"Ja hi són totes. Instal·la més esferes a Crea.":"Ja hi són tots els ginys disponibles.";
  $("arrangeHelp").textContent=tip+(!faces&&deck.base.pin==="0"?" Configura Casa per afegir-ne el giny.":"");
}
function renderDeck(){
  deckNotice();
  if(tab!=="arrange")return;
  const currentLayout=device?.layout;
  $("arrangeEditor").hidden=!currentLayout;
  $("arrangeEmpty").hidden=!!currentLayout;
  $("arrangeAdd").hidden=!currentLayout;
  if(!currentLayout){
    $("arrangeEmpty").textContent=!online?(deckDirty()?"Esborrany pendent. Torna a connectar la mateixa Mica per revisar-lo.":"Connecta la Mica per Bluetooth per editar l’inici."):
      !device && !busy && !deck?"Toca Actualitza per llegir l’inici.":
      device?.oldLayout?"Actualitza el rellotge a micaOS RC10 o posterior per ordenar l’inici.":
      busy?"Llegint l’inici…":"Toca Actualitza per llegir l’inici de la Mica desbloquejada.";
    return;
  }
  if(!deck || (deckConflict() && (!deckDirty() || matchesDeck(currentLayout,{...deck.base,face:deck.face,order:deck.order}))))
    acceptDeck(currentLayout);
  if(wantedWidget && !busy && !deckConflict()){
    const code=wantedWidget;wantedWidget="";
    if(tileAvailable(code)&&!deck.order.includes(code)){
      const index=deck.order.indexOf(deck.face)+1;
      deck.order=deck.order.slice(0,index)+code+deck.order.slice(index);
    }
    deckActions=code;
    queueMicrotask(()=>{if(deckEditable())deckFocus(code,".deckGrip")});
  }
  deckNotice();
  const conflict=deckConflict(),dirty=deckDirty();
  $("arrangeConflict").hidden=!conflict;
  if(conflict){
    const names=[...currentLayout.order].map(c=>deckName(c,device.faces)).join(", ");
    const activeName=deckName(currentLayout.face,device.faces);
    $("arrangeKeep").hidden=!canKeepDeck();
    $("arrangeLatest").textContent="Ara hi ha "+names+". L’esfera activa és "+activeName+
      ". "+(canKeepDeck()?"Revisa quin ordre vols conservar.":"Hi ha una pàgina que ja no està disponible. Torna a llegir l’inici.");
    $("arrangeLibrary").hidden=true;
  }
  $("arrangeAdd").disabled=conflict;
  renderDeckBank();
  $("arrangeList").inert=conflict;
  if(conflict)$("arrangeConflict").scrollIntoView({block:"nearest"});
  $("arrangeList").replaceChildren(...[...deck.order].map(deckRow));
  $("arrangeUndo").hidden=!dirty || conflict;
  $("arrangeSync").disabled=!dirty || conflict;
  $("arrangeCount").textContent=conflict?"Revisa els canvis":dirty?"Canvis pendents":deckSummary(deck.order);
  $("arrangeHint").textContent=(deckVirtual?"Els canvis s’apliquen al rellotge virtual.":"Confirma els canvis al canell.")+
    " Treure una pàgina de l’inici conserva l’app i les dades. Sempre hi ha d’haver una esfera.";
}
// Small static illustrations, not a second renderer. All downloaded labels
// are text nodes and every path below is a constant of the editor.
function deckIcon(code){
  const paths={
    D:"M9 10h22v21H9zM9 16h22M15 7v6M25 7v6M15 22h3M23 22h2M15 26h3",
    W:"M20 5v4M20 31v4M5 20h4M31 20h4M9 9l3 3M28 28l3 3M9 31l3-3M28 12l3-3M20 13a7 7 0 1 1 0 14 7 7 0 1 1 0-14",
    A:"M12 18a8 8 0 0 1 16 0c0 5 3 6 3 9H9c0-3 3-4 3-9M17 31q3 4 6 0M20 7v3",
    L:"M7 18v4M12 13v14M17 8v24M22 16v8M27 11v18M32 17v6",
    R:"M20 9a11 11 0 1 1 0 22 11 11 0 1 1 0-22M20 13v7l5 3M8 12l4-4M28 8l4 4",
    B:"M8 14h22v13H8zM33 18v5M12 18v5M16 18v5M20 18v5",
    V:"M16 12a4 4 0 1 1 8 0v7a4 4 0 1 1-8 0zM11 19a9 9 0 0 0 18 0M20 28v5",
    P:"M16 13c-12-2-12 21 3 19h2c15 2 15-21 3-19l-4 1zM20 14V8m0 4 5-5m-5 5-5-5m-2 16q0-4 3-5",
    T:"M9 10h22v22H9zM15 20l4 4 7-8",
    H:"M8 18 20 8l12 10M11 17v14h6v-8h6v8h6V17",
    0:"M13 21v-4h3v-3h8v3h3v4M11 21h2v5h14v-5h2M17 20v1M23 20v1M15 26v2M25 26v2",
    1:"M31 11a14 14 0 1 1-7-5M20 13v6l7-1",
    2:"M20 6v3M20 31v3M6 20h3M31 20h3M13 14l7 6 10-7M20 20v1",
    3:"M10 12h5m5 0h2m4 0h4M10 17h1m4 0h5m5 0h5M10 23h6m4 0h2m4 0h4M10 28h6m4 0h4m4 0h2",
    8:"M13 10h3v7M23 10h5v7h-5zM12 23h5v6h-5zM22 23v3h6m-2-3v7",
    9:"M20 6a14 14 0 1 1-9 3M20 11a9 9 0 1 1-8 13M20 16a4 4 0 1 1 0 8"
  };
  const tones={D:"#cdb2ff",W:"#ffd785",A:"#adc8ff",L:"#ffaba0",R:"#ffcb87",B:"#86e8bd",V:"#8bebcc",H:"#a8c7fa",P:"#ffa694",T:"#9fe5d4"};
  const icon=document.createElementNS("http://www.w3.org/2000/svg","svg");
  const path=document.createElementNS(icon.namespaceURI,"path");
  icon.setAttribute("viewBox","0 0 40 40");icon.setAttribute("aria-hidden","true");
  icon.style.color=tones[code]||accents[deckSlot(deck.faces,code)?.tint??(+code%5)];
  path.setAttribute("d",paths[code]||"M20 7a13 13 0 1 1 0 26 13 13 0 1 1 0-26M20 13v7l6 3");
  icon.append(path);return icon;
}
function deckRow(code,index){
  const name=deckName(code,deck.faces),isFace=deckClock(code),selected=deck.face===code;
  const row=el("li","deckRow");
  row.dataset.code=code;
  const grip=button("","deckGrip",()=>{
    if(!deckEditable())return;
    deckActions=deckActions===code?"":code;
    renderDeck();deckFocus(code,".deckGrip");
  });
  grip.append(el("i"));
  grip.setAttribute("aria-label","Mou "+name+", posició "+(index+1)+" de "+deck.order.length);
  grip.setAttribute("aria-expanded",code===deckActions);
  grip.title="Arrossega o toca per moure";
  grip.onkeydown=e=>{
    const i={ArrowUp:index-1,ArrowDown:index+1,Home:0,End:deck.order.length-1}[e.key];
    if(i===undefined)return;
    e.preventDefault();e.stopPropagation();
    if(i>=0 && i<deck.order.length)putDeckPage(code,i,true);
  };
  const info=isFace?button("","deckPage",e=>{
    if(!deckEditable() || selected)return;
    deck.face=code;deckActions="";renderDeck();announceDeck("Esfera activa, "+name);
    if(!e.detail)deckFocus(code,".deckPage");
  }):el("div","deckPage");
  const title=el("span","deckTitle");
  title.append(el("b","",name),el("small","",selected?"Esfera activa":isFace?"Esfera":"Giny"));
  info.append(deckIcon(code),title);
  if(isFace){
    info.setAttribute("aria-pressed",selected);
    info.setAttribute("aria-label",selected?name+", esfera activa":"Activa "+name);
    const tick=el("span","deckTick",selected?"✓":"");
    tick.setAttribute("aria-hidden","true");info.append(tick);
  }
  const hide=button("−","deckHide",e=>putDeckPage(code,-1,!e.detail));
  hide.disabled=!canDropPage(code);
  hide.title=hide.disabled?"Cal conservar una esfera":"Treu "+name+" de l’inici";
  hide.setAttribute("aria-label",hide.title);
  row.append(grip,info,hide);
  if(deckActions===code){
    const controls=el("div","deckMove");
    for(const [label,dest] of [["Primera",0],["Abans",index-1],["Després",index+1],["Última",deck.order.length-1]]){
      const step=button(label,"",()=>putDeckPage(code,dest,true));
      step.disabled=dest===index||dest<0||dest>=deck.order.length;controls.append(step);
    }
    row.append(controls);
  }
  return row;
}
// Pointer capture also works in WKWebView and Android WebView. Only handles
// and library cards own touch gestures. Elsewhere the user can scroll freely.
function beginDeckDrag(e){
  if(e.button!==0 || !e.isPrimary || deckDrag || !deckEditable())return;
  const handle=e.target.closest(".deckGrip,.deckChoice") ||
    (e.pointerType==="mouse" && e.target.closest(".deckPage"));
  if(!handle)return;
  const row=handle.closest("[data-code]");
  const code=row.dataset.code,added=row.classList.contains("deckChoice");
  deckUntil=Date.now()+120000;
  deckDrag={handle,row,code,added,id:e.pointerId,x:e.clientX,y:e.clientY,startX:e.clientX,startY:e.clientY,at:null};
  handle.setPointerCapture(e.pointerId);
}
function moveDeckDrag(e){
  const drag=deckDrag;
  if(!drag || drag.id!==e.pointerId)return;
  drag.x=e.clientX;drag.y=e.clientY;
  if(drag.ghost)return;
  if(Math.hypot(drag.x-drag.startX,drag.y-drag.startY)<6)return;
  drag.ghost=el("div","deckGhost",deckName(drag.code,deck.faces));
  drag.ghost.setAttribute("aria-hidden","true");drag.ghost.prepend(deckIcon(drag.code));
  drag.row.classList.add("deckSource");root.append(drag.ghost);
  const bin=$("arrangeBin");
  bin.hidden=drag.added || !canDropPage(drag.code);
  applyDeckDrag();
}
function deckHit(drag){
  const list=$("arrangeList"),rect=list.getBoundingClientRect(),bin=$("arrangeBin");
  const {x,y}=drag,over=r=>x>=r.left && x<=r.right && y>=r.top && y<=r.bottom;
  const remove=!bin.hidden && over(bin.getBoundingClientRect());
  bin.classList.toggle("over",remove);
  const rows=[...list.children].filter(row=>row!==drag.row);
  let at=null;
  if(remove)at=-1;
  else if(x>=rect.left-16 && x<=rect.right+16 && y>=rect.top-10 && y<=rect.bottom+14){
    at=rows.findIndex(row=>{const r=row.getBoundingClientRect();return y<r.top+r.height/2});
    if(at===-1)at=rows.length;
  }
  if(at!==drag.at){
    drag.marker?.classList.remove("deckBefore","deckAfter");
    drag.at=at;drag.marker=null;
    if(at!==null && at>=0 && rows.length){
      drag.marker=rows[at]||rows[rows.length-1];
      drag.marker.classList.add(rows[at]?"deckBefore":"deckAfter");
    }
  }
  return at;
}
function applyDeckDrag(){
  const drag=deckDrag;
  if(!drag?.ghost)return;
  const list=$("arrangeList").getBoundingClientRect();
  const x=Math.max(0,Math.min(innerWidth-drag.ghost.offsetWidth,drag.x-32));
  const y=Math.max(0,Math.min(innerHeight-drag.ghost.offsetHeight,drag.y-51));
  drag.ghost.style.transform="translate3d("+x+"px,"+y+"px,0)";
  const bin=$("arrangeBin");
  if(!bin.hidden)bin.style.left=(list.left+list.width/2)+"px";
  const at=deckHit(drag);
  if(at!==-1){
    const delta=drag.y<62?Math.min(0,drag.y-62):Math.max(0,drag.y-innerHeight+62);
    if(delta && (delta<0?list.top<75:list.bottom>innerHeight-62))
      window.scrollBy(0,Math.max(-18,Math.min(18,delta*.3)));
  }
  drag.frame=requestAnimationFrame(applyDeckDrag);
}
function endDeckDrag(e){
  const drag=deckDrag;
  if(!drag || (e && e.pointerId!==drag.id))return;
  deckDrag=null;
  if(drag.handle.hasPointerCapture?.(drag.id))drag.handle.releasePointerCapture(drag.id);
  if(!drag.ghost)return;
  cancelAnimationFrame(drag.frame);
  let at=null;
  if(e){
    drag.x=e.clientX;drag.y=e.clientY;at=deckHit(drag);
    // Drop and pointerup may still synthesize a click on the original node.
    const consume=click=>{click.preventDefault();click.stopImmediatePropagation()};
    drag.handle.addEventListener("click",consume,{once:true,capture:true});
    setTimeout(()=>drag.handle.removeEventListener("click",consume,true),300);
  }
  drag.ghost.remove();drag.row.classList.remove("deckSource");
  drag.marker?.classList.remove("deckBefore","deckAfter");
  $("arrangeBin").hidden=true;
  if(at!==null)putDeckPage(drag.code,at);
}
