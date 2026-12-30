// Same user-authorized backup / OTA protocol as Pocket BackupWire v1.
// A session is bound to the initial GATT connection or Web Serial port.
// Only an identical packet may be retried. Never resume on another watch.
const MicaWire=(()=>{
  const utf8=new TextEncoder(),reader=new TextDecoder("utf-8",{fatal:true});
  const bad=()=>Error("La transferència no és vàlida. Torna a llegir la Mica.");
  const errors=["","","Has rebutjat la petició al canell.","Desbloqueja la Mica i torna-hi.",
    "La Mica està ocupada. Torna a l’esfera.","Ajustos o fitxer no admesos.","",
    "No hi ha prou espai lliure.","El fitxer està malmès.","Error de memòria al rellotge.",
    "La sessió ha caducat.","La posició està ocupada. La Mica conserva l’original.",
    "Cal actualitzar la Mica per USB.","","La signatura del firmware no és vàlida.",
    "El paquet és anterior o d’un altre canal.","Carrega la Mica fins al 35 % o endolla-la.",
    "La Mica no ha pogut verificar l’actualització."];
  function crc(bytes){
    let c=-1;
    for(const n of bytes){
      c^=n;
      for(let i=0;i<8;i++)c=c>>>1^(c&1?0xedb88320:0);
    }
    return ~c>>>0;
  }
  const get=(b,i)=>new DataView(b.buffer,b.byteOffset,b.byteLength).getUint32(i,true);
  const put=(b,i,x)=>new DataView(b.buffer,b.byteOffset,b.byteLength).setUint32(i,x,true);
  const match=(reply,r)=>!!reply&&r.length>=10&&reply.length>=11&&r.subarray(0,10).every((v,i)=>v===reply[i]);
  function serial(packet){
    let s="";
    for(let i=0;i<packet.length;i+=36){
      const last=i+36>=packet.length;
      s+="mica b"+String(i/36).padStart(2,"0")+(last?"=":"+")+btoa(String.fromCharCode(...packet.subarray(i,i+36)))+"\n";
    }
    if(s.length>512)throw bad();
    return s;
  }
  function limit(name){
    if(name==="settings.json")return 4096;
    if(/^slot-(08|14|15)\.mw$/.test(name))return 768*1024+24;
    if(/^slot-(0\d|1[0-3])\.mw$/.test(name))return 51400;
    if(/^R\d{3,10}\.(mca|pcm)$/.test(name))return 0xfe0000;
    if(name==="music.hwm")return 0x700000;
    return 0;
  }
  const nonce=()=>crypto.getRandomValues(new Uint32Array(1))[0]%(2**31-2)+1;
  function session(cable,exchange,progress,aborted){
    const panel=cable==="panel";
    const id=nonce(),digits=String(id%10000).padStart(4,"0");
    let seq=0,started=false;
    const message=(what,n,size)=>progress(what+" · "+Math.floor(n*100/size)+" %");
    async function command(op,body=new Uint8Array()){
      const request=new Uint8Array(10+body.length);
      request[0]=126;request[1]=op.charCodeAt(0);put(request,2,id);put(request,6,seq);request.set(body,10);
      if(request.length>(panel?8202:cable?266:172))throw bad();
      for(let turn=0;turn<(op==="X"?1:3);turn++){
        if(op!=="X"&&aborted())throw Error("S’ha aturat la transferència. Revisa els canvis ja confirmats.");
        const timeout=op==="X"?700:"FW".includes(op)?40000:"IU".includes(op)?7800:2600;
        const reply=await exchange(request,timeout);
        if(!match(reply,request))continue;
        if(reply.length>(panel?8203:cable?1036:172))throw bad();
        const status=reply[10];
        if(op!=="V")seq++;
        if("GPU".includes(op))started=status===0||status===1;
        if(status===0||status===1&&"GPUF?".includes(op)||status===6&&op==="I"||status===13&&op==="W")
          return {status,data:reply.subarray(11)};
        started=false;throw Error(errors[status]||bad().message);
      }
      throw Error("No s’ha rebut resposta. Desbloqueja la Mica i comprova la versió i la connexió.");
    }
    async function consent(reply){
      const until=Date.now()+46000;
      while(reply.status===1){
        if(Date.now()>until)throw Error("Ha caducat la confirmació del rellotge.");
        await new Promise(resolve=>setTimeout(resolve,320));
        reply=await command("?");
      }
      if(reply.status!==0||reply.data.length)throw bad();
    }
    async function begin(write,files){
      progress("Comprova el codi "+digits+" a la Mica i toca «"+(write?"Restaura":"Permet")+"».");
      await consent(await command(write?"P":"G",Uint8Array.of(Number(files))));
    }
    async function check(value){
      const result=await command("F");
      if(result.status||result.data.length!==4||get(result.data,0)!==value)throw bad();
    }
    async function upload(bytes,title){
      const step=panel?8192:cable?256:160;
      for(let i=0;i<bytes.length;i+=step){
        const part=bytes.subarray(i,i+step);
        await command("D",part);
        message(title,i+part.length,bytes.length);
      }
    }
    async function collect(files=false){
      await begin(false,files);
      const entries=new Map();let total=0;
      for(let i=0;i<=116;i++){
        const info=await command("I");
        if(info.status===6){
          if(!i)throw bad();
          await command("E");started=false;
          const state=JSON.parse(reader.decode(entries.get("settings.json")));
          entries.delete("settings.json");
          return {state,entries};
        }
        if(info.data.length<5||info.data.length>40)throw bad();
        const length=get(info.data,0),name=reader.decode(info.data.subarray(4));
        if(!length||length>limit(name)||entries.has(name)||(!i&&name!=="settings.json")||
           (i&&!files)||(total+=length)>32*1024*1024)throw bad();
        const bytes=new Uint8Array(length);
        for(let at=0;at<length;){
          const {data}=await command("R");
          if(!data.length||data.length>length-at)throw bad();
          bytes.set(data,at);at+=data.length;message("Llegint "+(i?name:"els ajustos"),at,length);
        }
        await check(crc(bytes));entries.set(name,bytes);
      }
      throw bad();
    }
    async function restore(fields,entries=new Map()){
      const list=new Map(entries);
      if(list.has("settings.json")||list.size>115)throw bad();
      if(Object.keys(fields).length)list.set("settings.json",utf8.encode(JSON.stringify(fields)));
      if(!list.size)throw bad();
      const items=Array.from(list,([name,data])=>{
        if(!data.length||data.length>limit(name))throw bad();
        const key=utf8.encode(name),info=new Uint8Array(8+key.length),sum=crc(data);
        put(info,0,data.length);put(info,4,sum);info.set(key,8);
        return {name,data,info,sum};
      });
      // Content first, so a selected watch face exists before referencing it.
      await begin(true,!!entries.size);
      for(const {name,data,info,sum} of items){
        const {status}=await command("W",info);
        if(status===13)continue;
        await upload(data,"Restaurant "+(name==="settings.json"?"els ajustos":name));await check(sum);
      }
      await command("E");started=false;
    }
    async function version(){
      const {data}=await command("V");
      if(data.length!==9||data[8]>1)throw bad();
      return {base:get(data,0),beta:get(data,4),charged:!!data[8]};
    }
    async function update(header,image,code){
      if(header.length!==132||image.length!==get(header,12))throw bad();
      const check=digits+" · SHA-256 "+code;
      progress("Compara "+check+" i autoritza l’actualització a la Mica.");
      const first=await command("U",header);
      if(first.status!==1)throw bad();
      await consent(first);
      await upload(image,"Enviant l’actualització");
      const result=await command("F");
      if(result.status!==1)throw bad();
      progress("Compara "+check+" i toca «Reinicia» al rellotge per acabar.");
      await consent(result);started=false;
    }
    async function close(){
      if(started)try{await command("X")}catch{}
      started=false;
    }
    return {collect,restore,version,update,close};
  }
  return {session,match,serial,crc,nonce,get,put,limit};
})();
