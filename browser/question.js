// An explicit keyboard turn uses the paired agent and the watch's text
// reader. It never acquires an audio device or sends a transcript or calendar.
let keyboardLocked=false;
function resetKeyboard(){
  $("keyboard").open=false;
  $("query").value="";
  $("ask").disabled=true;
}
function keyboardUI(){
  const blocked=!!call||!!(g.state()&(4096|(1<<19)));
  $("query").disabled=blocked;
  $("ask").disabled=blocked||!$("query").value.trim()||$("speak").disabled;
  show("replyPlan",!blocked&&!!$("answer").textContent);
}
function lockKeyboard(){
  const locked=!!(g.state()&(4096|(1<<19)));
  if(locked===keyboardLocked)return;
  keyboardLocked=locked;
  if(locked){
    resetKeyboard();
    if(call?.typed)endCall();
    clearTurn();
  }
  keyboardUI();
}
function setupKeyboard(){
  $("ask").onclick=askByText;
  $("query").oninput=keyboardUI;
  $("replyPlan").onclick=()=>{
    if(call||!$("answer").textContent)return;
    const sel=getSelection(),block=$("answer");
    const selection=sel&&block.contains(sel.anchorNode)&&block.contains(sel.focusNode)?sel.toString().trim():"";
    if(!selection){feedback("voiceReport","Selecciona primer una frase de la resposta per preparar la cita.",true);return}
    try{agenda.draft(selection,"la resposta")}catch(e){feedback("voiceReport",e.message,true)}
  };
}
async function askByText(){
  const question=$("query").value.trim();
  const config=bridgeState;
  if(!question||!config.running||config.saved?.engine!=="agent"||call||document.hidden||tab!=="voice")return;
  if(!readyWatch||g.state()&(4096|(1<<19))||notes.busy()||media||usb||btBusy()||
    profileBusy||houseBusy||voiceBusy||studio?.busy||g.shopPage()===-2){
    feedback("voiceReport","Desbloqueja la Mica i acaba el canvi en curs abans d’escriure.",true);return;
  }
  const lang=spokenLang[settings().lang];
  if(!g.webIntent())go(0);
  clearTurn();
  const turn=call={id:randomID(),generation:config.generation,typed:true,controller:new AbortController(),
    pending:[],audio:new Set(),waiting:true,status:"Esperant l’agent…"};
  turn.timeout=setTimeout(()=>failTurn(turn,Error(errors.O)),120000);
  feedback("voiceReport");micUI();
  try{
    for(let i=0;i<60&&!g.webIntent();i++){await delay(24);liveTurn(turn)}
    if(!g.webQuestion())throw Error("Obre la pantalla de l’assistent i tanca els ajustos per escriure.");
    turn.waiting=false;
    voicePacket(turn,"U",enc.encode(question));
    $("query").value="";
    $("keyboard").open=false;
    feedback("voiceReport","Esperant la resposta de l’agent…");
    turn.remote=true;
    const data=await api("/web/question",{id:turn.id,lang,text:question,confirm:true},
      {generation:turn.generation,signal:turn.controller.signal});
    liveTurn(turn);
    turn.remote=false;
    const answer=data.answer?.trim();
    if(!answer)throw Error("L’agent no ha escrit cap resposta.");
    const short=answer.replace(/[\u0000-\u001f\u007f\s]+/gu," ").trim();
    if(!short)throw Error("Falta el text de la resposta.");
    const wrist=enc.encode(short).length>1840?clip(short,1837)+"…":short;
    voicePacket(turn,"A",enc.encode(short));
    voicePacket(turn,"Z",enc.encode("="+wrist));
    $("answer").textContent=answer;
    endCall(false);
    g.webReadReply();
    feedback("voiceReport",wrist===short?"":"La resposta completa és a sota.");
    if(tab==="voice"&&!document.hidden)$("captions").scrollIntoView({block:"nearest"});
  }catch(e){if(call===turn)failTurn(turn,e)}
}
