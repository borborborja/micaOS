// Shared by Pocket, the AP, Mica Web, portable backups and the catalogue CLI.
const MicaPet=(()=>{
  const text=new TextDecoder("utf-8",{fatal:true,ignoreBOM:true});
  const label=s=>s===s.trim()&&!s.includes("|")&&/^[ -~ÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·]+$/u.test(s);
  // MPX2 keeps the 57/73 independent poses. 12:13 units, 63 shared
  // colours plus transparent, four coverage levels per colour. Each cell has
  // its own tiny dictionary so skipping to a gesture never decodes its past.
  const detailLimit=768*1024,detailHeader=224;
  const detailed=bytes=>bytes?.[3]===50;
  const petSize=(n,count)=>n===80+count*702 || (n>=detailHeader+306*count && n<=detailLimit);
  const detailError=()=>Error("La mascota suau està malmesa o té un format incompatible.");
  function detailFrame(bytes,index,pixels){
    let at=detailHeader+2*bytes[4];
    for(let f=0;f<index;f++)at+=bytes[detailHeader+2*f]+256*bytes[detailHeader+2*f+1];
    const end=at+bytes[detailHeader+2*index]+256*bytes[detailHeader+2*index+1];
    if(end>bytes.length)throw detailError();
    let n=0;
    while(at<end){
      const tag=bytes[at++],len=tag<128?tag+1:(tag&63)+3;
      if(n+len>pixels.length)throw detailError();
      if(tag<128){
        if(at+len>end)throw detailError();
        pixels.set(bytes.subarray(at,at+len),n);at+=len;
      }else if(tag<192){
        if(at===end)throw detailError();
        pixels.fill(bytes[at++],n,n+len);
      }else{
        if(at+2>end)throw detailError();
        const distance=bytes[at++]+256*bytes[at++];
        if(!distance||distance>n)throw detailError();
        for(let j=0;j<len;j++)pixels[n+j]=pixels[n+j-distance];
      }
      n+=len;
    }
    if(n!==pixels.length)throw detailError();
    return end;
  }
  function checkDetail(bytes){
    if(![8,12].includes(bytes[7])||!petSize(bytes.length,bytes[4]))throw detailError();
    const pixels=new Uint8Array(156*bytes[7]**2);
    let end;
    for(let f=0;f<bytes[4];f++){
      end=detailFrame(bytes,f,pixels);
      let ink=0;
      for(const v of pixels)if(v){
        if(!(v&63))throw detailError();
        ink++;
      }
      if(ink<8||ink>=pixels.length)throw detailError();
    }
    if(end!==bytes.length)throw detailError();
  }
  function mpxInfo(bytes){
    const err=()=>new Error("El fitxer de mascota és incomplet o incompatible.");
    if(bytes.length<80 || !bytes.subarray(0,3).every((v,i)=>v===[77,80,88][i]) ||
      ![57,73].includes(bytes[4]) || bytes[5]>3 || !bytes[6] || bytes[6]>24 ||
      bytes.subarray(8+bytes[6],32).some(Boolean))throw err();
    const name=text.decode(bytes.subarray(8,8+bytes[6]));
    if(!label(name,24))throw err();
    if(detailed(bytes))checkDetail(bytes);
    else if(bytes[3]!==49 || bytes[4]*702+80!==bytes.length || bytes[7])throw err();
    else for(let f=0;f<bytes[4];++f){
      let filled=0;
      for(let i=80+702*f;i<80+702*(f+1);i++)filled+=Number(!!(bytes[i]&15))+Number(!!(bytes[i]>>4));
      if(filled<8||filled>=1404)throw err();
    }
    return {name,nature:String(bytes[5]),count:bytes[4]};
  }
  function drawDetail(im,bytes,frame){
    const pixels=new Uint8Array(im.width*im.height);
    detailFrame(bytes,frame,pixels);
    for(let i=0;i<pixels.length;i++){
      const v=pixels[i];
      if(!v)continue;
      const color=32+(v&63)*3;
      im.data[i*4]=bytes[color];im.data[i*4+1]=bytes[color+1];im.data[i*4+2]=bytes[color+2];
      im.data[i*4+3]=Math.round(255*((v>>6)+1)/4);
    }
  }
  return {detailHeader,detailLimit,detailed,petSize,mpxInfo,drawDetail};
})();
if(typeof module==="object"&&module.exports)module.exports=MicaPet;
