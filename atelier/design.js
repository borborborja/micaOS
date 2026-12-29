// Source remains editable on the creator's machine. The wrist only gets
// a verified display list and a bounded table of actions.
const examples=/*DESIGNS*/;
let design=null,designTick=0,designStart=0,sourceTimer=0,designPrevious="",designDirty=false,designLoaded=false;
const designGuest=service.preview;
const designCanvas=$("designPreview");
let layerEditor=null,displayDock=null;
function syncDisplay(editing=false) {
  displayDock?.update(active && !removed && tab==="designs" && !!design,
                       busy && !reading,design?.title,editing);
}
/*VISUAL*/
const designNow=()=>Math.floor(performance.now());
function previewLoad(data){
  const g=designGuest;
  const ptr=g.previewBuffer();
  new Uint8Array(g.memory.buffer,ptr,data.size).set(data.bytes);
  designStart=designNow();
  if(!g.previewStart(data.size,designStart))throw Error("El firmware ha rebutjat el disseny.");
}
function previewDraw(canvas,page=-1,thumb=false){
  const g=designGuest;
  const editing=!thumb && layerEditor?.active;
  const now=editing?designStart:designNow();
  const elapsed=Math.floor((now-designStart)/1000);
  const base=thumb?36480:Math.floor($("designHour").valueAsNumber/1000);
  const seconds=((Number.isFinite(base)?base:36480)+17+elapsed)%86400;
  const battery=thumb?73:Math.min(100,Math.max(-1,Math.trunc(+$("designPower").value)));
  const flags=thumb?2:Number($("designSaver").checked)+2*Number($("designWeather").checked);
  const ptr=g.previewFrame(now,editing?layerEditor.page:page,seconds,battery,flags);
  if(!ptr)throw Error("No s’ha pogut dibuixar aquesta pantalla.");
  const view=new Uint8ClampedArray(g.memory.buffer,ptr,466*466*4);
  canvas.getContext("2d").putImageData(new ImageData(view,466,466),0,0);
  if(!thumb)$("designPage").value=String(g.previewPage());
  if(editing)layerEditor.mark();
}
function previewTick(){
  syncDisplay();
  clearTimeout(designTick);
  if(!active||removed||!designGuest||!design||tab!=="designs"||document.hidden)return;
  try{
    previewDraw(designCanvas);
    const timed=design.source.screens?.[designGuest.previewPage()]?.after;
    if(!layerEditor?.active&&(design.seconds||timed)&&!(design.kind==="face"&&designGuest.previewPage()))
      designTick=setTimeout(previewTick,1000-(designNow()-designStart)%1000+5);
  }catch(e){issueDesign(e)}
}
function openDesign(){
  if(!designLoaded){
    designLoaded=true;
    for(const source of examples){
      const sample=MicaDesign.compile(source);
      const b=button("","",()=>importDesign(source));
      b.dataset.design=sample.id;b.setAttribute("aria-label","Plantilla · "+sample.title);
      if(designGuest){
        const canvas=el("canvas");
        canvas.width=canvas.height=466;canvas.setAttribute("aria-hidden","true");
        previewLoad(sample);
        previewDraw(canvas,0,true);b.append(canvas);
      }
      b.append(el("span","",sample.title),el("small","",sample.kind==="face"?"Esfera":"App"));
      $("designSamples").append(b);
    }
    $("designDisplay").hidden=!designGuest;
    if(!$("designSource").value)importDesign(examples[0]);
  }else if(designGuest&&design){
    // Catalogue previews share this isolated renderer, never the source.
    previewLoad(design);
  }
  previewTick();
}
function updateDesignActions(){
  const target=$("designInstall"),save=$("designSave");
  target.disabled=save.disabled=!design;
  if(!design){
    target.textContent="Instal·la";$("designStatus").textContent="Revisa el codi per poder instal·lar o exportar.";
    return;
  }
  const face=design.kind==="face",list=(face?device?.faces:device?.items)||[];
  const item=list.find(x=>x.id===design.id),same=item?.crc===design.crc;
  const conflict=item&&!same&&item.revision>=design.revision;
  const full=!item&&list.length>=(face?4:8);
  const installed=same&&(!face||item.active);
  save.disabled=!!layerEditor?.blocked;
  if(store&&!service.web){
    target.disabled=save.disabled;
    target.textContent="Revisa al catàleg";
    target.onclick=()=>{if(design&&!layerEditor?.blocked)store.enter(design)};
    $("designStatus").textContent="Revisa la versió i l’espai al Catàleg abans d’enviar el disseny.";
    return;
  }
  target.disabled=save.disabled||!device?.ready||!!conflict||!!full||!!installed;
  target.textContent=installed?(face?"Esfera activa":"Instal·lada"):same?"Activa":item?"Actualitza":face?"Instal·la i activa":"Instal·la";
  target.onclick=()=>{
    if(!design || busy||layerEditor?.blocked)return;
    if(same)transact("S",hex(item.slot,1)+item.crc);
    else transact(face?"F":"A","",design.bytes);
  };
  $("designStatus").textContent=conflict?"Ja hi ha la versió "+item.revision+". Augmenta la versió o canvia l’identificador.":
    full?"Allibera una plaça abans d’instal·lar.":!device?.ready?"Connecta la Mica per enviar-li el disseny.":
    item&&!face&&!same?"En actualitzar es reinicien les dades de l’app. Confirma el canvi al rellotge.":
    installed?"Ja tens aquesta versió al rellotge.":"Comprova el codi "+design.crc+" i confirma el canvi al rellotge.";
}
function renderDesigns(){
  const list=$("faceShelf");list.replaceChildren();
  $("faceCapacity").textContent=device?.ready?device.faces.length+" / 4":"";
  if(device)for(let i=10;i<14;i++)if(device.damage&(1<<i))failedSlot(i,list);
  for(const item of device?.faces||[]){
    const card=row(item.title,item.active?"Activa":item.id,"v"+item.revision+" · "+format(item.size),tile(item));
    if(!item.active)card.add("Activa",()=>transact("S",hex(item.slot,1)+item.crc));
    card.add("Retira",()=>discard(item),"danger");
    list.append(card.card);
  }
  if(!list.children.length)list.append(el("p","empty",device?.ready?"Prova una plantilla i instal·la la primera esfera.":"Connecta la Mica per consultar-ne les esferes."));
  updateDesignActions();
}
function issueDesign(e){
  clearTimeout(designTick);
  design=null;syncDisplay();
  layerEditor?.sync();
  $("designIssue").classList.add("problem");
  $("designIssue").textContent=e.message||"Revisa el codi MICA2.";
  $("designBytes").textContent="Revisa el codi";
  designCanvas.getContext("2d").clearRect(0,0,466,466);
  $("designHit").textContent="";
  updateDesignActions();
}
function editDesign(change){
  layerEditor?.reset();
  try{
    clearTimeout(sourceTimer);
    const value=MicaDesign.read($("designSource").value);
    change(value);
    const raw=JSON.stringify(value,null,2);
    // Keep dense source under the same 64 KiB limit as the file loader.
    $("designSource").value=enc.encode(raw).length<=MicaDesign.maxSource?raw:JSON.stringify(value);
    designDirty=true;
    compileDesign(false);
  }catch(e){issueDesign(e)}
}
function compileDesign(sync=true){
  clearTimeout(sourceTimer);clearTimeout(designTick);
  try{
    const info=MicaDesign.compile($("designSource").value);
    const src=info.source,face=info.kind==="face";
    if(designGuest)previewLoad(info);
    design=info;
    $("designKind").textContent=face?"Esfera · MICA2":"App · MICA2";
    $("designBytes").textContent=format(info.size)+" / 12 KiB";
    if(sync){
      $("designTitle").value=info.title;$("designId").value=info.id;$("designVersion").value=String(info.revision);
      const list=$("designPalette");list.replaceChildren();
      for(const [name,hex] of Object.entries(src.palette||{})){
        const control=el("label","",name),color=el("input");
        color.type="color";color.value=hex;
        color.oninput=()=>editDesign(obj=>{if(obj.palette)obj.palette[name]=color.value});
        control.append(color);list.append(control);
      }
    }
    for(const b of $("designSamples").children)b.setAttribute("aria-pressed",b.dataset.design===info.id);
    const page=$("designPage");
    page.replaceChildren(...Array.from({length:info.pages},(_,i)=>new Option(face?(i?"Repòs":"Activa"):src.screens[i].id,String(i))));
    page.disabled=info.pages<=1;
    $("designHit").textContent=info.targets?"Toca la vista per provar les accions.":"Vista sense accions tàctils.";
    $("designIssue").classList.remove("problem");
    $("designIssue").textContent=info.layers+" capes · "+info.targets+" zones tàctils · "+
      (info.seconds?"Segons en pantalla activa. Augmenta el consum.":"Sense refresc per segons.")+
      (info.warnings.length?" "+info.warnings.join(". ")+".":"");
    layerEditor?.sync();updateDesignActions();syncDisplay(true);previewTick();
  }catch(e){issueDesign(e)}
}
function importDesign(source){
  if(tab!=="designs")changeTab("designs");
  if(designDirty && $("designSource").value!==source){
    designPrevious=$("designSource").value;
    $("designRestore").hidden=false;
  }
  layerEditor?.reset();
  designDirty=false;
  $("designSource").value=source;
  compileDesign();
  $("designAdvanced").open=!design;
}
function setupDesigns(){
  for(const [key,field] of [["designTitle","title"],["designId","id"],["designVersion","version"]])
    $(key).oninput=()=>editDesign(o=>o[field]=field==="version"?Number($(key).value):$(key).value);
  $("designSource").oninput=()=>{
    layerEditor?.reset();
    designDirty=true;design=null;clearTimeout(sourceTimer);clearTimeout(designTick);
    $("designSave").disabled=$("designInstall").disabled=true;
    sourceTimer=setTimeout(()=>{if(!removed)compileDesign()},170);
  };
  $("designUndo").onclick=()=>{
    const source=designPrevious;designPrevious="";$("designRestore").hidden=true;
    importDesign(source);designDirty=true;
  };
  $("designImport").onclick=()=>$("designFile").click();
  $("designFile").onchange=async e=>{
    const f=e.target.files[0];e.target.value="";
    if(!f||busy)return;
    try{
      if(f.size>MicaDesign.maxSource)throw Error("El fitxer supera els 64 KiB.");
      const source=text.decode(await f.arrayBuffer());
      if(!removed&&!busy)importDesign(source);
    }catch(error){report(error.message,true)}
  };
  $("designSave").onclick=async()=>{
    try{
      const source=$("designSource").value,info=MicaDesign.compile(source);
      const name=info.id+(info.kind==="face"?".micaface":".micaapp");
      if(service.exportDesign)await service.exportDesign(name,base64(enc.encode(source)));
      else {
        const a=el("a");
        a.href=URL.createObjectURL(new Blob([source],{type:"application/json"}));
        a.download=name;a.click();setTimeout(()=>URL.revokeObjectURL(a.href),30000);
      }
      if(!removed)report("Fitxer preparat · "+name);
    }catch(e){report(e.message,true)}
  };
  $("designReset").onclick=()=>compileDesign();
  for(const key of ["designPower","designHour","designSaver","designWeather"])$(key).oninput=previewTick;
  $("designPage").onchange=()=>{
    if(!design||!designGuest)return;
    syncDisplay(true);
    const page=Number($("designPage").value);
    if(layerEditor?.active)layerEditor.select(page);
    previewDraw(designCanvas,page);previewTick();
  };
  designCanvas.onclick=e=>{
    if(!design||!designGuest)return;
    if(layerEditor?.active)return;
    const rect=e.currentTarget.getBoundingClientRect();
    const x=e.detail?Math.floor((e.clientX-rect.left)*466/rect.width):233;
    const y=e.detail?Math.floor((e.clientY-rect.top)*466/rect.height):233;
    if(Math.hypot(x-233,y-233)>233)return;
    const action=designGuest.previewTap(x,y,designNow());
    const route=["","Sortir de l’app","Assistent","Avui","Rellotges","Temps","Casa","Menú"];
    if(action===8){
      const id=new Uint8Array(designGuest.memory.buffer,designGuest.previewApp(),13);
      route.push("App · "+text.decode(id.subarray(0,id.indexOf(0))));
    }
    $("designHit").textContent=action>0?"Drecera de prova · "+route[action]:action<0?"Sense acció · "+x+", "+y:"Toc aplicat · "+x+", "+y;
    previewTick();
  };
  designCanvas.onkeydown=e=>{if(e.key==="Enter"||e.key===" "){e.preventDefault();e.currentTarget.click()}};
}
