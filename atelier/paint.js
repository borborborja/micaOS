// Work on a private 4-bit copy. A stroke can apply to one frame, a sequence
// or the complete animation without adding a single byte to the watch file.
let painting=false;
function setupPainter(){
  const lab=$("paintLab"),grid=$("paintCanvas"),clip=$("paintClip"),palette=$("paintPalette");
  const ctx=grid.getContext("2d");
  let bytes,index=0,row=0,pointers=[],undo=[],redo=[],ink=13,mirror=false,sample=false,zoom=false;
  let stroke=null,cursor=null,clearUntil=0,pan=false;
  const count=()=>row===9?16:offsets[row+1]-offsets[row];
  const validate=(v,n)=>Math.max(0,Math.min(v,n-1));
  const color=id=>webColor(bytes.subarray(32+id*3,35+id*3));
  function pixel(frame,x,y){
    const value=bytes[80+frame*702+y*18+(x>>1)];
    return x%2 ? value&15 : value>>4;
  }
  function dot(frame,x,y){
    if(x<0||x>=36||y<0||y>=39)return;
    const pos=80+frame*702+y*18+(x>>1);
    bytes[pos]=x%2?(bytes[pos]&240)|ink:(bytes[pos]&15)|(ink<<4);
  }
  function render(){
    ctx.clearRect(0,0,432,468);
    const colors=Array.from({length:16},(_,i)=>color(i));
    for(let y=0;y<39;y++)for(let x=0;x<36;x++){
      const n=pixel(index,x,y);
      ctx.fillStyle=n?colors[n]:(x+y)%2?"#273034":"#303a3e";
      ctx.fillRect(x*12,y*12,12,12);
    }
    ctx.lineWidth=1;ctx.beginPath();
    for(let x=0;x<36;x++){ctx.moveTo(x*12+.5,0);ctx.lineTo(x*12+.5,468)}
    for(let y=0;y<39;y++){ctx.moveTo(0,y*12+.5);ctx.lineTo(432,y*12+.5)}
    ctx.strokeStyle="#0003";ctx.stroke();
    if(cursor){
      const x=12*cursor[0],y=12*cursor[1];
      ctx.strokeStyle="#141a20";ctx.lineWidth=4;ctx.strokeRect(x,y,12,12);
      ctx.strokeStyle="#fff";ctx.lineWidth=2;ctx.strokeRect(x,y,12,12);
    }
    $("paintFrame").textContent=(index-offsets[row]+1)+"/"+count();
    $("paintUndo").disabled=!undo.length;$("paintRedo").disabled=!redo.length;
  }
  function buttons(){
    for(const id of ["paintSample","paintMirror","paintZoom","paintPan"]) {
      const flag={paintSample:sample,paintMirror:mirror,paintZoom:zoom,paintPan:pan}[id];
      $(id).setAttribute("aria-pressed",flag);
    }
    $("paintZoom").textContent=zoom?"1×":"2×";
    $("paintZoom").setAttribute("aria-label",zoom?"Mostra tota la graella":"Amplia la graella");
    $("paintPan").hidden=!zoom;
    grid.style.cursor=pan?"grab":sample?"copy":"crosshair";
    for(const [i,b] of Array.from(palette.children).entries()){
      if(i){
        b.style.backgroundColor=color(i);
        b.setAttribute("aria-label","Color "+i+" · "+color(i));
      }
      b.setAttribute("aria-pressed",i===ink);
    }
    $("inkLabel").textContent=ink?"Color "+ink+" · Tots els gestos":"Goma";
    $("paintInk").disabled=!ink;
    $("paintInk").value=ink?color(ink):"#303a3e";
    $("trackOption").hidden=$("paintScope").value==="one";
    $("paintHint").textContent=(zoom?"Prem Mou i arrossega per veure la resta de la graella. ":"")+
      "La casella × esborra. «En blanc» buida els fotogrames triats. Quan l’apliquis podràs pintar i canviar els colors. Per conservar també les peces, desa l’original a la col·lecció.";
    $("paintBlank").textContent="En blanc";clearUntil=0;
  }
  function undoPoint(){
    if(undo.length>=20)undo.shift();
    undo.push(bytes.slice());redo.length=0;
  }
  function history(from,to){
    if(!from.length || stroke)return;
    to.push(bytes);bytes=from.pop();
    buttons();render();
  }
  function span(){
    const scope=$("paintScope").value;
    if(scope==="one")return [index,index+1];
    if(scope==="pose")return [offsets[row],offsets[row]+count()];
    return [0,bytes[4]];
  }
  function trace(x,y){
    const [lo,hi]=span(),src=pointers[index],tracking=$("paintTrack").checked;
    for(let f=lo;f<hi;f++){
      const dst=pointers[f];
      const tx=tracking?dst.x+(x-src.x)*src.side*dst.side:x;
      const ty=tracking?dst.y+y-src.y:y;
      dot(f,tx,ty);
      if(mirror)dot(f,tracking?2*dst.x-tx-dst.side:35-tx,ty);
    }
  }
  function plot(x,y){
    const [px,py]=stroke.last??[x,y];
    const n=Math.max(Math.abs(px-x),Math.abs(py-y),1);
    for(let i=1;i<=n;++i)trace(px+Math.round((x-px)*i/n),py+Math.round((y-py)*i/n));
    stroke.last=[x,y];cursor=[x,y];render();
  }
  function point(event){
    const r=grid.getBoundingClientRect();
    return [validate(Math.floor(36*(event.clientX-r.left)/r.width),36),
            validate(Math.floor(39*(event.clientY-r.top)/r.height),39)];
  }
  grid.onpointerdown=e=>{
    if(!painting||busy||stroke||e.button!==0)return;
    e.preventDefault();grid.focus({preventScroll:true});
    const [x,y]=point(e);
    grid.setPointerCapture(e.pointerId);
    if(sample){
      ink=pixel(index,x,y);sample=false;cursor=[x,y];buttons();render();return;
    }
    stroke={id:e.pointerId,x:e.clientX,y:e.clientY,left:clip.scrollLeft,top:clip.scrollTop,pan};
    if(pan)return;
    undoPoint();plot(x,y);
  };
  grid.onpointermove=e=>{
    if(!stroke || stroke.id!==e.pointerId || busy || !painting)return;
    if(stroke.pan) {
      clip.scrollLeft=stroke.left+stroke.x-e.clientX;clip.scrollTop=stroke.top+stroke.y-e.clientY;
      return;
    }
    const [x,y]=point(e);
    if(!stroke.last||x!==stroke.last[0]||y!==stroke.last[1])plot(x,y);
  };
  grid.onpointerup=grid.onlostpointercapture=grid.onpointercancel=e=>{
    if(stroke?.id===e.pointerId){stroke=null;cursor=null;if(painting)render()}
  };
  grid.onkeydown=e=>{
    if(busy||!painting||stroke)return;
    const move={ArrowRight:[1,0],ArrowLeft:[-1,0],ArrowDown:[0,1],ArrowUp:[0,-1]};
    if(!move[e.key] && ![" ","Enter"].includes(e.key))return;
    e.preventDefault();e.stopPropagation();
    if(!cursor)cursor=[18,19];
    if(move[e.key]){
      cursor=[validate(cursor[0]+move[e.key][0],36),validate(cursor[1]+move[e.key][1],39)];
    }else if(sample){
      ink=pixel(index,...cursor);sample=false;buttons();
    }else{
      undoPoint();trace(...cursor);
    }
    render();
  };
  grid.onfocus=()=>{if(painting && !cursor){cursor=[18,19];render()}};
  grid.onblur=()=>{cursor=null;if(painting)render()};
  for(let i=0;i<16;++i){
    const b=button(i?"":"×","",()=>{ink=i;sample=pan=false;buttons()});
    if(!i)b.setAttribute("aria-label","Goma · transparent");
    palette.append(b);
  }
  $("paintUndo").onclick=()=>history(undo,redo);
  $("paintRedo").onclick=()=>history(redo,undo);
  $("paintSample").onclick=()=>{sample=!sample;pan=false;buttons()};
  $("paintMirror").onclick=()=>{mirror=!mirror;buttons()};
  $("paintPan").onclick=()=>{pan=!pan;sample=false;buttons()};
  $("paintZoom").onclick=()=>{
    zoom=!zoom;pan=false;
    clip.classList.toggle("zoom",zoom);
    clip.scrollTop=(clip.scrollHeight-clip.clientHeight)/2;
    clip.scrollLeft=(clip.scrollWidth-clip.clientWidth)/2;
    buttons();
  };
  $("paintInk").onchange=()=>{
    if(!ink)return;
    undoPoint();
    bytes.set(rgb($("paintInk").value),32+ink*3);
    buttons();render();
  };
  $("paintBlank").onclick=()=>{
    if(Date.now()>clearUntil) {
      clearUntil=Date.now()+4500;$("paintBlank").textContent="Confirma";
      setTimeout(()=>{if(painting&&!removed&&Date.now()>=clearUntil)$("paintBlank").textContent="En blanc"},4600);
      return;
    }
    const [lo,hi]=span();
    undoPoint();bytes.fill(0,80+lo*702,80+hi*702);buttons();render();
  };
  const advance=step=>{
    index=offsets[row]+(index-offsets[row]+count()+step)%count();buttons();render();
  };
  $("paintScope").onchange=buttons;
  $("paintPose").onchange=()=>{row=Number($("paintPose").value);index=offsets[row];buttons();render()};
  $("paintPrev").onclick=()=>advance(-1);
  $("paintNext").onclick=()=>advance(1);
  $("paintTab").onclick=()=>{
    if(detailed(atlas))return;
    try{bytes=currentFile()}catch(e){report(e.message,true);$("petName").focus();return}
    stopAnimation();report("");painting=true;
    index=0;cursor=stroke=null;undo=[];redo=[];
    sample=mirror=zoom=pan=false;ink=13;
    clip.classList.remove("zoom");
    $("paintScope").value="all";$("paintTrack").checked=!importMode;
    pointers=[];
    for(let r=0;r<(bytes[4]===73?11:9);r++)
      for(let k=0;k<offsets[r+1]-offsets[r];k++)pointers.push(rig(config,r,k,true));
    const poses=$("paintPose");
    poses.replaceChildren(...Array.from($("pose").options,o=>o.cloneNode(true)));
    row=Number(poses.value=$("pose").value);
    index=offsets[row];
    $("pets").classList.add("painting");lab.hidden=false;
    buttons();render();revealDesign();
  };
  function complete(accept){
    if(accept) {
      try{mpxInfo(bytes)}
      catch(e){report("Deixa almenys vuit píxels pintats i un de transparent a cada fotograma.",true);return}
    }
    stroke=cursor=null;undo=[];redo=[];pointers=[];
    painting=false;lab.hidden=true;$("pets").classList.remove("painting");
    report("");
    if(accept){
      $("pose").value=String(row);
      applyFile(bytes);
      report("Dibuix aplicat. Revisa els gestos i desa’l quan vulguis.");
    } else animate();
    bytes=null;revealDesign();
  }
  $("paintApply").onclick=$("useArt").onclick=()=>complete(true);
  $("paintBack").onclick=()=>complete(false);
}
