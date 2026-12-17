// Read-only part of Pocket's L/G protocol. Voice and Studio share GATT.
// Never request a list on connect or resume a partial note across sessions.
const watchFiles=(()=>{
  let index=[],expiry=0;
  const status=(s="",bad=false)=>feedback("watchFileStatus",s,bad);
  const allow="Desbloqueja la Mica i toca «Comparteix les notes» a Bluetooth al rellotge. Torna a provar-ho amb la gravadora aturada.";
  const invalid="Transferència incompleta. S’ha descartat la còpia. Torna a connectar la Mica.";
  function empty(){
    clearTimeout(expiry);index=[];
    $("clipPicker").replaceChildren();show("filePick",false);
  }
  function stop(dev,reason){
    if(dev?.readerJob)dev.readerJob.finish(null,reason||invalid);
    empty();status();show("stopFile",false);
  }
  function changedTab(){
    if(radio?.readerJob)disconnectBLE(radio,"Còpia aturada. L’original es conserva al rellotge.");
    else{empty();status()}
    $("watchFiles").open=false;
  }
  function display(list){
    empty();index=list;
    for(const clip of list){
      const seconds=Math.floor(clip.frames/24000);
      const time=Math.floor(seconds/60)+":"+pad(seconds%60);
      const date=clip.utc>1704067200?new Date(clip.utc*1000).toLocaleDateString("ca-ES",{day:"numeric",month:"short"}):"";
      const choice=[audioImport.label(clip),audioImport.title(clip),date,time].filter(Boolean).join(" · ");
      $("clipPicker").add(new Option(choice,String(clip.id)));
    }
    show("filePick",list.length>0);
    expiry=setTimeout(()=>{if(!radio?.readerJob){empty();status("Torna a llegir la llista.")}},600000);
  }
  function receive(dev,tag,bytes){
    const handler=dev.readerJob;
    if(!handler)return false;
    const type=String.fromCharCode(tag);
    if(!"LGMOZX".includes(type))return false;
    try{handler.packet(type,bytes)}
    catch{handler.finish(null,invalid,true)}
    return true;
  }
  async function request(dev,clip){
    if(document.hidden||tab!=="ble"||dev.readerJob||dev.writing)throw Error("Torna a obrir Bluetooth.");
    disableWrist();clearTimeout(expiry);
    const list=[],marks=[],limit=18000000;
    let ext="",seq=0,n=0,bytes=null,timer,notify,markSize=0,updated=0;
    const result=new Promise(done=>{notify=done});
    function finish(value,error="",discard=false){
      if(dev.readerJob!==job)return;
      clearTimeout(timer);
      dev.readerJob=null;
      bytes?.fill(0);bytes=null;
      notify({value,error,discard});
    }
    function deadline(){
      clearTimeout(timer);
      timer=setTimeout(()=>finish(null,"El rellotge ha deixat de respondre. Torna’l a connectar.",true),14000);
    }
    function packet(k,block){
      if(document.hidden||tab!=="ble")return finish(null,invalid,true);
      if(k==="X")return finish(null,allow);
      if(!clip){
        if(k!=="L")throw Error();
        const value=text.decode(block);
        if(value==="L.")return finish(list);
        const row=/^L([1-9]\d{0,9}),([1-9]\d{0,9}),([0-4]),(\d{1,10})$/.exec(value);
        if(!row||list.length>=99)throw Error();
        const [,id,frames,kind,utc]=row.map(Number);
        if(id>4294967295||frames>259200000||utc>4294967295||list.some(m=>m.id===id))throw Error();
        list.push({id,frames,kind,utc});deadline();return;
      }
      if(k==="G"){
        if(ext||text.decode(block)!==(clip.kind===4?"Gwav":"Gogg"))throw Error();
        ext=clip.kind===4?"wav":"ogg";
        const max=clip.kind===4?44+clip.frames*4:65536+Math.ceil(clip.frames/480)*80;
        bytes=new Uint8Array(Math.min(limit,max));deadline();return;
      }
      if(!ext)throw Error();
      if(k==="Z"){
        const body=bytes.subarray(0,n);
        if(text.decode(block)!=="Z"+n+","+crc(body)||audioImport.formatOf(body,n)!==ext||
          (ext==="wav"&&n!==44+clip.frames*4))throw Error();
        const wav=new Blob([body],{type:"audio/"+ext});
        return finish({...clip,watch:true,ext,wav,marks,name:"Mica-"+audioImport.label(clip)+"."+ext});
      }
      if((k!=="M"&&k!=="O")||block.length<3||block[1]!==seq)throw Error();
      seq=(seq+1)&255;
      const data=block.subarray(2);
      if(k==="M"){
        if(n||ext!=="ogg"||(markSize+=data.length)>500000)throw Error();
        const raw=text.decode(data);
        if(!/^\d{1,9}\n$/.test(raw))throw Error();
        const ms=Number(raw);
        if(ms*24>=clip.frames||(marks.length&&marks.at(-1)>=ms))throw Error();
        marks.push(ms);
      }else{
        if(n+data.length>bytes.length)throw Error();
        bytes.set(data,n);n+=data.length;
      }
      if(performance.now()-updated>250){
        updated=performance.now();status("Copiant la nota · "+format(n));
      }
      deadline();
    }
    const job=dev.readerJob={finish,packet};
    show("stopFile",true);deadline();
    status(clip?"Obrint la nota…":"Llegint la llista…");
    try{
      await writeGATT(dev,enc.encode(clip?"G"+clip.id:"L"));
    }catch{finish(null,allow)}
    const {value,error,discard}=await result;
    show("stopFile",false);
    if(error){
      empty();
      if(discard)disconnectBLE(dev,error);
      else if(dev===radio)status(error,true);
      throw Error(error);
    }
    connectedBLE(dev);return value;
  }
  function setup(){
    $("listFiles").onclick=()=>runBLE("listFiles",async dev=>{
      empty();const list=await request(dev,null);
      display(list);
      const msg=list.length?"Tria una nota per copiar-la al Mac.":"No hi ha cap nota desada al rellotge.";
      status(msg);return msg;
    });
    $("stopFile").onclick=changedTab;
    $("readFileBLE").onclick=async()=>{
      const dev=radio,clip=index.find(c=>c.id===+$("clipPicker").value);
      if(!clip||!dev||btBusy()||!audioImport.replace())return;
      let next;
      await runBLE("readFileBLE",async current=>{
        next=await request(current,clip);
        return "Còpia verificada. L’original queda al rellotge.";
      });
      if(next&&dev===radio&&tab==="ble"&&!document.hidden)audioImport.accepted(next);
    };
  }
  return {setup,receive,stop,changedTab};
})();
