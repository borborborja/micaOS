// The session note editor is independent from Pocket's persistent notebook.
// Local highlights are verbatim, not a model response or an instruction queue.
const paper=(()=>{
  let item=null,key=0,task=null,debounce=0,poll=0;
  const editor=$("paperText");
  const report=(msg="",bad=false)=>feedback("paperMessage",msg,bad);
  function excerpts(){
    clearTimeout(debounce);
    const list=$("paperQuotes");list.replaceChildren();show("paperPoints",false);
    if(!item||!editor.value.trim())return;
    // Respect decimal separators, times, initials and sentence boundaries in
    // the chosen language. Stop iterating once the ranking budget is reached.
    const text=editor.value.slice(0,120000),clean=[];
    const phrases=typeof Intl.Segmenter==="function"
      ?new Intl.Segmenter($("paperLanguage").value||"ca",{granularity:"sentence"}).segment(text)
      :text.split(/(?<=[.!?])\s+|\n+/u);
    for(const part of phrases){
      const s=(typeof part==="string"?part:part.segment).trim();
      if(s.length>=15&&s.length<=330)clean.push(s);
      if(clean.length===1400)break;
    }
    const scores=new Map(),ignored=/^(aquest|aquesta|perquè|com|quan|del|dels|les|una|que|per|amb|donde|esta|este|para|that|this|then|them|have|with|from|will|sono|come|della|delle|abbiamo)$/iu;
    const rows=[...new Set(clean)].map((s,order)=>{
      const words=new Set((s.toLowerCase().match(/\p{L}{4,}/gu)||[]).filter(w=>!ignored.test(w)));
      for(const w of words)scores.set(w,(scores.get(w)||0)+1);
      return {s,order,words};
    });
    if(rows.length<2)return;
    for(const row of rows){
      const taskHint=/\b(acordem|decidim|caldrà|pendent|termini|demà|decidimos|pendiente|agreed|deadline|action|tomorrow|abbiamo deciso|scadenza)\b|(?:^|\s)(?:cal|hem de|s’ha de|hay que|we need to|dobbiamo)\s|\d{1,2}[:/]\d{2}/iu;
      let rank=0;
      for(const word of row.words)rank+=Math.log(scores.get(word));
      row.score=rank/Math.sqrt(row.words.size||1)+(taskHint.test(row.s)?2:0);
    }
    const selected=rows.sort((a,b)=>b.score-a.score).slice(0,3).sort((a,b)=>a.order-b.order);
    for(const row of selected)list.append(node("li",row.s));
    show("paperPoints",true);
  }
  function availability(){
    clearTimeout(poll);
    if(!item)return;
    const {stt,model,downloaded,choices,dictation,saved,running}=bridgeState;
    const info=choices?.find(x=>x.id===dictation),installed=stt&&model==="available";
    const agent=running&&saved?.engine==="agent";
    const hasText=!!editor.value.trim(),loading=model==="downloading";
    $("paperDictate").disabled=!!task||!installed;
    $("paperLanguage").disabled=!!task;
    editor.readOnly=!!task;
    show("paperInstall",!installed);
    show("paperDownload",!installed&&stt&&!loading&&!!info);
    $("paperModel").textContent=!stt?"Falten eines de dictat. Obre la versió completa de Mica Web al Mac.":
      loading?"Baixant el dictat al Mac · "+Math.floor(downloaded/1048576)+" MiB":
      info?"Model local · "+info.label+" · "+info.size+" MiB":"Obre Veu i configura el dictat local.";
    if(loading)poll=setTimeout(refreshBridge,1400);
    show("paperStop",!!task);$("paperErase").disabled=!!task||(!hasText&&!item.summary);
    $("paperExport").disabled=!hasText;
    $("paperPlan").disabled=!hasText||!!task;
    $("answerPlan").disabled=!!task;
    $("paperDestination").textContent=agent?"Agent · "+saved.url+" · "+saved.session:
      "Per demanar un resum, connecta l’agent d’OpenClaw a Veu i torna a aquesta nota. El dictat local funciona independentment.";
    $("paperAsk").disabled=!!task||!hasText||!agent;
    $("paperAnswer").textContent=item.summary||"";
    show("paperResult",!!item.summary);
  }
  function change(){
    if(!item)return;
    item.text=editor.value;item.textDirty=!!editor.value;
    if(item.summary)report("El text ha canviat. El resum correspon a la versió enviada.");
    clearTimeout(debounce);debounce=setTimeout(excerpts,220);
    availability();
  }
  function release(t){
    if(task!==t)return;
    task=null;t.controller.abort();
    if(t.type==="transcript")api("/web/forget-note",{id:t.id},{keepalive:true}).catch(()=>{});
    else if(!t.done)finishRemote(t.id);
    availability();
  }
  function begin(type){
    task={type,id:randomID(),controller:new AbortController(),lang:$("paperLanguage").value};
    availability();return task;
  }
  async function transcribe(){
    if(!item||task||g.state()&4096||notes.busy())return;
    if(editor.value.trim()&&!confirm("El dictat substituirà el text d’aquesta nota. Vols continuar?"))return;
    const t=begin("transcript"),signal=t.controller.signal;
    report("Preparant l’àudio al Mac…");
    try{
      const response=await fetch("/web/transcribe",{method:"POST",headers:{"X-Mica-Session":session,
        "X-Mica-Job":t.id,"X-Mica-Language":t.lang,"Content-Type":"application/octet-stream"},
        body:item.wav,signal,cache:"no-store",redirect:"error",credentials:"omit",referrerPolicy:"no-referrer"});
      const result=await response.json();
      if(!response.ok||result.id!==t.id)throw Error(result.error||"Revisa el model de dictat.");
      while(t===task){
        const data=await api("/web/transcript",{id:t.id},{signal});
        if(t!==task)return;
        if(data.stage==="done"){
          if(!data.text?.trim())throw Error("No s’ha detectat text.");
          editor.value=data.text;change();
          report("Dictat acabat. Revisa noms i dates abans de desar o enviar el text.");return;
        }
        if(data.stage==="error"||data.stage==="cancelled")throw Error(data.error||"Dictat cancel·lat.");
        report(data.stage==="dictate"?"Transcrivint al Mac · "+data.percent+" %":"Transcrivint al Mac…");
        await delay(550);
      }
    }catch(e){if(task===t)report(e.message||"No s’ha pogut transcriure la nota.",true)}
    finally{release(t)}
  }
  async function summarize(){
    const config=bridgeState,agent=config.saved;
    if(!item||task||g.state()&4096||!config.running||agent?.engine!=="agent")return;
    const start=editor.selectionStart,end=editor.selectionEnd;
    const excerpt=(end>start?editor.value.slice(start,end):editor.value).trim();
    if(!excerpt||excerpt.length>48000){report("Selecciona entre 1 i 48.000 caràcters.",true);return}
    const what=end>start?"El fragment seleccionat":"Tot el text";
    if(!confirm(what+" ("+excerpt.length+" caràcters) s’enviarà a "+agent.url+", sessió "+agent.session+
      ". L’agent pot utilitzar les seves eines i conservar el text. No s’envia l’àudio.\n\n"+
      excerpt.slice(0,250)+(excerpt.length>250?"…":"")+"\n\nVols enviar-lo per obtenir el resum?"))return;
    const t=begin("agent");
    report("Esperant la resposta de l’agent…");
    try{
      const data=await api("/web/summary",{id:t.id,confirm:true,lang:t.lang,text:excerpt},
        {generation:config.generation,signal:t.controller.signal});
      if(t!==task)return;
      t.done=true;
      if(!data.summary)throw Error("Falta el resum.");
      item.summary=data.summary;item.summaryDirty=true;
      report("Resum preparat. Contrasta les decisions i les tasques amb la gravació.");
    }catch(e){if(t===task)report(e.message,true)}
    finally{release(t)}
  }
  function save(summary){
    if(!item||g.state()&4096)return;
    const value=summary?item.summary:editor.value;
    if(!value)return;
    const a=document.createElement("a");
    const url=URL.createObjectURL(new Blob([value+"\n"],{type:"text/plain;charset=utf-8"}));
    const base=key?"R"+String(key).padStart(3,"0"):item.watch?audioImport.label(item):"audio";
    a.href=url;a.download="Mica-"+base+(summary?"-resum":"")+".txt";
    a.click();setTimeout(()=>URL.revokeObjectURL(url),20000);
    if(summary)item.summaryDirty=false;else item.textDirty=false;
  }
  function close(){
    if(task)release(task);
    clearTimeout(poll);clearTimeout(debounce);
    audioImport.hide();item=null;key=0;
    editor.value="";$("paperAnswer").textContent=$("paperTag").textContent="";
    $("paperQuotes").replaceChildren();$("paperAI").open=false;report();
  }
  function open(id,entry){
    close();key=id;item=entry;
    $("paperTag").textContent="R"+String(id).padStart(3,"0")+" · "+Math.ceil(entry.frames/24000)+" s";
    $("paperTitle").textContent=audioImport.title(entry);
    if(!id)audioImport.display();
    editor.value=entry.text||"";
    $("paperLanguage").value=entry.lang||spokenLang[settings().lang];
    $("paperAI").open=!!entry.summary;
    availability();excerpts();refreshBridge();
  }
  function setup(){
    $("paperDictate").onclick=transcribe;$("paperAsk").onclick=summarize;
    $("paperStop").onclick=()=>{if(task){release(task);report("Petició aturada.")}};
    $("paperLanguage").onchange=()=>{if(item){item.lang=$("paperLanguage").value;excerpts()}};
    $("paperDownload").onclick=async()=>{
      if(!confirm("Vols baixar i verificar el model de dictat al Mac?"))return;
      try{showState(await api("/model"))}catch(e){if(item)report(e.message,true)}
    };
    $("paperExport").onclick=()=>save(false);$("paperSaveAnswer").onclick=()=>save(true);
    $("paperPlan").onclick=()=>{
      if(!item||task)return;
      const selection=editor.value.slice(editor.selectionStart,editor.selectionEnd).trim();
      try{agenda.draft(selection||editor.value)}catch(e){report(e.message,true)}
    };
    $("answerPlan").onclick=()=>{
      if(!item?.summary||task)return;
      const sel=window.getSelection(),block=$("paperAnswer");
      const selection=sel&&block.contains(sel.anchorNode)&&block.contains(sel.focusNode)?sel.toString().trim():"";
      if(!selection){report("Selecciona primer una frase del resum per preparar la cita.",true);return}
      try{agenda.draft(selection)}catch(e){report(e.message,true)}
    };
    $("paperErase").onclick=()=>{
      if(!task&&item&&confirm("Esborrar el text i el resum de la pestanya? Es conserva la gravació.")){
        editor.value="";item.text=item.summary="";item.textDirty=item.summaryDirty=false;
        report();excerpts();availability();
      }
    };
    editor.oninput=change;
    window.addEventListener("pagehide",close);
  }
  return {open,close,setup,availability,id:()=>key};
})();
