// Pocket v1 ZIPs. All files stay in memory. Paths are identifiers, never
// filesystem destinations. The web client has no access to Pocket secrets.
// It never extracts phone content (a ZIP may contain GBs of phone audio).
const MicaArchive=(()=>{
  const enc=new TextEncoder(),dec=new TextDecoder("utf-8",{fatal:true,ignoreBOM:true});
  const bad=()=>Error("La còpia ZIP està malmesa o conté fitxers no admesos.");
  const manifest="config.json",maxJSON=4<<20,maxWatch=32<<20;
  const {put,get,crc}=MicaWire;
  const read16=(b,i)=>b[i]|b[i+1]<<8;
  function set16(b,i,v){b[i]=v;b[i+1]=v>>8}
  async function sha(bytes){
    if(!crypto.subtle&&typeof panelChecksum==="function")return panelChecksum(bytes);
    if(!crypto.subtle)throw Error("Per comprovar la còpia obre Mica Web des d’un fitxer local o per HTTPS.");
    const hash=await crypto.subtle.digest("SHA-256",bytes);
    return Array.from(new Uint8Array(hash),n=>n.toString(16).padStart(2,"0")).join("");
  }
  function limit(path){
    if(path===manifest)return maxJSON;
    if(path.startsWith("mica/")&&path!=="mica/settings.json")return MicaWire.limit(path.slice(5));
    if(/^pocket\/notes\/\d{1,18}\.(ogg|wav)$/.test(path))return 1<<30;
    if(/^pocket\/notes\/\d{1,18}\.(ogg|wav)\.(marks|origin|name|summary|tags|txt)$/.test(path))return 8<<20;
    if(/^pocket\/pets\/[0-9a-f]{8}\.json$/.test(path))return 1048576+8192;
    if(/^pocket\/repos\/[0-9a-f]{64}\.repo$/.test(path))return 20480+193;
    return 0;
  }
  // Match Pocket BackupPlan.slot. Do not copy Casa tokens even when a
  // modified archive presents the file under an ordinary slot name.
  function describe(name,b){
    if(!b.length||b.length>limit("mica/"+name))throw bad();
    const text=(at,n)=>dec.decode(b.subarray(at,at+n));
    if(name==="music.hwm"){
      if(b.length<65792)throw bad();
      return "Biblioteca de música";
    }
    if(!name.endsWith(".mw")){
      if(name.endsWith(".pcm")?b.length%4:b.length<57||text(0,4)!=="MICA"||b[4]!==1)throw bad();
      return "Gravació "+name;
    }
    const slot=+name.slice(5,7),at=b[2]===50?36:24,n=b[2]===51?get(b,4):read16(b,4);
    const pet=[8,14,15].includes(slot);
    if(b.length<26||text(0,2)!=="MW"||b[3]!==slot||!(b[2]===49||b[2]===50&&slot<8||b[2]===51&&pet&&n>65535)||
       b.length!==at+n||get(b,at-8)!==crc(b.subarray(at))||get(b,at-4)!==crc(b.subarray(0,at-4)))throw bad();
    if(slot===9){
      if(n!==2)throw bad();
      return "Menú d’apps";
    }
    if(n<5)throw bad();
    const type=text(at,4);
    if(pet){
      return (slot===8?"Mascota · ":"Mascota "+(slot-12)+" · ")+MicaPet.mpxInfo(b.subarray(at)).name;
    }
    if(n>12288||slot>9&&type!=="MIC2")throw bad();
    if(type==="MTS1")return "Tasques i llista";
    if(type==="MPO1")return "Pomodoro";
    if(type==="MIC2"&&n>20){
      const offset=at+18+b[at+17];
      if(offset>=b.length||offset+1+b[offset]>b.length)throw bad();
      return (slot>9?"Esfera · ":"App · ")+text(offset+1,b[offset]);
    }
    if(type==="MICA"){
      const parts=text(at,n).split("\n",1)[0].split("|");
      if(parts[0]==="MICA1"&&parts.length>=5)return "App · "+parts[4];
    }
    throw bad();
  }
  // ZIP32, STORED. This also works offline on browsers without a compressor.
  async function write(state,entries){
    if(!entries||entries.size>115)throw bad();
    const files=[],parts=[],directory=[];
    let size=0,offset=0;
    for(const [name,bytes] of entries){
      if((size+=bytes.length)>maxWatch)throw bad();
      describe(name,bytes);
      files.push({path:"mica/"+name,size:bytes.length,sha256:await sha(bytes)});
    }
    function add(path,bytes){
      const name=enc.encode(path),header=new Uint8Array(30+name.length);
      put(header,0,0x04034b50);set16(header,4,20);set16(header,6,0x800);
      set16(header,12,33); // Valid DOS date, 1980-01-01. Exact time is in config.json.
      put(header,14,crc(bytes));put(header,18,bytes.length);put(header,22,bytes.length);
      set16(header,26,name.length);header.set(name,30);
      const item=new Uint8Array(46+name.length);
      put(item,0,0x02014b50);set16(item,4,20);item.set(header.subarray(4,30),6);
      put(item,42,offset);item.set(name,46);
      parts.push(header,bytes);directory.push(item);offset+=header.length+bytes.length;
    }
    const doc=JSON.parse(MicaSettingsCopy.serialize(state));doc.files=files;
    add(manifest,enc.encode(JSON.stringify(doc,null,2)));
    for(const [name,b] of entries)add("mica/"+name,b);
    const end=new Uint8Array(22);
    put(end,0,0x06054b50);set16(end,8,directory.length);set16(end,10,directory.length);
    put(end,12,directory.reduce((n,x)=>n+x.length,0));put(end,16,offset);
    return new Blob([...parts,...directory,end],{type:"application/zip"});
  }
  async function slice(file,from,len){
    if(from<0||len<0||from+len>file.size)throw bad();
    const out=new Uint8Array(await file.slice(from,from+len).arrayBuffer());
    if(out.length!==len)throw bad();
    return out;
  }
  async function directory(file){
    // Pocket writes a single disk archive without a global comment.
    if(file.size<22||file.size>=2**32)throw bad();
    const end=await slice(file,file.size-22,22);
    const count=read16(end,10),size=get(end,12),start=get(end,16);
    if(get(end,0)!==0x06054b50||get(end,4)||read16(end,20)||read16(end,8)!==count||
       !count||count>8193||size>maxJSON||start+size!==file.size-22)throw bad();
    const b=await slice(file,start,size),items=new Map();
    let at=0,total=0;
    for(let i=0;i<count;i++){
      if(at+46>size||get(b,at)!==0x02014b50||read16(b,at+34))throw bad();
      const flags=read16(b,at+8),method=read16(b,at+10),sum=get(b,at+16);
      const packed=get(b,at+20),length=get(b,at+24),n=read16(b,at+28),offset=get(b,at+42);
      const next=at+46+n+read16(b,at+30)+read16(b,at+32);
      if(!n||n>128||next>size||(flags&~0x80e)||method!==0&&method!==8||
        method===0&&packed!==length||offset+30+n+packed>start)throw bad();
      const path=dec.decode(b.subarray(at+46,at+46+n)),max=limit(path);
      if(!max||length>max||items.has(path))throw bad();
      if(path.startsWith("mica/")&&(!length||(total+=length)>maxWatch))throw bad();
      items.set(path,{path,offset,flags,method,sum,length,packed});
      at=next;
    }
    if(at!==size||!items.has(manifest))throw bad();
    let bound=start;
    for(const entry of [...items.values()].sort((a,b)=>b.offset-a.offset)){
      if(entry.offset+30+entry.path.length+entry.packed>bound)throw bad();
      entry.bound=bound;bound=entry.offset;
    }
    if(bound)throw bad();
    return items;
  }
  async function extract(file,{path,offset,flags,method,sum,length,packed,bound}){
    const header=await slice(file,offset,30+path.length);
    const start=offset+header.length+read16(header,28),end=start+packed;
    if(get(header,0)!==0x04034b50||read16(header,6)!==flags||read16(header,8)!==method||
       read16(header,26)!==path.length||dec.decode(header.subarray(30))!==path||
       end>bound||packed>length+65536)throw bad();
    const sizes=(b,at)=>get(b,at)===sum&&get(b,at+4)===packed&&get(b,at+8)===length;
    if(flags&8){
      if(bound-end!==12&&bound-end!==16)throw bad();
      const d=await slice(file,end,bound-end);
      if(d.length===16&&get(d,0)!==0x08074b50||!sizes(d,d.length-12))throw bad();
    }else if(end!==bound||!sizes(header,14))throw bad();
    let data;
    if(method===0)data=await slice(file,start,length);
    else{
      let stream;
      try{stream=new DecompressionStream("deflate-raw")}
      catch{throw Error("Per llegir aquesta còpia de Pocket cal un navegador actualitzat.")}
      const reader=file.slice(start,end).stream().pipeThrough(stream).getReader();
      data=new Uint8Array(length);
      let used=0;
      try{
        for(;;){
          const {done,value}=await reader.read();
          if(done)break;
          if(used+value.byteLength>length)throw bad();
          data.set(value,used);used+=value.byteLength;
        }
      }catch{await reader.cancel().catch(()=>{});throw bad()}
      if(used!==length)throw bad();
    }
    if(crc(data)!==sum)throw bad();
    return data;
  }
  async function read(file){
    const items=await directory(file);
    const doc=MicaSettingsCopy.parse(await extract(file,items.get(manifest)),true);
    if(doc.files.length!==items.size-1)throw bad();
    const seen=new Set(),entries=new Map(),titles=new Map();
    for(const info of doc.files){
      const item=items.get(info?.path);
      if(!item||Object.keys(info).length!==3||item.path===manifest||seen.has(item.path)||
         info.size!==item.length||typeof info.sha256!=="string"||!/^[a-f0-9]{64}$/.test(info.sha256))throw bad();
      seen.add(item.path);
      if(item.path.startsWith("pocket/"))continue;
      if(entries.size>=115)throw bad();
      const name=item.path.slice(5),data=await extract(file,item);
      if(await sha(data)!==info.sha256)throw bad();
      titles.set(name,describe(name,data));entries.set(name,data);
    }
    return {state:MicaSettingsCopy.fields(doc.watch),entries,titles};
  }
  return {write,read};
})();
