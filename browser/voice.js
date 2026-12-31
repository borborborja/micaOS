const talkFields=["provider","talk_model","talk_voice","brain","silence_ms","vad_threshold"];
const spokenLang=["en","es","ca","it"];
const errors={
  A:"El pont ha rebutjat la clau del rellotge.",B:"El pont està ocupat. Acaba el torn anterior.",
  G:"S’ha tallat la connexió. Comprova l’estat del pont i de la passarel·la.",
  L:"S’ha arribat al límit de peticions. Espera abans de tornar-hi.",
  N:"No s’ha entès la pregunta. Acosta’t al micròfon i torna-ho a provar.",
  O:"Ha vençut el torn. Revisa les accions abans de repetir-les.",
  P:"Aprova l’aparellament del pont a OpenClaw.",
  T:"El servei de veu no ha respost. Comprova Realtime i el proveïdor triat."
};
let localTarget="",catalogData=null,voiceBusy=false,voiceSeen=false;
function voiceOptions(){
  const o={engine:$("engine").value,host:$("addr").value.trim(),port:$("port").value,
    url:$("gateway").value.trim(),session:$("conversation").value.trim()};
  for(const key of talkFields)o[key]=$(key).value.trim();
  return o;
}
function validateGateway(value){
  try{
    const u=new URL(value);
    if(u.hostname&&!u.username&&!u.password&&!u.search&&!u.hash&&!value.includes("@")&&!/[\\\s?#]/.test(value)&&
      (u.protocol==="wss:"||(u.protocol==="ws:"&&["127.0.0.1","localhost","[::1]"].includes(u.hostname))))return value;
  }catch{}
  throw Error("Fes servir wss:// per a una passarel·la remota o ws://127.0.0.1:18789 al Mac. Escriu el token al seu camp.");
}
function setVoice(options={}){
  const o=["talk","agent"].includes(options?.engine)?options:{};
  $("engine").value=o.engine||"talk";
  $("addr").value=o.host||"127.0.0.1";$("port").value=o.port||"8765";
  $("gateway").value=o.url||"ws://127.0.0.1:18789";
  $("conversation").value=o.session||"agent:main:mica";
  talkFields.forEach(key=>$(key).value=o[key]||(key==="brain"?"agent-consult":""));
  resetKey();voiceEngine();
}
function resetKey(){
  localTarget="";$("gwKey").value="";show("macKey",false);show("keyRow",true);
  feedback("catalogInfo");catalogData=null;fillCatalog();
}
function voiceEngine(){
  const realtime=$("engine").value==="talk";
  show("realtime",realtime);
  $("voicePrivacy").textContent=realtime?
    "OpenClaw enviarà la veu al proveïdor Realtime configurat. El primer cop pot demanar que aprovis el pont.":
    "Whisper transcriu al Mac. L’agent rep el text i pot utilitzar les eines de la sessió. Configura el dictat al panell avançat.";
}
function fillCatalog(){
  const fill=(id,items)=>$(id).replaceChildren(...(items||[]).map(v=>new Option(v,v)));
  const providers=catalogData?.providers||[];
  const p=providers.find(v=>v.id===($("provider").value||catalogData?.active))||providers[0];
  fill("providers",providers.map(v=>v.id));
  fill("models",p?.models);fill("voices",p?.voicesByModel?.[$("talk_model").value]||p?.voices);
}
function updateReply(speech){
  all("[data-reply]").forEach(b=>{b.setAttribute("aria-pressed",+b.dataset.reply===(speech&1));b.disabled=!!call});
}
function showState(state){
  const fresh=!voiceSeen;
  const changed=state.generation!==bridgeState.generation;
  if(changed){disableWrist();resetKeyboard()}
  if(call&&changed)endCall();
  bridgeState=state;voiceSeen=true;
  paper.availability();
  const live=state.running,s=state.saved;
  if(fresh||live&&changed)setVoice(s);
  if(tab==="transfer"&&changed&&!usb)transferOptions();
  if(tab==="ble"&&changed&&radio?.verified&&!btBusy())transferOptions("bt-");
  show("voiceSetup",!live&&!direct);show("voiceLive",live);
  show("keyboard",live&&s.engine==="agent");
  $("connected").textContent=direct?webText("Control local"):live?"Pont connectat":"Sessió local";
  $("topStatus").querySelector(".dot").classList.add("on");
  $("voiceInfo").textContent=direct?"Per parlar amb OpenClaw des de l’ordinador, obre Mica Web amb el pont local. Al canell, pots utilitzar Pocket o el pont per Wi-Fi.":!live?"Connecta la passarel·la que atendrà les teves preguntes.":
    s.engine==="agent"?"Toca el micròfon per parlar o escriu una pregunta en silenci.":
    "Prem el micròfon i dona permís al navegador per escoltar-te.";
  if(live){
    $("activeEngine").textContent=s.engine==="talk"?"OpenClaw Realtime":s.engine==="agent"?"Agent d’OpenClaw":"Pont · "+s.engine;
    $("destination").textContent=[s.engine==="talk"||s.engine==="agent"?s.url+" · "+s.session:s.model,
      s.host+":"+s.port].filter(Boolean).join(" · ");
  }
  document.querySelector('nav [data-tab="voice"]').title=live?$("activeEngine").textContent+" · Connectat":"OpenClaw i micròfon del Mac";
  show("installer",!!state.installer);
  if(!call)micUI();
  wristUI();
}
async function refreshBridge(){
  if(voiceBusy||direct)return;
  try{
    const state=await api("/state");
    if(!voiceBusy)showState(state);
  }catch(e){
    $("connected").textContent="Pont inaccessible";$("topStatus").querySelector(".dot").classList.remove("on");
    feedback("voiceReport",e.message,true);
  }
}
async function configureVoice(action){
  if(voiceBusy)return;
  voiceBusy=true;$("voiceSetup").disabled=true;
  feedback("voiceReport",action==="stop"?"Aturant el pont…":"Comprovant la connexió amb OpenClaw…");
  try{
    if(action==="stop"){
      endCall();showState(await api("/stop"));feedback("voiceReport","Pont aturat.");return;
    }
    const o=voiceOptions();validateGateway(o.url);
    o.useMac=!!localTarget&&o.url===localTarget;o.secret=$("gwKey").value.trim();
    if(action==="catalog"){
      catalogData=await api("/catalog",o);
      fillCatalog();feedback("voiceReport");
      feedback("catalogInfo","Proveïdors disponibles · "+catalogData.providers.map(v=>v.id).join(", ")+". Tria’n un o deixa els camps en blanc.");
    }else{
      const state=await api("/start",o);
      showState(state);touchProfile();feedback("voiceReport","Pont actiu. El micròfon està apagat fins que premis el botó.");
      go(0);
    }
  }finally{voiceBusy=false;$("voiceSetup").disabled=false}
}
function setupVoice(){
  $("voiceSetup").addEventListener("change",e=>{
    if(e.target.id!=="gwKey")touchProfile();
  });
  operation("detect","voiceReport",async()=>{
    const result=await api("/web/detect");
    if(!result.url)throw Error("No s’ha trobat una passarel·la amb token a l’OpenClaw local. Escriu les dades manualment.");
    resetKey();$("gateway").value=localTarget=validateGateway(result.url);
    show("keyRow",false);show("macKey",true);touchProfile();
    feedback("voiceReport","Perfil local trobat. Revisa l’adreça i prem «Connecta OpenClaw».");
  });
  $("manualKey").onclick=resetKey;$("gateway").oninput=resetKey;
  $("engine").onchange=voiceEngine;
  $("provider").oninput=$("talk_model").oninput=fillCatalog;
  $("lan").onclick=()=>{$("addr").value=bridgeState.host||"127.0.0.1";touchProfile()};
  $("local").onclick=()=>{$("addr").value="127.0.0.1";touchProfile()};
  $("advanced").onclick=()=>window.open("/#"+session,"_blank","noopener,noreferrer");
  for(const [id,op] of [["connect","start"],["disconnect","stop"],["catalog","catalog"]])
    operation(id,"voiceReport",()=>configureVoice(op));
  setupKeyboard();
  $("forgetTurn").onclick=()=>clearTurn();
  $("speak").onclick=()=>{
    if(!bridgeState.running){showTab("voice");return}
    if(!call)startTurn(true);
    else if(call.listening)releaseMic(call);
    else endCall();
  };
  $("end").onclick=()=>{if(media)cancelMedia();if(call)endCall()};
}
function clearTurn(keepPress=false){
  $("question").textContent=$("answer").textContent="";show("captions",false);show("replyPlan",false);
  if(g&&!call&&keepPress!==true)g.webEnd(true);
}
function micUI(){
  const on=!!call,cam=media?.camera;
  show("inUse",!!cam||on);
  $("using").textContent=cam?(media.still?"Captures JPEG":"Càmera activa"):call?.status||"";
  show("meter",!!call?.mic);
  $("speak").dataset.on=String(on);
  for(const id of ["toWrist","toVirtual"])$(id).disabled=!!studio?.busy;
  $("speak").disabled=notes.busy()||!!media||!!usb||btBusy()||houseBusy||!!studio?.busy||profileBusy;
  $("speakLabel").textContent=on?(call.listening?"Envia":"Atura el torn"):bridgeState.running?"Parla amb la Mica":direct?webText("Configura la veu"):"Connecta la veu";
  $("forgetTurn").disabled=on;updateReply(g.voiceState());wristUI();
  keyboardUI();
}
const recorderCode=/*MIC_WORKLET*/;
function liveTurn(turn){
  if(call!==turn)throw cancelled();
}
function input(turn,kind,bytes=new Uint8Array()){
  if(call!==turn||turn.terminal)return;
  if(turn.pending.length>=320){failTurn(turn,Error("La connexió no pot seguir el ritme del micròfon."));return}
  turn.pending.push({kind,data:base64(bytes)});
  pump(turn);
}
async function pump(turn){
  if(!turn.ready||turn.sending||turn.terminal||turn!==call)return;
  turn.sending=true;
  try{
    while(turn.pending.length&&!turn.terminal&&turn===call){
      const packet=turn.pending.shift();
      const seq=turn.seq++;
      const result=await api("/web/input",{id:turn.id,seq,...packet},{signal:turn.controller.signal,generation:turn.generation});
      if(result.seq!==seq+1)throw Error("El pont ha perdut un fragment.");
    }
  }catch(e){if(!turn.terminal&&!turn.replied)failTurn(turn,e)}
  finally{turn.sending=false}
}
function quiet(turn){
  for(const s of turn.audio)try{s.stop()}catch{}
  turn.audio.clear();turn.next=0;
}
function stopTracks(turn){
  clearTimeout(turn.limit);
  for(const track of turn.stream?.getTracks()||[])track.stop();
  turn.stream=null;turn.mic=false;
  $("meter").value=0;
}
function unplug(turn){
  stopTracks(turn);
  turn.source?.disconnect();
  if(turn.recorder){
    turn.recorder.port.onmessage=null;turn.recorder.port.close();turn.recorder.disconnect();turn.recorder=null;
  }
  clearTimeout(turn.drain);
}
function releaseMic(turn,send=true){
  if(turn!==call||!turn.listening)return;
  turn.listening=false;
  if(!turn.mic){
    endCall(true);
    notify("El micròfon encara s’estava obrint. Torna a prémer quan tinguis el permís.",true);return;
  }
  stopTracks(turn);
  g.webTalk(0);g.webLevel(0);turn.status="Esperant resposta…";micUI();
  if(!send){unplug(turn);return}
  const finish=()=>{
    if(call!==turn||turn.flushed)return;
    turn.flushed=true;unplug(turn);
    if(turn.samples<2400){failTurn(turn,Error("La pregunta és massa curta. Parla una mica més estona."));return}
    if(!turn.replied)input(turn,"F");
  };
  turn.flush=finish;turn.drain=setTimeout(finish,260);
  turn.recorder.port.postMessage("final");
}
function endCall(clear=true){
  const turn=call;
  if(!turn)return;
  if(turn.wrist){closeWrist(turn);return}
  call=null;turn.controller.abort();turn.terminal=true;
  unplug(turn);quiet(turn);clearTimeout(turn.timeout);
  if(turn.remote){
    finishRemote(turn.id);
    if(turn.typed)feedback("voiceReport","Torn interromput. Revisa la sessió abans de tornar-lo a enviar.");
  }
  turn.pending.length=0;
  if(turn.ctx?.state!=="closed")turn.ctx?.close().catch(()=>{});
  g.webEnd(clear);micUI();
}
function audioError(error){
  return error.name==="NotAllowedError"?"Permet el micròfon al navegador i als ajustos de privacitat del Mac.":
    error.name==="NotFoundError"?"No s’ha trobat cap micròfon.":
    error.name==="NotReadableError"?"El micròfon està ocupat o el sistema n’ha denegat l’accés.":
    error.message||errors.G;
}
function failTurn(turn,error){
  if(call!==turn)return;
  if(turn.wrist){closeWrist(turn,error.message,true);return}
  const message=audioError(error);
  endCall();
  const b=enc.encode(clip(message,150));scratch().set(b);g.webMessage(69,b.length);
  feedback("voiceReport",message,true);notify(message,true);
}
// Share only the microphone and the 24 kHz worklet. The caller supplies
// the sink, so local notes cannot enter the assistant's packet queue.
async function openInput(turn,valid,receive,failure){
  if(!navigator.mediaDevices?.getUserMedia||!window.AudioContext||!window.AudioWorkletNode)
    throw Error("Obre la Mica a Chrome o Edge per utilitzar el micròfon.");
  turn.ctx=new AudioContext({latencyHint:"interactive"});
  const ctx=turn.ctx;
  await ctx.resume();if(!valid()||document.hidden)throw cancelled();
  const url=URL.createObjectURL(new Blob([recorderCode],{type:"text/javascript"}));
  try{await ctx.audioWorklet.addModule(url)}finally{URL.revokeObjectURL(url)}
  if(!valid()||document.hidden)throw cancelled();
  const stream=await navigator.mediaDevices.getUserMedia({video:false,audio:{
    channelCount:1,echoCancellation:true,noiseSuppression:true,autoGainControl:true
  }});
  if(!valid()||document.hidden){stream.getTracks().forEach(t=>t.stop());throw cancelled()}
  turn.stream=stream;
  for(const track of stream.getAudioTracks())track.onended=()=>{if(turn.mic)failure(Error("S’ha desconnectat el micròfon."))};
  turn.source=ctx.createMediaStreamSource(stream);
  turn.recorder=new AudioWorkletNode(ctx,"mica-input",{numberOfInputs:1,numberOfOutputs:1,outputChannelCount:[1]});
  turn.recorder.onprocessorerror=()=>failure(Error("No s’ha pogut preparar l’àudio."));
  turn.recorder.port.onmessage=({data})=>{if(valid())receive(data)};
  // Only the port receives microphone samples. The speaker node is silent.
  const sink=ctx.createGain();sink.gain.value=0;
  turn.source.connect(turn.recorder).connect(sink).connect(ctx.destination);
  turn.mic=true;
}
async function openAudio(turn){
  await openInput(turn,()=>call===turn,data=>{
    if(turn!==call||turn.flushed)return;
    if(data==="done"){turn.flush?.();return}
    if(turn.replied||turn.terminal)return;
    if(turn.mic){
      $("meter").value=Math.min(1,Math.sqrt(data.peak));
      g.webLevel(Math.round(data.peak*30000));
    }
    turn.samples+=data.block.byteLength/2;
    if(turn.samples<=25*24000)input(turn,"M",new Uint8Array(data.block));
    if(turn.samples>=25*24000)releaseMic(turn);
  },err=>failTurn(turn,err));
  liveTurn(turn);
  const ctx=turn.ctx;
  turn.gain=ctx.createGain();turn.gain.gain.value=settings().volume/100;turn.gain.connect(ctx.destination);
  turn.limit=setTimeout(()=>releaseMic(turn),25000);
  turn.status="Micròfon actiu";micUI();
}
function playSample(turn,data){
  if(!turn.spoken)return;
  const ctx=turn.ctx;
  if(!data.length||data.length%2||turn.next>ctx.currentTime+5)throw Error("Format o durada de veu incorrectes.");
  const buffer=ctx.createBuffer(1,data.length/2,24000),out=buffer.getChannelData(0);
  const raw=new DataView(data.buffer,data.byteOffset,data.length);
  let peak=0;
  for(let i=0;i<out.length;i++){
    out[i]=raw.getInt16(i*2,true)/32768;peak=Math.max(peak,Math.abs(out[i]));
  }
  const player=ctx.createBufferSource();
  player.buffer=buffer;player.connect(turn.gain);
  turn.audio.add(player);player.onended=()=>{turn.audio.delete(player);player.disconnect()};
  const when=Math.max(ctx.currentTime+.035,turn.next);player.start(when);
  turn.next=when+buffer.duration;g.webLevel(Math.round(peak*24000));
}
function voicePacket(turn,kind,bytes){
  liveTurn(turn);
  const mark=()=>{
    if(bytes.length>1841)return false;
    scratch().set(bytes);
    return g.webMessage(kind.charCodeAt(0),bytes.length);
  };
  if(kind==="R"){turn.ready=true;pump(turn);return}
  if(kind==="H")return;
  if(kind==="E")throw Error(errors[String.fromCharCode(bytes[0])]||errors.G);
  if(kind==="X"){quiet(turn);mark();return}
  if(kind==="Q"||kind==="D"){
    turn.terminal=true;
    if(turn.listening)releaseMic(turn,false);
    return false;
  }
  if(kind==="W"){
    if(bytes.length===10&&bytes[0]===63){
      scratch().set(bytes.subarray(1));const ptr=g.webFact();
      if(ptr)input(turn,"K",enc.encode(cText(g,ptr,160)));
    }
    mark();return;
  }
  if(["V","Z","J","A"].includes(kind)){
    turn.replied=true;
    if(turn.listening)releaseMic(turn,false);
    if(!turn.receiving){
      turn.status="La Mica respon";turn.receiving=true;micUI();
    }
  }
  if(kind==="V"){
    if(turn.spoken){playSample(turn,bytes);g.webMessage(86,0)}
    return;
  }
  if(kind==="J"){
    if(!mark())throw Error("La Mica ha rebutjat una petició de confirmació.");
    turn.status="Confirma a l’esfera";micUI();bringWatch();return;
  }
  if(kind==="U"||kind==="A"||kind==="Z"){
    const full=kind==="Z",value=text.decode(full?bytes.subarray(1):bytes);
    if(full){
      if(!mark())throw Error("La resposta no s’ha pogut llegir.");
      turn.full=true;
    }else{
      const brief=enc.encode(clip(value.replace(/\s+/g," "),150));
      scratch().set(brief);g.webMessage(kind.charCodeAt(0),brief.length);
    }
    if(kind==="U")$("question").textContent=value;
    else if(full||!turn.full)$("answer").textContent=value;
    show("captions",true);return;
  }
  throw Error("El pont ha enviat un missatge desconegut.");
}
async function startTurn(external=false){
  if(call||document.hidden)return;
  if(!bridgeState.running||notes.busy()||media||usb||btBusy()||houseBusy||profileBusy||studio?.busy){
    g.webEnd(true);
    notify(bridgeState.running?"Acaba la connexió o el canvi en curs.":"Obre Veu i connecta l’assistent.",true);return;
  }
  if(external&&!g.webIntent())go(0);
  clearTurn(!external);
  const o=settings();
  const turn=call={id:randomID(),seq:0,pending:[],generation:bridgeState.generation,controller:new AbortController(),
    audio:new Set(),spoken:!(o.speech&1),next:0,samples:0,waiting:true,listening:true,status:"Obrint el micròfon…"};
  turn.timeout=setTimeout(()=>failTurn(turn,Error(errors.O)),135000);
  feedback("voiceReport");micUI();bringWatch();
  try{
    if(external){
      for(let i=0;i<60&&!g.webIntent();i++){await delay(24);liveTurn(turn)}
      if(!g.webTalk(1))throw Error("Obre la pantalla de l’assistent i tanca els ajustos per parlar.");
    }else if(!g.webTalk(1))throw Error("Torna a obrir l’assistent.");
    turn.waiting=false;
    await openAudio(turn);liveTurn(turn);
    turn.remote=true;
    await packets("/web/voice",{id:turn.id,lang:spokenLang[o.lang],spoken:turn.spoken},
      {generation:turn.generation,signal:turn.controller.signal},(k,b)=>voicePacket(turn,k,b));
    liveTurn(turn);
    if(!turn.terminal)throw Error(errors.G);
    turn.remote=false;
    if(!turn.replied)throw Error(errors.N);
    if(turn.next>turn.ctx.currentTime)await delay(Math.ceil((turn.next-turn.ctx.currentTime)*1000)+75);
    liveTurn(turn);
    endCall(false);feedback("voiceReport","Torn acabat. El micròfon està apagat.");
  }catch(e){if(call===turn)failTurn(turn,e)}
}
function voiceTick(){
  const intent=g.webIntent();
  lockKeyboard();
  if(call?.wrist){if(intent===2)g.webEnd(true);return}
  if(!call){if(intent===2)startTurn();return}
  if(call.waiting)return;
  if(intent<2){endCall();return}
  if(intent===3&&call.listening){releaseMic(call);return}
  if(intent===2&&!call.listening){endCall();return}
  const choice=g.webChoice();
  if(choice)input(call,"J",enc.encode(cText(g,choice,10)));
}
