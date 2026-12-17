// Optional, foreground-only relay. Never request the Mac microphone here.
// Receive one complete PTT clip before disclosing it to the selected bridge.
// Reject missing/reordered packets instead of sending a partial question.
const wristPCM=()=>new Uint8Array(g.memory.buffer,g.webPCM(),960);
const wristBlock=()=>new Uint8Array(g.memory.buffer,g.webADPCM(),165);
function wristUI(){
  const allowed=bridgeState.running&&radio?.verified;
  $("wristEnabled").disabled=!allowed||notes.busy()||btBusy()||!!call&&!call.wrist;
  $("wristHint").textContent=!allowed?"Activa el pont a Veu per fer servir el micròfon del rellotge.":
    $("wristEnabled").checked?"Mantén premuda la mascota al canell. En deixar-la anar, la pregunta anirà al pont. Deixa aquesta pestanya visible.":
    "Envia les preguntes del rellotge al pont actiu. Només mentre aquesta pàgina sigui visible. La resposta es llegeix o se sent al canell.";
}
function disableWrist(){
  $("wristEnabled").checked=false;
  if(call?.wrist)closeWrist(call);
  feedback("wristStatus");wristUI();
}
function wristReady(dev){
  return dev===radio&&dev.verified&&dev.device.gatt.connected&&bridgeState.running&&
    tab==="ble"&&!document.hidden&&$("wristEnabled").checked&&!notes.busy()&&!btBusy()&&!profileBusy&&!voiceBusy&&
    !usb&&!media&&!houseBusy&&!studio?.busy;
}
async function endPeripheral(dev,error){
  if(dev!==radio||dev.working||dev.writing||studio?.busy)return;
  try{
    if(error)await writeGATT(dev,enc.encode("A"+clip(error,125)));
    if(!call?.wrist)await writeGATT(dev,enc.encode("D"));
  }catch{}
}
function closeWrist(turn,reason="Torn aturat.",failed=false,signal=true){
  if(call!==turn)return;
  call=null;turn.terminal=true;
  if(!turn.released)turn.wrist.skipped=true;
  clearTimeout(turn.timeout);turn.controller.abort();
  if(turn.remote)finishRemote(turn.id);
  for(const frame of turn.frames)frame.fill(0);
  turn.pending.length=turn.frames.length=0;turn.tail.fill(0);g.webResetAudio();
  // A local cancellation can cross an in-flight write. Signal D as soon
  // as the write completes, unless a newer wrist turn has started.
  if(signal&&turn.released){
    const dev=turn.wrist;
    (async()=>{
      for(let i=0;i<60&&dev===radio&&dev.writing;i++)await delay(40);
      if(!call&&dev===radio)await endPeripheral(dev,failed?"Revisa Mica Web":"");
    })();
  }
  controlsBLE();feedback("wristStatus",reason,failed);
}
function startWrist(dev,command){
  if(call?.wrist)closeWrist(call,"Torn interromput.",false,false);
  dev.skipped=true;
  if(call||!wristReady(dev)||!/^B(ca|en|es|it)T?$/.test(command))return;
  dev.skipped=false;g.webResetAudio();nextIdle(dev);
  const turn=call={id:randomID(),seq:0,pending:[],generation:bridgeState.generation,controller:new AbortController(),
    wrist:dev,lang:command.slice(1,3),spoken:!command.endsWith("T"),status:"Micròfon del rellotge",
    frames:[],samples:0,tail:new Uint8Array(),output:0,clock:0};
  turn.timeout=setTimeout(()=>failTurn(turn,Error("Falta el final de la pregunta.")),19000);
  controlsBLE();feedback("wristStatus","Escoltant al canell…");
}
function wristPacket(dev,tag,bytes){
  const k=String.fromCharCode(tag);
  if(k==="B"){
    if(bytes.length===3||bytes.length===4)startWrist(dev,String.fromCharCode(...bytes));
    return;
  }
  const turn=call;
  if(!turn||turn.wrist!==dev){
    if(k==="F"&&dev.skipped){dev.skipped=false;endPeripheral(dev,"Activa la veu a Mica Web")}
    return;
  }
  if(k==="I"||k==="X"){closeWrist(turn,"Conversa aturada al canell.",false,false);return}
  if(!wristReady(dev)){disableWrist();return}
  if(k==="V"){
    if(!turn.released&&bytes.length===165&&turn.frames.length<750){
      wristBlock().set(bytes);
      if(g.webDecode(turn.frames.length)){turn.frames.push(wristPCM().slice());return}
    }
    dev.skipped=true;
    closeWrist(turn,"Falta un fragment d’àudio. La pregunta s’ha descartat.",true);return;
  }
  if(k==="F"&&!turn.released&&bytes.length===1){
    turn.released=true;
    if(turn.frames.length<5){closeWrist(turn,"La pregunta és massa curta.",true);return}
    relayWrist(turn);return;
  }
  if(turn.released&&((k==="J"&&bytes.length===10)||(k==="K"&&bytes.length>9&&bytes.length<=160)))
    input(turn,k,bytes.subarray(1));
}
async function wristWrite(turn,data){
  liveTurn(turn);
  if(!wristReady(turn.wrist))throw cancelled();
  await writeGATT(turn.wrist,data);
  liveTurn(turn);
}
async function wristSpeech(turn,pcm,flush=false){
  if(!turn.spoken)return;
  let bytes=turn.tail.length?concat(turn.tail,pcm):pcm;
  if(bytes.length%2)throw Error("El pont ha lliurat àudio incomplet.");
  if(flush&&bytes.length%960)bytes=concat(bytes,new Uint8Array(960-bytes.length%960));
  let offset=0;
  while(offset+960<=bytes.length){
    if(turn.output>=3500)throw Error("La resposta de veu és massa llarga.");
    // Keep at most a short prefill in front of the watch's 20 ms player.
    const now=performance.now();
    if(!turn.clock||now-turn.clock>350)turn.clock=now;
    if(turn.clock>now+220)await delay(turn.clock-now-220);
    liveTurn(turn);
    wristPCM().set(bytes.subarray(offset,offset+960));g.webEncode(turn.output++);
    await wristWrite(turn,wristBlock().slice());turn.clock+=20;offset+=960;
  }
  turn.tail=bytes.slice(offset);
}
async function wristText(turn,value){
  let part="",count=0;
  const lines=[];
  for(const char of value){
    const n=enc.encode(char).length;
    if(count+n>154){lines.push(part);count=0;part=""}
    count+=n;part+=char;
  }
  if(part)lines.push(part);
  for(const [i,s] of lines.entries()){
    const mark=lines.length===1?"=":!i?"+":i===lines.length-1?".":"-";
    await wristWrite(turn,enc.encode("Z"+mark+s));
  }
}
async function wristResponse(turn,kind,bytes){
  liveTurn(turn);
  if(kind==="R"){turn.ready=true;pump(turn);return}
  if(kind==="H"||kind==="U")return;
  if(kind==="E")throw Error(errors[String.fromCharCode(bytes[0])]||errors.G);
  if(kind==="D"||kind==="Q"){
    turn.terminal=true;
    if(!turn.replied)throw Error(errors.N);
    await wristSpeech(turn,new Uint8Array(),true);
    await wristWrite(turn,enc.encode("D"));return false;
  }
  if(kind==="X"){turn.tail.fill(0);turn.tail=new Uint8Array();return}
  if(kind==="W"){
    if(bytes.length===10&&bytes[0]===63)await wristWrite(turn,concat(enc.encode("K"),bytes.subarray(1)));
    return;
  }
  if(kind==="J"&&bytes.length<=87){
    turn.status="Confirma al canell";micUI();
    await wristWrite(turn,concat(enc.encode("J"),bytes));return;
  }
  turn.replied=true;turn.status="Resposta al canell";micUI();
  if(kind==="V")return wristSpeech(turn,bytes);
  if(kind==="Z"&&bytes[0]===61&&bytes.length<=1841)return wristText(turn,text.decode(bytes.subarray(1)));
  if(kind==="A")return wristWrite(turn,enc.encode("A"+clip(text.decode(bytes),148)));
  throw Error("Resposta incompatible amb el rellotge.");
}
async function relayWrist(turn){
  clearTimeout(turn.timeout);turn.timeout=setTimeout(()=>failTurn(turn,Error(errors.O)),86000);
  turn.status="Esperant el pont";micUI();feedback("wristStatus","Pregunta rebuda. Esperant la resposta del pont.");
  try{
    for(let i=0;i<turn.frames.length;i+=4){
      const group=turn.frames.slice(i,i+4),pcm=new Uint8Array(960*group.length);
      group.forEach((f,j)=>{pcm.set(f,960*j);f.fill(0)});
      input(turn,"M",pcm);pcm.fill(0);
    }
    turn.frames.length=0;
    input(turn,"F");turn.remote=true;
    await packets("/web/voice",{id:turn.id,lang:turn.lang,spoken:turn.spoken},
      {generation:turn.generation,signal:turn.controller.signal},(k,b)=>wristResponse(turn,k,b));
    liveTurn(turn);
    if(!turn.terminal)throw Error(errors.G);
    turn.remote=false;closeWrist(turn,"Resposta enviada al canell.",false,false);
  }catch(e){if(call===turn)failTurn(turn,e)}
}
