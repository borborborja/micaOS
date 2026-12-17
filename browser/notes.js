// RAM only. No bridge calls, local storage, profile fields or persisted tracks.
// The guest's finite clip table (12 clips / 30 minutes total) is authoritative.
const notes=(()=>{
  const files=new Map(),sampleRate=24000;
  let take=null,input=null,player=null,pausedTimer=0,uiKey="",lastMode=-1;
  const busy=()=>!!(take||player||g?.noteState());
  const dirty=()=>!!take || audioImport.dirty() || [...files.values()].some(entry=>!entry.downloaded||entry.textDirty||entry.summaryDirty);
  const stamp=frames=>{
    if(frames>0&&frames<sampleRate)return "<1 s";
    const secs=Math.floor(frames/sampleRate);
    return pad(Math.floor(secs/60))+":"+pad(secs%60);
  };
  const id=()=>g.noteId(g.noteIndex());
  function wav(t){
    // WAVE PCM16LE with optional standard cue points, also available as CSV.
    const cues=t.marks.filter(f=>f<t.frames);
    const n=cues.length,bytes=2*t.frames,extra=n?12+24*n:0;
    const h=new DataView(new ArrayBuffer(44)),tail=new DataView(new ArrayBuffer(extra));
    const label=(d,i,s)=>new Uint8Array(d.buffer,i,4).set(enc.encode(s));
    const u32=(d,i,v)=>d.setUint32(i,v,true),u16=(i,v)=>h.setUint16(i,v,true);
    label(h,0,"RIFF");u32(h,4,36+bytes+extra);label(h,8,"WAVE");label(h,12,"fmt ");
    u32(h,16,16);u16(20,1);u16(22,1);u32(h,24,sampleRate);
    u32(h,28,sampleRate*2);u16(32,2);u16(34,16);label(h,36,"data");u32(h,40,bytes);
    if(n){
      label(tail,0,"cue ");u32(tail,4,extra-8);u32(tail,8,n);
      cues.forEach((f,i)=>{
        const k=12+24*i;
        u32(tail,k,i+1);u32(tail,k+4,f);label(tail,k+8,"data");u32(tail,k+20,f);
      });
    }
    return new Blob([h,...t.blocks,tail],{type:"audio/wav"});
  }
  function collectMarks(){
    if(!take)return;
    const total=g.noteMarks();
    for(let i=Math.min(16,total-take.seen)-1;i>=0;i--){
      const frame=g.noteMark(i)>>>0;
      if(frame<=take.frames&&take.marks.length<4096)take.marks.push(frame);
    }
    take.seen=total;
  }
  function disconnect(){
    const old=input;input=null;
    if(old){
      unplug(old);
      if(old.ctx&&old.ctx.state!=="closed")old.ctx.close().catch(()=>{});
    }
    $("noteLevel").value=0;
  }
  function finish(){
    clearTimeout(pausedTimer);pausedTimer=0;
    disconnect();
    const t=take;
    if(!t)return;
    collectMarks();take=null;
    const key=g.noteId(0);
    if(t.frames&&key&&!files.has(key)){
      files.set(key,{wav:wav(t),frames:t.frames,kind:t.kind,peaks:t.peaks,marks:t.marks.filter(f=>f<t.frames),downloaded:false});
    }
    for(const block of t.blocks)new Uint8Array(block).fill(0);
    t.blocks.length=0;
  }
  function stopPlayer(){
    if(!player)return;
    const {audio,url}=player;player=null;
    audio.onended=audio.onerror=null;audio.pause();audio.removeAttribute("src");audio.load();
    URL.revokeObjectURL(url);
  }
  function stop(reason="",bad=false){
    if(g?.noteState())g.webNoteStop();
    finish();stopPlayer();
    if(reason)notify(reason,bad);
  }
  function playback(){
    const item=files.get(id());
    if(!item){stop("No s’ha trobat aquesta nota a la pestanya.",true);return}
    const audio=new Audio(),url=URL.createObjectURL(item.wav);
    const job=player={audio,url};
    audio.src=url;audio.volume=settings().volume/100;
    audio.onended=()=>{if(player===job)stop()};
    const fail=()=>{if(player===job)stop("No s’ha pogut reproduir la nota. Pots baixar-ne el WAV.",true)};
    audio.onerror=fail;
    audio.play().catch(fail);
  }
  function blocked(){
    return !!(call||media||usb||btBusy()||profileBusy||studio?.busy||houseBusy||voiceBusy||document.hidden);
  }
  async function listen(){
    if(input||blocked()){if(!input)stop("Acaba primer la connexió en curs.",true);return}
    clearTimeout(tipTimer);feedback("watchFeedback");
    const part=input={},initial=g.noteState()===1;
    if(initial)take={frames:0,kind:g.noteKind(),blocks:[],peaks:[],marks:[],seen:0};
    clearTimeout(pausedTimer);pausedTimer=0;
    const active=()=>input===part&&!!take;
    const fail=e=>{if(active())stop(audioError(e),true)};
    part.limit=setTimeout(()=>fail(Error("S’ha esgotat el temps per donar permís al micròfon.")),30000);
    try{
      await openInput(part,active,data=>{
        if(!active()||!part.started||!data?.block||g.noteState()!==2)return;
        if(document.hidden||!(g.state()&2048)){stop();return}
        const n=Math.min(g.webNoteRoom(),data.block.byteLength/2);
        if(!n||!g.webNoteAudio(n,Math.round(data.peak*30000))){stop();return}
        take.blocks.push(data.block.byteLength===2*n?data.block:data.block.slice(0,2*n));
        take.peaks.push(Math.round(data.peak*30000));take.frames+=n;$("noteLevel").value=Math.min(1,Math.sqrt(data.peak));
        if(!g.webNoteRoom())stop("Has arribat als 30 minuts de notes. Baixa-les i allibera espai.");
      },fail);
      if(!active())return;
      clearTimeout(part.limit);
      if(document.hidden||(initial?!g.webNoteReady():g.noteState()!==2)){stop();return}
      part.started=true;uiKey="";
    }catch(e){fail(e)}
  }
function update(state,mode){
    const visible=!!(state&2048)&&!(state&(4096|(1<<19)|(1<<30)))&&((state>>>13)&7)<2;
    const entry=files.get(id()),active=mode>0;
    const clock=active?stamp(g.noteFrames()):entry?stamp(entry.frames):"";
    const key=[visible,mode,!!input,!!input?.started,id(),!!entry,clock,g.noteMarks(),g.noteCount(),g.noteKind()].join();
    if(key===uiKey)return;
    uiKey=key;
    if(lastMode!==mode){lastMode=mode;micUI()}
    $("screen").dataset.note=String(mode);
    show("speak",!visible);show("noteAction",visible);
    show("noteStrip",visible&&(active||entry));
    if(!visible)return;
    const primary=$("noteAction"),pending=!!input&&!input.started;
    primary.dataset.mode=$("noteStrip").dataset.mode=String(mode);
    primary.querySelector("span").textContent=pending?"Obrint…":
      ["Grava al Mac","Activa el micro","Pausa","Reprèn","Atura l’àudio"][mode];
    primary.disabled=pending||(!active&&(g.webNoteRoom()<sampleRate||g.noteCount()>=12));
    if(!active&&!entry)return;
    $("noteEnd").textContent=mode===1?"Cancel·la":"Desa";
    show("noteEnd",mode>0&&mode<4);
    show("noteDownload",!!entry&&!active);
    show("noteReview",!!entry&&!active);
    show("noteCues",!!entry?.marks.length&&!active);
    show("noteLevel",mode===2&&!pending);
    $("noteClock").textContent=clock;
    $("noteStatus").textContent=pending?"Permís del Mac":
      [("R"+String(id()).padStart(3,"0")),"Només local","Micròfon actiu","Micro apagat","Reproduint"][mode];
  }
  function tick(state){
    let mode=g.noteState();
    if((mode||take||player)&&(document.hidden||!(state&2048)||state&(4096|(1<<19)|(1<<30))||
        ((state>>>13)&7)>=2||blocked())){
      stop();mode=0;
    }
    if(mode===4){
      if(!player)playback();
      if(player){
        const {audio}=player,seek=g.webNoteSeek()>>>0;
        if(seek!==0xffffffff)audio.currentTime=seek/sampleRate;
        const pos=Math.floor(audio.currentTime*sampleRate);
        g.webNoteProgress(pos,files.get(id())?.peaks[Math.floor(pos/1920)]||0);
      }
    }else if(player)stopPlayer();
    if(mode===0&&take)finish();
    if(mode===3&&take&&!pausedTimer){
      disconnect();
      pausedTimer=setTimeout(()=>stop("Després de 15 minuts de pausa, la nota ha quedat a la pestanya."),g.webNotePauseLimit());
    }
    if(mode===2&&!input&&take)listen();
    collectMarks();
    // A confirmed deletion on the watch also drops the browser's audio.
    if(!mode&&files.size!==g.noteCount()){
      const present=new Set(Array.from({length:g.noteCount()},(_,i)=>g.noteId(i)));
      for(const key of files.keys())if(!present.has(key))files.delete(key);
    }
    if(tab==="paper"&&((paper.id()?!files.has(paper.id()):!audioImport.has())||state&(4096|(1<<19))||g.noteState()===1)){
      paper.close();showTab("start");
    }
    update(state,g.noteState());
  }
  function download(csv){
    const entry=files.get(id());
    if(!entry||busy()||g.state()&4096||!(g.state()&2048))return;
    const blob=csv?new Blob(["marca,mil·lisegons\n",entry.marks.map((f,i)=>(i+1)+","+Math.round(f*1000/sampleRate)+"\n").join("")],{type:"text/csv;charset=utf-8"}):entry.wav;
    const link=document.createElement("a"),url=URL.createObjectURL(blob);
    link.href=url;link.download="Mica-R"+String(id()).padStart(3,"0")+(csv?"-marques.csv":".wav");
    link.click();setTimeout(()=>URL.revokeObjectURL(url),20000);
    if(!csv)entry.downloaded=true;
  }
  function setup(){
    $("noteDownload").onclick=()=>download(false);
    $("noteReview").onclick=()=>{
      if(busy()||!files.has(id())||g.state()&4096||!(g.state()&2048))return;
      showTab("paper");
      if(tab==="paper")paper.open(id(),files.get(id()));
    };
    $("noteCues").onclick=()=>download(true);
    $("noteEnd").onclick=()=>{stop();draw()};
    $("noteAction").onclick=()=>{
      if(!(g.state()&2048)||g.state()&4096)return;
      const mode=g.noteState();
      if(!mode||mode===1){
        if(blocked()){notify("Acaba primer la connexió en curs.",true);return}
        if(mode||g.webNoteStart())listen();
      }else if(mode===4)stop();
      else g.webNotePause(mode===2);
      draw();
    };
  }
  function carry(guest){
    const fail=()=>new Error("No s’han pogut conservar les notes. Baixa-les i torna-ho a provar.");
    if(busy()||files.size!==g.noteCount()||guest.noteCount())throw fail();
    for(let i=0;i<files.size;i++){
      const key=g.noteId(i),entry=files.get(key);
      if(!entry||!guest.webRestoreNote(key,entry.frames,g.webNoteDate(i),entry.kind))throw fail();
    }
    paper.close();uiKey="";lastMode=-1;
  }
  function clear(){
    paper.close();audioImport.clear();stop();files.clear();uiKey="";lastMode=-1;
  }
  return {setup,tick,busy,stop,dirty,clear,carry,recording:()=>!!input?.mic,count:()=>files.size+Number(audioImport.has())};
})();
