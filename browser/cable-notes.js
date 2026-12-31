// Wrap the watch's original packets, without re-encoding the voice or
// touching the recording. Keep in sync with HaloWatch/src/note_format.h.
const cableRecording=(()=>{
  const {put,get}=MicaWire;
  const encoder=new TextEncoder();
  const crcTable=Uint32Array.from({length:256},(_,index)=>{
    let n=index<<24;
    for(let i=0;i<8;i++)n=n&0x80000000?(n<<1)^0x04c11db7:n<<1;
    return n;
  });
  function wav(bytes){
    const header=new Uint8Array(44);
    header.set(encoder.encode("RIFF"));put(header,4,36+bytes.length);
    header.set(encoder.encode("WAVEfmt "),8);put(header,16,16);
    header[20]=1;header[22]=2;put(header,24,24000);put(header,28,96000);
    header[32]=4;header[34]=16;header.set(encoder.encode("data"),36);put(header,40,bytes.length);
    return new Blob([header,bytes],{type:"audio/wav"});
  }
  function ogg(id,bytes,packets){
    const data=new Uint8Array(97+packets*41+27*Math.ceil(packets/50));
    let offset=0,sequence=0;
    function page(flags,end,count,len){
      const size=27+count*(1+len),part=data.subarray(offset,offset+size);
      part.set([79,103,103,83,0,flags]);put(part,6,end);put(part,14,id);put(part,18,sequence++);
      part[26]=count;part.fill(len,27,27+count);
      let hash=0;
      for(const value of part)hash=hash<<8^crcTable[(hash>>>24)^value];
      put(part,22,hash);offset+=size;
    }
    data.set(encoder.encode("OpusHead"),28);
    data.set([1,1,56,1,192,93],36);
    page(2,0,1,19);
    data.set(encoder.encode("OpusTags"),offset+28);
    put(data,offset+36,6);data.set(encoder.encode("micaOS"),offset+40);
    page(0,0,1,22);
    for(let first=0;first<packets;first+=50){
      const count=Math.min(packets-first,50);
      for(let j=0;j<count;j++){
        const at=17+(first+j)*41;
        data.set(bytes.subarray(at,at+40),offset+27+count+40*j);
      }
      page(first+count===packets?4:0,(first+count)*960,count,40);
    }
    return new Blob([data],{type:"audio/ogg"});
  }
  return (name,bytes)=>{
    const match=/^R(\d{3,10})\.(pcm|mca)$/.exec(name);
    if(!match)return null;
    const id=Number(match[1]),compact=match[2]==="mca",marks=[];
    const wrong=()=>Error("La gravació no té el format de la Mica.");
    if(!id||id>=0xffffffff||String(id).padStart(3,"0")!==match[1]||!bytes.length||bytes.length>MicaWire.limit(name))throw wrong();
    const meta={id,watch:true,marks,kind:4,frames:bytes.length/4,utc:0,ext:"wav"};
    if(compact){
      const packets=(bytes.length-16)/41;
      if(packets<1||!Number.isInteger(packets)||get(bytes,0)!==0x4143494d||
         bytes[4]!==1||bytes[5]>3||bytes[6]!==41||bytes[7]!==20)throw wrong();
      for(let i=0;i<packets;i++){
        const flag=bytes[16+41*i];
        if(flag>1)throw wrong();
        if(flag)marks.push(i*20);
      }
      Object.assign(meta,{kind:bytes[5],frames:packets*480,utc:get(bytes,8),ext:"ogg"});
      meta.wav=ogg(id,bytes,packets);
    }else{
      if(!Number.isInteger(meta.frames))throw wrong();
      meta.wav=wav(bytes);
    }
    meta.name="Mica-"+audioImport.label(meta)+"."+meta.ext;
    return meta;
  };
})();

function setupCableNotes(){
  const btn=$("readCableNotes"),stop=$("stopCableNotes");
  const report=(value,bad=false)=>feedback("cableNotesInfo",value,bad);
  stop.onclick=()=>{stopCopy=true;stop.disabled=true;report("Aturant la lectura…")};
  btn.onclick=async()=>{
    if(linkBusy||radio||usb)return;
    clearCableNotes();btn.disabled=true;stop.hidden=false;stop.disabled=false;
    try{
      const recordings=await withLink(true,serialPeer?.port,async wire=>{
        // 1.0 exports files sequentially over USB. Only retain audio and
        // discard all bytes from the temporary backup before leaving here.
        const {entries}=await wire.collect(true);
        const clips=[];
        let errors=0;
        for(const [name,bytes] of entries){
          try{
            const rec=cableRecording(name,bytes);
            if(rec)clips.push(rec);
          }catch{errors++}
          finally{bytes.fill(0)}
        }
        entries.clear();
        return {clips,errors};
      },report);
      if(tab!=="notes")return;
      for(const rec of recordings.clips.sort((a,b)=>b.id-a.id)){
        const seconds=Math.floor(rec.frames/24000);
        const row=MicaDesk.button(audioImport.label(rec)+" · "+audioImport.title(rec),()=>{
          if(audioImport.replace())audioImport.accepted(rec);
        },"pk-secondary");
        row.append(node("small",Math.floor(seconds/60)+":"+pad(seconds%60)+" · "+rec.ext.toUpperCase()));
        $("cableRecordings").append(row);
      }
      report((recordings.clips.length?"Tria una nota per escoltar-la o baixar-la.":"Cap gravació disponible.")+
        (recordings.errors?" Fitxers que no s’han pogut obrir · "+recordings.errors:""),!!recordings.errors);
    }catch(e){report(cableError(e),true)}
    finally{stop.hidden=true;btn.disabled=false}
  };
}
