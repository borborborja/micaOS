// The only retained reference is a four-colour palette and an elliptical
// 25 × 17 patch map. No source pixels, filename or metadata leave this view.
let matching=false;
let releasePhoto=()=>{},dismissCoat=()=>{};
function referenceSize(data){
  if(data[0]!==255||data[1]!==216)return dimensions(data);
  // JPEG with variable-length APP and EXIF fields. Do not trust a suffix or
  // a caller-supplied MIME type. Inspect SOF before allocating a large bitmap.
  let p=2;
  for(let count=0;count<512 && p+4<=data.length;count++){
    if(data[p]!==255)return [];
    while(data[p]===255)p++;
    const type=data[p++];
    if(!type || type===0xda || type===0xd9)return [];
    const size=data[p]*256+data[p+1];
    if(!Number.isInteger(size)||size<2||p+size>data.length)return [];
    if([0xc0,0xc1,0xc2].includes(type)){
      if(size<11||data[p+2]!==8)return [];
      return [data[p+5]*256+data[p+6],data[p+3]*256+data[p+4],"image/jpeg"];
    }
    p+=size;
  }
  return [];
}
async function smallReference(file){
  if(!file.size||file.size>20*1024*1024)throw Error("Tria una foto de fins a 20 MiB.");
  const data=new Uint8Array(await file.arrayBuffer());
  const [w,h,type]=referenceSize(data);
  if(type!=="image/jpeg" && sheetRows(w,h) && await importPet(file,data,true))return null;
  if(!type)throw Error("Tria una foto JPEG, PNG o WebP. Si és HEIC, exporta-la primer com a JPEG.");
  if(Math.min(w,h)<32||Math.max(w,h)>8192||w*h>25000000)
    throw Error("Tria una foto de 32 píxels o més per costat, de fins a 25 megapíxels i 8.192 píxels per costat.");
  let image;
  try{
    image=await createImageBitmap(new Blob([data],{type}));
    if(!((image.width===w&&image.height===h)||(image.width===h&&image.height===w)))throw Error();
    const shrink=Math.min(1,1536/Math.max(w,h)),source=el("canvas");
    source.width=Math.max(1,Math.round(image.width*shrink));
    source.height=Math.max(1,Math.round(image.height*shrink));
    const ctx=source.getContext("2d");ctx.imageSmoothingQuality="high";
    ctx.drawImage(image,0,0,source.width,source.height);
    return source;
  }catch{throw Error("No s’ha pogut obrir aquesta foto. Prova un altre JPEG o PNG.")}
  finally{image?.close()}
}
function coatMap(pixels,detail){
  const tone=c=>.24*c[0]+.64*c[1]+.12*c[2];
  const distance=(a,b)=>{
    const l=tone(a)-tone(b);
    // Compare chroma separately. Small russet or gold markings must not
    // collapse into an abundant, equally bright grey.
    return l*l+3*((a[0]-b[0]-l)**2+(a[2]-b[2]-l)**2);
  };
  // Ignore the outer corners and avoid sampling the photographer's background.
  const inside=(x,y)=>(x/12.20)**2+(y/8.15)**2<=1;
  const list=[];
  for(let i=0;i<425;i++){
    const x=i%25-12,y=Math.floor(i/25)-8;
    list.push(!inside(x,y)||pixels[i*4+3]<120?null:[pixels[4*i],pixels[4*i+1],pixels[4*i+2]]);
  }
  const visible=list.filter(Boolean).sort((a,b)=>tone(a)-tone(b));
  if(visible.length<70)return null;
  let tones=[.08,.32,.6,.92].map(q=>visible[Math.floor(q*visible.length)]);
  const vivid=visible.filter(c=>Math.max(...c)-Math.min(...c)>=52);
  if(vivid.length>=Math.max(4,visible.length*.018) && vivid.length<visible.length*.4)
    tones[2]=vivid[Math.floor(vivid.length/2)];
  function nearest(p){
    let result=0,score=Infinity;
    for(let i=0;i<4;i++){
      const n=distance(p,tones[i]);
      if(n<score){score=n;result=i}
    }
    return result;
  }
  for(let n=0;n<6;n++){
    const sums=tones.map(()=>[0,0,0,0]);
    for(const point of visible){
      const bag=sums[nearest(point)];
      for(let j=0;j<3;j++)bag[j]+=point[j];
      bag[3]++;
    }
    tones=sums.map((bag,i)=>bag[3]?bag.slice(0,3).map(v=>Math.round(v/bag[3])):tones[i])
      .sort((a,b)=>tone(a)-tone(b));
  }
  const map=list.map(point=>point?nearest(point)+2:0);
  // Remove isolated photographic noise. Use a modal filter to retain sharp
  // borders between a dark patch and white fur instead of blurring them.
  let grid=map;
  for(let n=0;n<3-detail;n++){
    grid=grid.map((v,i)=>{
      if(!v)return 0;
      const x=i%25,count=[0,0,0,0,0,0];
      for(let dy=-1;dy<=1;dy++)for(let dx=-1;dx<=1;dx++){
        if(x+dx<0||x+dx>=25)continue;
        const k=grid[i+dy*25+dx];if(k)count[k]++;
      }
      const top=Math.max(...count);
      return count[v]===top?v:count.indexOf(top);
    });
  }
  // Reserve a little headroom for speculars and keep enough separation
  // between the torso, feet and rim on very dark or very pale coats.
  const adjusted=tones.map((p,i)=>{
    const shade=tone(p);
    const target=Math.max([42,62,81,120][i],Math.min([104,167,220,250][i],shade));
    return p.map(v=>Math.max(0,Math.min(255,Math.round(v+target-shade))));
  });
  const primary=webColor(adjusted[2]);
  if(!detail)return {primary,shades:palette({...defaults,bodyColor:primary}).slice(2,6)};
  return {primary,shades:adjusted,coat:adjusted.map(t=>webColor(t).slice(1)).join("")+grid.join("")};
}
function setupCoat(){
  const view=$("coatPhoto"),out=$("coatPet"),lab=$("coatLab"),chip=$("coatTones");
  const ctx=view.getContext("2d"),mini=el("canvas");
  mini.width=25;mini.height=17;
  const pixels=mini.getContext("2d",{willReadFrequently:true});
  pixels.imageSmoothingEnabled=true;pixels.imageSmoothingQuality="high";
  const size=$("coatZoom"),detail=$("coatDetail"),shape=$("coatShape");
  const W=view.width,H=view.height,hw=W/2,hh=H/2;
  let source=null,x=0,y=0,turn=0,preview=null,drag=null,redraw=0;
  let base={};
  const animals=["gat","gos","conill","guineu","os","panda","drac","mussol","pingui","axolot","granota","fantasma"];
  option(animals.map(key=>choices.species.find(pair=>pair[0]===key)),"coatShape");
  function paint(){
    if(!matching || removed || !source)return;
    const w=turn%2?source.height:source.width,h=turn%2?source.width:source.height;
    const factor=Math.max(W/w,H/h)*Number(size.value)/100;
    const dx=Math.max(0,(w*factor-W)/2),dy=Math.max(0,(h*factor-H)/2);
    x=Math.min(dx,Math.max(-dx,x));y=Math.min(dy,Math.max(-dy,y));
    ctx.clearRect(0,0,W,H);
    ctx.save();ctx.translate(hw+x,hh+y);ctx.rotate(turn*Math.PI/2);ctx.scale(factor,factor);
    ctx.drawImage(source,-source.width/2,-source.height/2);ctx.restore();
    // Take the sample before overlaying the guides.
    pixels.clearRect(0,0,25,17);pixels.drawImage(view,0,0,25,17);
    const value=Number(detail.value),coat=coatMap(pixels.getImageData(0,0,25,17).data,value);
    pixels.clearRect(0,0,25,17);
    ctx.save();
    ctx.fillStyle="#071718a3";ctx.beginPath();ctx.rect(0,0,W,H);
    ctx.ellipse(hw,hh,hw*.979,hh*.956,0,0,Math.PI*2);ctx.fill("evenodd");
    ctx.beginPath();ctx.ellipse(hw,hh,hw*.979,hh*.956,0,0,Math.PI*2);
    ctx.strokeStyle="#15211e85";ctx.lineWidth=7;ctx.stroke();
    ctx.strokeStyle="#aeffdf";ctx.lineWidth=3.5;ctx.stroke();
    const eye=shape.value==="granota"?6:5;
    for(const dir of [-1,1]){
      const ex=hw+dir*W/25*eye,ey=hh-H/17*(eye===6?5:1);
      ctx.beginPath();ctx.arc(ex,ey,17,0,Math.PI*2);
      ctx.strokeStyle="#132827c9";ctx.lineWidth=7;ctx.stroke();
      ctx.strokeStyle="#edfff8";ctx.lineWidth=3;ctx.stroke();
      ctx.beginPath();ctx.arc(ex,ey,4,0,Math.PI*2);ctx.fillStyle="#baffdd";ctx.fill();
    }
    ctx.restore();
    $("useCoat").disabled=$("coatApply").disabled=!coat;
    chip.replaceChildren();
    const help=$("coatHint");
    if(!coat){
      preview=null;out.getContext("2d").clearRect(0,0,out.width,out.height);
      help.textContent="Centra l’animal dins del marc.";return;
    }
    preview={...base,species:shape.value,bodyColor:coat.primary,pattern:"llis"};
    if(coat.coat)preview.coat=coat.coat;else delete preview.coat;
    const bytes=generate(preview);
    drawPose(out,bytes,0);
    for(const color of coat.shades){
      const swatch=el("span");swatch.style.backgroundColor=webColor(color);chip.append(swatch);
    }
    help.textContent=["Només color","Grans","Equilibrades","Detallades"][value];
    detail.setAttribute("aria-valuetext",help.textContent);
  }
  function queuePaint(){
    if(!redraw)redraw=requestAnimationFrame(()=>{redraw=0;paint()});
  }
  function reset(){
    x=y=0;turn=0;drag=null;scale=1.4;size.value="140";detail.value="2";
  }
  releasePhoto=()=>{
    drag=null;preview=null;matching=false;
    cancelAnimationFrame(redraw);redraw=0;
    ctx.clearRect(0,0,W,H);
    out.getContext("2d").clearRect(0,0,out.width,out.height);
    chip.replaceChildren();
    if(source){source.width=source.height=1;source=null}
  };
  dismissCoat=(accept=false)=>{
    if(!matching)return;
    if(redraw&&accept)paint();
    const result=preview;
    if(accept&&!result)return;
    releasePhoto();
    lab.hidden=true;$("pets").classList.remove("matching");
    report("");
    if(accept){
      changeDesign(result);editView("edit");
      report("Pelatge aplicat. Pots canviar-ne el color, la mirada i els complements.");
    }else animate();
    revealDesign();
  };
  $("fromPhoto").onclick=$("importPhoto").onclick=()=>$("coatFile").click();
  $("coatFile").onchange=e=>{
    const f=e.target.files[0];e.target.value="";
    if(!f||removed||painting||matching||busy)return;
    petTask(async()=>{
      report("Preparant la foto en local…");
      const image=await smallReference(f);
      if(!image)return;
      if(removed){image.width=image.height=1;return}
      reset();source=image;
      base=importMode?{...defaults,species:"gat"}:{...config};
      delete base.coat;
      // Preserve a name, gesture rate and accessories the user chose earlier.
      base.nature=$("nature").value;
      shape.value=animals.includes(base.species)?base.species:"gat";
      matching=true;stopAnimation();report("");
      $("pets").classList.add("matching");lab.hidden=false;
      try{paint();revealDesign()}catch(error){dismissCoat();throw error}
    });
  };
  let scale=1.4;
  function zoom(){
    const next=Number(size.value)/100;
    x*=next/scale;y*=next/scale;scale=next;queuePaint();
  }
  size.oninput=zoom;shape.onchange=detail.oninput=queuePaint;
  $("coatRotate").onclick=()=>{turn=(turn+1)%4;[x,y]=[-y,x];queuePaint()};
  view.onpointerdown=e=>{
    if(!matching||drag||e.button!==0)return;
    drag={id:e.pointerId,x:e.clientX,y:e.clientY};view.setPointerCapture(e.pointerId);
  };
  view.onpointermove=e=>{
    if(!drag||drag.id!==e.pointerId)return;
    const rect=view.getBoundingClientRect();
    x+=(e.clientX-drag.x)*W/rect.width;y+=(e.clientY-drag.y)*H/rect.height;
    drag.x=e.clientX;drag.y=e.clientY;queuePaint();
  };
  view.onpointerup=view.onlostpointercapture=view.onpointercancel=e=>{
    if(drag?.id===e.pointerId)drag=null;
  };
  view.onkeydown=e=>{
    const step=e.shiftKey?24:6;
    if(e.key==="ArrowLeft")x-=step;
    else if(e.key==="ArrowRight")x+=step;
    else if(e.key==="ArrowUp")y-=step;
    else if(e.key==="ArrowDown")y+=step;
    else if(e.key==="+"||e.key==="="||e.key==="-"){
      size.value=String(Number(size.value)+(e.key==="-"?-12:12));zoom();
    }else return;
    e.preventDefault();queuePaint();
  };
  $("coatBack").onclick=()=>dismissCoat();
  $("coatApply").onclick=$("useCoat").onclick=()=>dismissCoat(true);
  $("coatReset").onclick=()=>{
    const plain={...config};delete plain.coat;
    changeDesign(plain);revealDesign();report("Has conservat el color i els complements.");
  };
}
