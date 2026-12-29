// Both the file and loopback builds run a single WASM guest. While editing,
// display the guest's isolated design surface inside the bezel, never next
// to the actual watch. Only the live surface accepts hardware gestures.
const MicaStage=(()=>{
  const byId=id=>document.getElementById(id);
  const stage=byId("stage"),screen=byId("screen"),bezel=byId("bezel");
  const mode=byId("screenSwitch"),live=byId("liveWatch"),preview=byId("tryDrawing");
  let owner=null,available=false,wanted=false,reserved=false,pending=false;
  // The compact mobile preview is sticky. Its current bounding box can be
  // hundreds of pixels below its flow position after scrolling the fields.
  // Align to the desk, once, after the workshop has picked its initial tab.
  function revealMode(editing){
    if(!matchMedia("(max-width:880px)").matches)return;
    requestAnimationFrame(()=>{
      if(screen.hidden===editing&&!mode.hidden)window.scrollTo({top:byId("desk").offsetTop});
    });
  }
  function show(){
    const canSwitch=available&&!pending&&!reserved;
    const editing=canSwitch&&wanted;
    mode.hidden=!canSwitch;
    if(owner)owner.hidden=!editing;
    if(editing===screen.hidden)return;
    screen.hidden=editing;
    stage.classList.toggle("editing",editing);
    byId("drawingHint").hidden=!editing;
    live.setAttribute("aria-pressed",String(!editing));
    preview.setAttribute("aria-pressed",String(editing));
    for(const id of ["boot","pwr"])byId(id).inert=editing;
    if(editing)revealMode(true);
  }
  const size=byId("expandDrawing");
  size.onclick=()=>{
    const full=stage.classList.toggle("expanded");
    size.setAttribute("aria-expanded",String(full));
    size.textContent=full?"Redueix":"Amplia";
    revealMode(true);
  };
  live.onclick=()=>{wanted=false;show();revealMode(false)};
  preview.onclick=()=>{wanted=true;show()};
  let dateKey="",lastCount=-1,dayKey="",dayGuest;
  const decode=new TextDecoder();
  const word=(g,address,n)=>decode.decode(new Uint8Array(g.memory.buffer,address,n)).split("\0")[0];
  const widgetTitles={D:"Avui",W:"Temps",A:"Notificacions",L:"Notes de veu",R:"Rellotges",B:"Bateria",V:"Assistent",H:"Casa",P:"Pomodoro",T:"Tasques"};
  const editorTitles=["","Edita l’inici","Mou la pàgina","Afegeix una esfera","Afegeix un giny"];
  const tips=["","Tria una pàgina amb les fletxes. Treu l’amaga de l’inici. Prem Desa per aplicar els canvis.",
    "Prem Abans o Després per moure la pàgina. Toca Fet i després Desa.",
    "Tria una esfera amb les fletxes. S’afegirà després de la pàgina seleccionada.",
    "Tria un giny amb les fletxes. Instal·la Pomodoro o Tasques per tenir-ne els ginys."];
  let lastHome="";
  function home(g,state){
    const status=g.homeState(),mode=status&255,code=String.fromCharCode((status>>8)&255);
    const order=word(g,g.homePreview(),21),key=[status,order].join();
    if(key!==lastHome){
      lastHome=key;
      screen.dataset.editor=String(mode);
      screen.dataset.pages=order;
      screen.dataset.current=status&&code!=="\0"?code:"";
      screen.dataset.position=mode?String(status>>16):"";
      const widgets=order.replace(/[0-9]/g,"").length,clocks=order.length-widgets;
      byId("homeSummary").textContent=mode?"Editant al rellotge · prem Desa per aplicar":
        widgets?clocks+(clocks===1?" esfera":" esferes")+" · "+widgets+(widgets===1?" giny":" ginys")+" · Canvia l’ordre":
        "Arrossega esferes i ginys per ordenar-los";
      byId("editHome").disabled=!!mode||!status;
    }
    const widget=(state&256)&&widgetTitles[code];
    return {key,mode,widget,label:mode?editorTitles[mode]:widget?"Giny · "+widget:"",
      tip:mode?tips[mode]:"Toca l’hora per tornar a l’esfera o mantén premut el giny per editar l’inici."};
  }
  function summary(g,state,epoch){
    const locked=!!(state&(4096|(1<<19)));
    const key=[locked,epoch,g.dayCount(),g.swipes(),g.dial(),state>>>31].join();
    if(dayGuest===g&&dayKey===key)return;
    dayGuest=g;dayKey=key;
    const type=locked?0:g.dayRead(),title=type?word(g,g.dayTitle(),79):"";
    const hint=type?word(g,g.dayWhen(),65):"";
    const update=(id,value)=>{if(byId(id).textContent!==value)byId(id).textContent=value};
    update("nowTitle",locked?"Mica bloquejada":title||"El meu dia");
    update("nowText",locked?"Desbloqueja-la al rellotge":hint||
      (g.webNoteStart?"Hora, agenda i notificacions":"Hora, temps i properes cites"));
    const icon=type===1?"#i-date":type?"#i-bell":"#i-sun";
    if(byId("nowIcon").getAttribute("href")!==icon)byId("nowIcon").setAttribute("href",icon);
    if(byId("manageAgenda"))byId("manageAgenda").disabled=locked;
    byId("nowCard").disabled=locked;
  }
  const formatDay=new Intl.DateTimeFormat("ca-ES",{weekday:"long",day:"numeric",month:"long",timeZone:"UTC"});
  return {
    home,
    overview(g,state){
      const epoch=g.now?.()||Math.floor((Date.now()-new Date().getTimezoneOffset()*60000)/1000);
      summary(g,state,epoch);
      const key=Math.floor(epoch/86400);
      if(dateKey!==key){
        dateKey=key;byId("todayDate").textContent=formatDay.format(new Date(epoch*1000));
      }
      const n=(state&(4096|(1<<19)))?0:g.alertCount();
      if(lastCount!==n){
        lastCount=n;byId("alertBadge").textContent=String(n);
        byId("alertBadge").hidden=n===0;
      }
    },
    attach(frame){
      if(owner)owner.remove();
      owner=frame;frame.hidden=true;
      bezel.append(frame);available=pending=wanted=false;show();
      return {
        update(enabled,busy,title,editing=false) {
          if(owner!==frame)return;
          byId("drawingTitle").textContent=title||"Disseny";
          if(busy&&!pending)wanted=false;
          if(enabled&&(!available||editing)&&!busy)wanted=true;
          available=enabled;pending=busy;show();
        },
        close(){
          if(owner!==frame)return;
          available=pending=wanted=false;show();
          frame.remove();owner=null;
        }
      };
    },
    reserve(flag){
      if(reserved===!!flag)return;
      reserved=!!flag;show();
    },
    live(){wanted=false;show()}
  };
})();
