function packDetail(pixels){
  const last=new Int32Array(16384);
  const out=[];
  let pos=0,from=0;
  function flush(){
    while(from<pos){
      const size=Math.min(128,pos-from);
      out.push(size-1);
      for(let i=0;i<size;i++)out.push(pixels[from++]);
    }
  }
  while(pos+2<pixels.length){
    const key=(pixels[pos]*257+pixels[pos+1]*17+pixels[pos+2])&16383;
    const prev=last[key]-1,max=Math.min(66,pixels.length-pos);
    last[key]=pos+1;
    let run=1,match=0;
    while(run<max&&pixels[pos+run]===pixels[pos])++run;
    if(prev>=0&&run<max)while(match<max&&pixels[prev+match]===pixels[pos+match])++match;
    if(run>=3&&run+1>=match){
      flush();out.push(128+run-3,pixels[pos]);pos+=run;
    }else if(match>=4){
      flush();out.push(192+match-3,(pos-prev)&255,(pos-prev)>>8);pos+=match;
    }else{++pos;continue}
    from=pos;
  }
  pos=pixels.length;flush();
  return Uint8Array.from(out);
}
async function encodeDetail(samples,unit){
  // Histogram and a 15-bit lookup avoid a JS object and 63 comparisons
  // per pixel on the phone. A single palette keeps all gestures coherent.
  const key=(s,i)=>((s[i]>>3)<<10)|((s[i+1]>>3)<<5)|(s[i+2]>>3);
  const bins=new Map();
  for(const s of samples)for(let i=0;i<s.length;i+=4)if(s[i+3]>=32){
    const id=key(s,i);
    let b=bins.get(id);
    if(!b){b=[0,0,0,0];bins.set(id,b)}
    b[0]+=s[i];b[1]+=s[i+1];b[2]+=s[i+2];b[3]++;
  }
  const {colors,nearest}=paletteFor(bins,63),lut=new Uint8Array(32768);
  for(const [id,b] of bins)lut[id]=nearest([b[0]/b[3],b[1]/b[3],b[2]/b[3]]);
  const frames=[],pixels=new Uint8Array(156*unit*unit);
  let total=detailHeader+2*samples.length;
  for(const s of samples){
    let ink=0;
    for(let i=0;i<s.length;i+=4){
      const coverage=Math.round(s[i+3]*4/255);
      pixels[i>>2]=coverage?((coverage-1)<<6)|lut[key(s,i)]:0;
      if(coverage)ink++;
    }
    if(ink<8||ink===pixels.length)throw Error("Hi ha un fotograma buit o sense transparència.");
    const packet=packDetail(pixels);
    total+=packet.length;
    if(total>detailLimit)return null;
    frames.push(packet);
    if(frames.length%12===0)await delay(0);
  }
  const bytes=new Uint8Array(total);
  bytes.set([77,80,88,50,samples.length,0,0,unit]);bytes.set(colors.flat(),35);
  let at=detailHeader+2*frames.length;
  frames.forEach((frame,i)=>{
    bytes[detailHeader+2*i]=frame.length&255;bytes[detailHeader+2*i+1]=frame.length>>8;
    bytes.set(frame,at);at+=frame.length;
  });
  return bytes;
}
