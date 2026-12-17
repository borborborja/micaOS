// Optional visual layer editor. This file ships in Mica Web and the demo,
// never in the watch portal. All edits still pass through the MICA2 compiler.
if(designGuest)layerEditor=(()=>{
  let active=false,page=0,index=0,drag=null,animation=0;
  const previous=[];
  const canvas=designCanvas,fields=root.querySelector(".designFields");
  const frame=el("div"),marker=el("i"),toolbar=el("div","layerToolbar");
  frame.id="layerFrame";marker.id="layerMarker";marker.hidden=true;
  marker.setAttribute("aria-hidden","true");canvas.before(frame);frame.append(canvas,marker);
  displayDock=service.dock?.(frame);
  const edit=button("Edita les capes","ghost",()=>toggle(!active));
  const undo=button("Desfés","link",restore);
  edit.id="layerEdit";edit.setAttribute("aria-pressed","false");
  undo.id="layerUndo";undo.hidden=true;
  toolbar.append(edit,undo);fields.parentElement.before(toolbar);
  const panel=el("div");panel.hidden=true;panel.id="layerInspector";
  fields.after(panel);
  const names={text:"Text",rect:"Rectangle",circle:"Disc",line:"Línia",ticks:"Marques",arc:"Arc",
    hand:"Agulla",bar:"Progrés",image:"Imatge",pet:"Mascota",weather:"Temps"};
  const labels={x:"X",y:"Y",text:"Contingut",font:"Font",align:"Alineació",size:"Mida",width:"Amplada",
    opacity:"Opacitat %",when:"Mostra si",fill:"Color",w:"Amplada",h:"Alçada",r:"Radi",stroke:"Gruix",
    count:"Marques",start:"Inici °",sweep:"Arc °",x2:"X final",y2:"Y final",length:"Longitud",angle:"Angle °",
    tail:"Cua",radius:"Cantonades",source:"Recurs",scale:"Escala",value:"Valor",max:"Màxim"};
  const props={text:["text","font","align","size","width"],rect:["w","h","radius"],circle:["r"],
    line:["x2","y2","stroke"],ticks:["r","length","count","stroke","start","sweep"],
    arc:["r","stroke","start","sweep"],hand:["length","angle","stroke","tail"],
    bar:["w","h","value","max","radius"],image:["source","scale"],pet:["scale"],weather:["scale"]};
  const defaults={x:233,y:233,opacity:100,when:1,stroke:2,start:0,sweep:360,radius:0,tail:0,
    font:"sans",align:"center",size:24,width:400,scale:1,max:100,fill:"#ffffff"};
  const select=el("select"),addType=el("select"),primary=el("div","layerProps"),more=el("details");
  const details=el("div","layerProps"),help=el("p","tip");
  more.append(el("summary","","Més propietats"),details);
  const back=button("Enrere","",()=>reorder(-1)),front=button("Endavant","",()=>reorder(1));
  const duplicate=button("Duplica","",()=>insert({...current()})),del=button("Elimina","danger",()=>{
    if(list().length>1)commit(obj=>list(obj).splice(index,1),Math.max(0,index-1));
  });
  const add=button("Afegeix","",addLayer);
  select.id="layerPicker";addType.id="layerType";add.id="layerAdd";help.id="layerHelp";
  help.setAttribute("role","status");
  const field=(title,input,wide=false)=>{
    const label=el("label",wide?"layerWide":"",title);label.append(input);return label;
  };
  const order=el("div","layerOrder"),footer=el("div","layerAdd");
  order.append(back,front,duplicate,del);footer.append(field("Capa nova",addType),add);
  panel.append(field("Capa seleccionada",select),primary,more,help,order,footer);
  const list=(src=design.source)=>src.kind==="face"?(page?src.ambient:src.layers):src.screens[page].layers;
  const current=()=>list()[index];
  const movable=n=>[n.x,n.y,...(n.type==="line"?[n.x2,n.y2]:[])].every(v=>v==null||typeof v==="number");
  const newLayer=type=>{
    const preset={text:{text:"{time}",size:44},rect:{w:150,h:60,radius:16},circle:{r:24},
      line:{x:150,x2:316,y2:233,stroke:4},ticks:{r:207,length:12,count:12,stroke:3},
      arc:{r:192,sweep:180,stroke:6},hand:{length:126,angle:"hour * 30 + minute / 2",stroke:6},
      bar:{w:154,h:10,value:"battery",radius:5},image:{source:Object.keys(design.source.images||{})[0]},
      pet:{scale:2},weather:{scale:1}};
    return {type,x:233,y:233,...(!["image","pet","weather"].includes(type)?{fill:"accent"}:{}),...preset[type]};
  };
  function addLayer(){
    if(addType.value)insert(newLayer(addType.value));
  }
  function insert(layer){
    commit(obj=>list(obj).splice(index+1,0,layer),index+1);
  }
  function reorder(by){
    const target=index+by;
    if(target>=0&&target<list().length)commit(obj=>{
      const all=list(obj);
      [all[index],all[target]]=[all[target],all[index]];
    },target);
  }
  function message(text="",bad=false){
    help.textContent=text;help.classList.toggle("problem",bad);
  }
  function changeSource(source,at){
    index=at;$("designSource").value=source;designDirty=true;compileDesign();
  }
  function sourceOf(obj){
    const long=JSON.stringify(obj,null,2);
    return enc.encode(long).length<=MicaDesign.maxSource?long:JSON.stringify(obj);
  }
  function commit(change,at=index){
    if(!active||!design||busy||drag)return;
    const source=$("designSource").value;
    try{
      const obj=MicaDesign.read(source);
      change(obj);
      const next=sourceOf(obj);
      MicaDesign.compile(next);
      if(JSON.stringify(obj)===JSON.stringify(design.source))return;
      previous.push({source,index,page});
      if(previous.length>16)previous.shift();
      changeSource(next,at);
    }catch(error){
      sync();previewTick();
      message("S’ha conservat la capa anterior. "+error.message,true);
    }
  }
  function restore(){
    if(!active||!previous.length||busy||drag)return;
    const entry=previous.pop();
    page=entry.page;changeSource(entry.source,entry.index);
  }
  function selectPage(target){
    index=0;page=target;sync();
  }
  function toggle(value){
    cancelDrag();active=!!value&&!!design;
    syncDisplay(true);
    page=active?Number($("designPage").value):0;
    index=0;sync();
    if(design){
      if(!active){
        previewLoad(design);
        $("designHit").textContent=design.targets?"Toca la vista per provar les accions.":"Vista sense accions tàctils.";
      }
      previewTick();
    }
  }
  function reset(){
    cancelDrag();previous.length=0;active=false;page=index=0;
    sync();
  }
  function property(name){
    const n=current(),style=design.source.styles?.[n.style];
    const value=n[name]??style?.[name]??defaults[name]??"";
    const choices={font:["sans","bold","digits","pixel","dots","segment"],align:["left","center","right"],
      source:Object.keys(design.source.images||{})}[name];
    const input=el(choices?"select":"input");
    input.id="layer-"+name;input.autocomplete="off";input.spellcheck=false;
    if(choices)for(const opt of choices)input.append(new Option(opt,opt));
    else{
      input.type="text";input.maxLength=name==="text"?256:160;
      if(name==="count")input.inputMode="numeric";
    }
    input.value=String(value);
    input.onchange=()=>{
      const v=input.value;
      commit(obj=>{
        const target=list(obj)[index];
        if(!v&&name!=="text")delete target[name];
        else if(choices||name==="text"||name==="fill")target[name]=v;
        else target[name]=/^-?\d+(\.\d{1,3})?$/.test(v.trim())?Number(v):v;
      });
    };
    input.onkeydown=e=>{
      if(e.key==="Enter"&&!choices){e.preventDefault();input.blur()}
      if(e.key==="Escape"){input.value=String(value);input.blur()}
    };
    return field(labels[name],input,["source","text","fill","when"].includes(name));
  }
  function sync(){
    if(!design)active=false;
    edit.disabled=!design;
    edit.textContent=active?"Prova el disseny":"Edita les capes";
    edit.setAttribute("aria-pressed",String(active));
    undo.hidden=panel.hidden=!active;undo.disabled=!previous.length;
    fields.hidden=active;
    marker.hidden=true;frame.classList.remove("movable");
    if(!active)return;
    page=Math.min(design.pages-1,Math.max(0,page));
    const layers=list(),dim=design.kind==="face"&&page===1;
    index=Math.max(0,Math.min(index,layers.length-1));
    select.replaceChildren(...layers.map((n,i)=>new Option((i+1)+" · "+names[n.type]+(n.text?" · "+n.text.slice(0,26):""),String(i))));
    select.value=String(index);
    const kind=current().type,all=props[kind],move=movable(current());
    frame.classList.toggle("movable",move);
    const keep=addType.value,types=Object.keys(names).filter(type=>
      (!dim||["arc","line","hand","ticks","text"].includes(type))&&(type!=="image"||Object.keys(design.source.images||{}).length));
    addType.replaceChildren(...types.map(t=>new Option(names[t],t)));
    if(types.includes(keep))addType.value=keep;
    const extras=["image","weather","pet"].includes(kind)?[]:["fill"];
    primary.replaceChildren(...["x","y",...all.slice(0,2)].map(property));
    details.replaceChildren(...[...all.slice(2),...extras,"opacity","when"].map(property));
    back.disabled=index===0;front.disabled=index===layers.length-1;
    del.disabled=layers.length===1;
    add.disabled=duplicate.disabled=layers.length>=(dim?10:48);
    message(move?"Mou la capa arrossegant el dit. Les zones de toc es configuren a part al JSON.":
      "Les coordenades amb fórmula es canvien als camps. Per arrossegar, escriu valors numèrics.");
  }
  function mark(){
    if(!active||!design)return;
    const x=designGuest.previewLayer(index,0),y=designGuest.previewLayer(index,1);
    const visible=!!designGuest.previewLayer(index,2);
    marker.hidden=Math.hypot(x-233,y-233)>233;
    marker.style.left=(x*100/466)+"%";marker.style.top=(y*100/466)+"%";
    $("designHit").textContent="X "+x+" · Y "+y+(visible?"":" · Capa oculta");
  }
  select.onchange=()=>{index=Number(select.value);sync();mark()};
function translate(layer,dx,dy){
    layer.x=Math.round((layer.x??233)+dx);
    layer.y=Math.round((layer.y??233)+dy);
    if(layer.type==="line"){
      layer.x2=Math.round(layer.x2+dx);layer.y2=Math.round(layer.y2+dy);
    }
  }
  function position(e){
    const rect=canvas.getBoundingClientRect();
    const snap=(n,side,origin)=>{
      const moved=(origin??233)+Math.round((n-side)*466/rect.width);
      return Math.max(0,Math.min(465,Math.abs(moved-233)<3?233:moved))-(origin??233);
    };
    drag.dx=snap(e.clientX,drag.x,current().x);
    drag.dy=snap(e.clientY,drag.y,current().y);
  }
  function animateDrag(){
    animation=0;
    if(!drag||removed||!active||!design)return;
    const moved={...current()};
    translate(moved,drag.dx,drag.dy);
    list(drag.copy)[index]=moved;
    try{
      // This is a throwaway preview. The source and transfer payload change
      // together in commit(), only after a completed pointer gesture.
      previewLoad(MicaDesign.compile(drag.copy));
      previewDraw(canvas,page);
      $("layer-x").value=moved.x;$("layer-y").value=moved.y;
    }catch(error){cancelDrag();sync();previewTick();message(error.message,true)}
  }
  function cancelDrag(){
    if(!drag)return;
    cancelAnimationFrame(animation);animation=0;drag=null;
    frame.classList.remove("moving");
    if(design&&!removed)previewLoad(design);
    updateDesignActions();
  }
  canvas.onpointerdown=e=>{
    if(!active||!design||drag||busy||!e.isPrimary||e.button!==0||!movable(current()))return;
    e.preventDefault();
    canvas.focus({preventScroll:true});canvas.setPointerCapture(e.pointerId);
    drag={x:e.clientX,y:e.clientY,id:e.pointerId,dx:0,dy:0,copy:MicaDesign.read($("designSource").value)};
    frame.classList.add("moving");updateDesignActions();
  };
  canvas.onpointermove=e=>{
    if(drag&&drag.id===e.pointerId){
      position(e);
      if(!animation)animation=requestAnimationFrame(animateDrag);
    }
  };
  canvas.onpointerup=e=>{
    if(!drag||drag.id!==e.pointerId)return;
    position(e);
    const {dx,dy}=drag;cancelDrag();
    if(dx||dy)commit(obj=>translate(list(obj)[index],dx,dy));
    else {sync();previewTick()}
  };
  canvas.onlostpointercapture=canvas.onpointercancel=e=>{
    if(drag&&drag.id===e.pointerId){cancelDrag();sync();previewTick()}
  };
  canvas.addEventListener("keydown",e=>{
    if(!active||!design||!movable(current()))return;
    if(e.key==="Escape"){cancelDrag();sync();previewTick();return}
    const delta={ArrowLeft:[-1,0],ArrowRight:[1,0],ArrowDown:[0,1],ArrowUp:[0,-1]}[e.key];
    if(Array.isArray(delta)){
      e.preventDefault();
      const step=e.shiftKey?10:1;
      commit(obj=>translate(list(obj)[index],delta[0]*step,delta[1]*step));
    }
  });
  return {sync,reset,select:selectPage,mark,get active(){return active},get page(){return page},get blocked(){return !!drag}};
})();
