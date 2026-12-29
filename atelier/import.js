// Static imports use local bytes only. Verify the declared image dimensions
// before asking the platform decoder to allocate the source bitmap.
function dimensions(data){
  const read=(offset,n)=>Array.from(data.subarray(offset,offset+n),v=>String.fromCharCode(v)).join("");
  const u=new DataView(data.buffer,data.byteOffset,data.byteLength);
  if(data.length<32)return [];
  if(read(0,8)==="\x89PNG\r\n\x1a\n" && read(12,4)==="IHDR")
    return [u.getUint32(16),u.getUint32(20),"image/png"];
  if(read(0,4)==="RIFF"&&read(8,4)==="WEBP" && u.getUint32(4,true)+8<=data.length){
    const type=read(12,4);
    if(type==="VP8X" && !(data[20]&2))
      return [(u.getUint32(24,true)&0xffffff)+1,(u.getUint32(27,true)&0xffffff)+1,"image/webp"];
    if(type==="VP8L"&&data[20]===47)
      return [1+(u.getUint16(21,true)&0x3fff),1+((u.getUint32(21,true)>>>14)&0x3fff),"image/webp"];
    if(type==="VP8 ")return [u.getUint16(26,true)&0x3fff,u.getUint16(28,true)&0x3fff,"image/webp"];
  }
  return [];
}
function mpxInfo(bytes){
  const err=()=>new Error("El fitxer de mascota és incomplet o incompatible.");
  if(![40094,51326].includes(bytes.length) || !bytes.subarray(0,4).every((v,i)=>v===[77,80,88,49][i]) ||
    bytes[4]*702+80!==bytes.length || bytes[5]>3 || !bytes[6] || bytes[6]>24 || bytes[7] ||
    bytes.subarray(8+bytes[6],32).some(Boolean))throw err();
  const name=text.decode(bytes.subarray(8,8+bytes[6]));
  if(!label(name,24))throw err();
  for(let f=0;f<bytes[4];++f){
    let filled=0;
    for(let i=80+702*f;i<80+702*(f+1);i++)filled+=Number(!!(bytes[i]&15))+Number(!!(bytes[i]>>4));
    if(filled<8||filled>=1404)throw err();
  }
  return {name,nature:String(bytes[5]),count:bytes[4]};
}
function named(bytes,name,nature){
  const cleaned=trimName(name);
  if(!label(cleaned,24))throw Error("Tria un nom de fins a 24 bytes, amb lletres, números o signes senzills i sense barres verticals.");
  const out=bytes.slice(),n=enc.encode(cleaned);
  out.fill(0,6,32);out[5]=+nature;out[6]=n.length;out.set(n,8);
  return out;
}
function reducedPalette(pixels) {
  // A single weighted palette over every pose avoids colour flicker.
  const bins=new Map(),value=p=>((p[0]>>3)<<10)|((p[1]>>3)<<5)|(p[2]>>3);
  for(const p of pixels)if(p){
    const key=value(p);
    let b=bins.get(key);
    if(!b){b=[0,0,0,0];bins.set(key,b)}
    for(let i=0;i<3;i++)b[i]+=p[i];
    b[3]++;
  }
  const points=Array.from(bins.values(),b=>[...b.slice(0,3).map(n=>n/b[3]),b[3]]);
  if(!points.length)throw Error("La imatge no conté cap mascota visible.");
  const group=items=>{
    const average=[0,0,0],error=[0,0,0];
    const total=items.reduce((sum,p)=>sum+p[3],0);
    for(const p of items)for(let i=0;i<3;i++)average[i]+=p[i]*p[3]/total;
    for(const p of items)for(let i=0;i<3;i++)error[i]+=p[3]*(p[i]-average[i])**2;
    const power=items.length>1?Math.max(...error):0;
    return {items,total,power,axis:error.indexOf(power),average:average.map(Math.round)};
  };
  const sets=[group(points)];
  while(sets.length<15){
    sets.sort((a,b)=>b.power-a.power);
    if(!sets[0].power)break;
    const {items,axis,total}=sets.shift();
    items.sort((a,b)=>a[axis]-b[axis]);
    let index=0,weight=0;
    while(index<items.length-1 && weight*2<total)weight+=items[index++][3];
    sets.push(group(items.slice(0,index)),group(items.slice(index)));
  }
  const colors=sets.map(s=>s.average);
  const nearest=p=>{
    if(!p)return 0;
    let found=0,best=Infinity;
    colors.forEach((c,i)=>{
      const deviation=2*(c[0]-p[0])**2+3*(c[1]-p[1])**2+2*(c[2]-p[2])**2;
      if(deviation<best){best=deviation;found=i+1}
    });
    return found;
  };
  return {colors,indices:pixels.map(nearest)};
}
// ChatGPT Pets uses eight columns of 192 x 208 cells. Some pickers resize
// the whole PNG/WebP and round a dimension. Never infer poses from a portrait.
function sheetRows(w,h){
  if(!(w>=384 && w<=3072 && h>0))return 0;
  return [9,11].find(n=>Math.abs(h-w*208*n/1536)<=1)||0;
}
async function fromAtlas(data,detect=false) {
  const [w,h,mime]=dimensions(data);
  const rows=sheetRows(w,h);
  if(!rows){
    if(detect)return null;
    throw Error("Tria el full complet de ChatGPT Pets en PNG o WebP transparent, amb 8 columnes i 9 o 11 files. Per a un retrat, toca «Des d’una foto».");
  }
  const blob=new Blob([data],{type:mime});
  const image=await createImageBitmap(blob);
  try {
    if(image.width!==w||image.height!==h)throw Error("Les dimensions del full no coincideixen.");
    const source=el("canvas"),dest=el("canvas");
    source.width=192;source.height=208;dest.width=36;dest.height=39;
    const full=source.getContext("2d",{willReadFrequently:true}),ctx=dest.getContext("2d",{willReadFrequently:true});
    ctx.imageSmoothingEnabled=true;ctx.imageSmoothingQuality="high";
    const pixels=[];
    for(let row=0;row<rows;row++){
      for(let col=0;col<8;col++) {
        const used=col<offsets[row+1]-offsets[row];
        full.clearRect(0,0,192,208);
        const x=Math.round(col*w/8),y=Math.round(row*h/rows);
        full.drawImage(image,x,y,Math.round((col+1)*w/8)-x,Math.round((row+1)*h/rows)-y,0,0,192,208);
        const rgba=full.getImageData(0,0,192,208).data;
        let occupied=0;
        for(let i=3;i<rgba.length;i+=4)if(rgba[i]>8)++occupied;
        if(!used) {
          if(occupied){
            if(detect&&row===0)return null;
            throw Error("La fila "+(row+1)+" conté píxels fora de les cel·les d’animació. Tria el full original sense retallar.");
          }
          continue;
        }
        if(!occupied || occupied===192*208){
          if(detect&&row===0)return null;
          throw Error("Falta transparència o un fotograma a la fila "+(row+1)+". Descarrega el PNG o WebP original de la mascota.");
        }
        ctx.clearRect(0,0,36,39);ctx.drawImage(source,0,0,36,39);
        const sample=ctx.getImageData(0,0,36,39).data;
        let ink=0;
        for(let i=0;i<sample.length;i+=4) {
          const visible=sample[i+3]>=110;
          if(visible)++ink;
          pixels.push(visible?[sample[i],sample[i+1],sample[i+2]]:null);
        }
        if(ink<8 || ink>=1404)throw Error("Hi ha un fotograma buit o sense transparència a la fila "+(row+1)+".");
      }
      await delay(0);
    }
    const {colors,indices}=reducedPalette(pixels);
    const count=offsets[rows],bytes=new Uint8Array(80+count*702);
    bytes.set([77,80,88,49,count]);bytes.set(colors.flat(),35);
    for(let j=0;j<indices.length;j+=2)bytes[80+j/2]=(indices[j]<<4)|indices[j+1];
    return named(bytes,"Mica","0");
  } finally {image.close()}
}
async function importPet(file,data,detect=false) {
  const original=!detect&&data[0]===77 && data[1]===80;
  const bytes=original?data:await fromAtlas(data,detect);
  if(!bytes)return false;
  if(removed)return true;
  const info=mpxInfo(bytes);
  const stem=trimName(file.name.replace(/\.[^.]+$/,""));
  const rename=!original && label(stem,24) && !/chatgpt/i.test(stem);
  if(!original)$("pose").value="0";
  applyFile(rename?named(bytes,stem,info.nature):bytes,!original);
  revealDesign();
  report(original?"Importació completada. Comprova les animacions abans d’enviar-les.":
    "Importació completada · ChatGPT Pets · "+info.count+" fotogrames. Prova les animacions i posa-li un nom.");
  return true;
}
