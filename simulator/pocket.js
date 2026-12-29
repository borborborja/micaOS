// Event and notification fixtures never read the computer's own calendar.
function pocketDemo(g,el,go,canvas){
  const wrapper=el("pocket"),form=el("bond"),code=el("pairCode");
  const controls=document.querySelector(".actions");
  let previous=-1,previousPin=0,declined=0,lastToken=0,showing=false,tries=0,workAt,homeAt;
  const report=text=>{el("phoneReport").textContent=text};
  const action=(n,val=0)=>g.pocketAction(n,val);
  const bytes=new TextEncoder();
  const standard=canvas.getAttribute("aria-label");
  function send(text){
    const raw=bytes.encode(text);
    if(raw.length>172)return false;
    const frame=new Uint8Array(g.memory.buffer,g.frameAddress(),180);
    frame.fill(0);frame.set(raw);
    return g.sendFrame();
  }
  const reveal=on=>{
    el("wakeDetails").hidden=!on;
    el("showAlarms").setAttribute("aria-expanded",String(on));
    el("showAlarms").textContent=on?"Tanca":"Prova-les";
    if(on)report("");
  };
  let plan=null,ring=false,waiting=false,proposed=location.hash==="#alarmes",errorReason="";
  const at=t=>new Date(t*1000).toISOString().slice(11,16);
  const eventTime=(t,i)=>{
    const date=new Date(t*1000).toISOString();
    return (i===0?"Cada dia":i===7?"Ajornada":date.slice(8,10)+"/"+date.slice(5,7))+" · "+at(t);
  };
  const events=()=>plan?plan.slice(5).map((t,i)=>({t,i})).filter(x=>x.t>0).sort((a,b)=>a.t-b.t):[];
  const prompt=t=>{el("wakePrompt").textContent=t};
  function showPlan(){
    if(!plan)return;
    const list=el("wakeList"),items=events();
    el("armBoth").hidden=true;el("wakeControls").hidden=false;
    el("wakeVoice").selectedIndex=plan[4];
    el("wakeDailyOff").hidden=!plan[3];
    list.replaceChildren();
    for(const {t,i} of items) {
      const row=document.createElement("div");row.className="alarmLine";
      row.textContent=eventTime(t,i);
      if(i){
        const remove=document.createElement("button");remove.textContent="Esborra";remove.className="textBtn";
        remove.setAttribute("aria-label","Esborra l’alarma "+eventTime(t,i));
        remove.onclick=()=>syncWake("Ux"+plan[0]+","+i+","+t);row.append(remove);
      }
      list.append(row);
    }
    el("wakeJump").hidden=!items.length;
    prompt(errorReason||(items.length?"Compartides. Avança a la primera alarma.":"Tria l’hora i la freqüència."));
    errorReason="";
  }
  function syncWake(frame){
    if(waiting)return;
    if(!send(frame)){prompt("Desbloqueja la Mica i torna-hi.");return}
    waiting=true;
  }
  const clockValue=()=>{
    const field=el("wakeMinute");
    if(!field.reportValidity())return null;
    const [h,m]=field.value.split(":").map(Number);
    return h*60+m;
  };
  el("showAlarms").onclick=()=>reveal(el("wakeDetails").hidden);
  el("armBoth").onclick=()=>syncWake("U?5b5b123456789abc");
  el("wakeClock").onclick=()=>action(9);
  el("wakeVoice").onchange=()=>syncWake("U~"+plan[0]+","+el("wakeVoice").selectedIndex);
  el("wakeOnce").onclick=()=>{
    const v=clockValue();if(v!==null)syncWake("U+"+plan[0]+","+v);
  };
  el("wakeDaily").onclick=()=>{
    const v=clockValue();if(v!==null)syncWake("U="+plan[0]+","+v+",1");
  };
  el("wakeDailyOff").onclick=()=>syncWake("U="+plan[0]+","+plan[2]+",0");
  el("wakeJump").onclick=()=>{
    const first=events()[0];
    if(first&&!action(8,first.t))prompt("Comprova el bloqueig del rellotge.");
  };
  function signal(later){
    const event=events().find(x=>x.t<=g.now());
    if(!event)return;
    syncWake((later?"UZ":"US")+event.i+","+event.t+(later?","+(g.now()+300):""));
  }
  el("wakeStop").onclick=()=>signal(false);
  el("wakeDelay").onclick=()=>signal(true);
  function alarms(active,locked){
    el("wakeBox").hidden=!active;
    if(!active)return;
    if(proposed){
      reveal(true);proposed=false;el("phoneReport").textContent="";
    }
    if(!el("wakeMinute").value)el("wakeMinute").value=at(g.now()+180);
    const n=g.wakeAnswer(),awake=!!g.wakeActive();
    if(n){
      const packet=new TextDecoder().decode(new Uint8Array(g.memory.buffer,g.frameAddress(),n));
      if(packet.startsWith("U=")){
        plan=packet.slice(2).split(",").map(Number);
        waiting=false;showPlan();
      }else if(packet==="U!confirm"){
        prompt("Comprova el codi 455740 i toca Vincula al rellotge.");
        el("armBoth").hidden=true;
      }else if(packet.startsWith("U!")){
        errorReason=({"U!duplicate":"Ja existeix aquesta alarma.","U!full":"No queden places lliures.",
          "U!no":"S’ha cancel·lat la vinculació.","U!off":"Alarmes desvinculades."})[packet]||"Revisa l’hora i torna-hi.";
        prompt(errorReason);waiting=false;
        if(!plan||packet==="U!off"){
          el("armBoth").hidden=false;el("wakeControls").hidden=true;plan=null;errorReason="";
        }
      } else if(/^U[SZ]/.test(packet)){
        const [slot,time,delay]=packet.slice(2).split(",").map(Number);
        errorReason=delay?"Ajornada a les "+at(delay)+" als dos dispositius.":"Alarma aturada als dos dispositius.";
        if(locked)prompt(errorReason);
        waiting=!locked;
        send("UA"+slot+","+time);
      }
    }
    if(plan && (awake!==ring || n)){
      el("wakeEdit").hidden=awake||locked||waiting;
      el("wakeRing").hidden=!awake;
      if(awake){
        reveal(true);
        prompt("Sona l’alarma de les "+at(g.now())+". Atura-la aquí o al rellotge.");
      }
    }
    ring=awake;
  }
  function times(){
    const fmt=n=>new Date(n*1000).toISOString().slice(11,16);
    el("workAt").textContent=fmt(workAt);
    el("homeAt").textContent=fmt(homeAt);
  }
  function sync(){
    const items=[];
    if(el("work").checked)items.push([workAt,"Reunió d’equip","Estudi"]);
    if(el("home").checked)items.push([homeAt,"Berenar","Parc"]);
    items.sort((a,b)=>a[0]-b[0]);
    const id=++lastToken;
    const location=el("location").checked;
    if(!send("C+"+id+","+items.length+(items.length&&el("lead").checked?",10":""))||
      !items.every(([at,what,where],i)=>send("E+"+id+","+i+","+at+","+(at+1800)+",0\t"+what+"\t"+(location?where:"")))||
      !send("C="+id)){
      report("Desbloqueja la Mica i torna a sincronitzar.");return;
    }
    el("advanceCue").hidden=!items.length || !el("lead").checked;
    action(4);
    report(items.length===0?"Agenda retirada de la Mica.":items.length===1?"S’ha sincronitzat una cita.":"Dues cites sincronitzades. Llisca entre les dues al rellotge.");
  }
  function reset(){
    tries=0;code.value="";el("advanceCue").hidden=true;
    plan=null;ring=false;waiting=false;errorReason="";
    reveal(false);el("wakeMinute").value="";
    el("wakeControls").hidden=true;el("armBoth").hidden=false;el("wakeBox").hidden=true;
    prompt("Prova les alarmes compartides al rellotge i al mòbil.");
    for(const id of ["work","home","auto","location","details","lead"])el(id).checked=false;
    report("");
  }
  form.onsubmit=e=>{
    e.preventDefault();
    if(!action(1,Number(code.value))){
      code.value="";
      if(++tries>=5){action(2);report("Vinculació aturada. Torna a cercar la Mica.")}
      else report("El PIN no coincideix. Mira les sis xifres del rellotge.");
      return;
    }
    code.value="";report("Enllaç simulat. Tria els calendaris i prem Sincronitza.");
  };
  el("restartPhone").onclick=()=>action(3);
  el("byePhone").onclick=()=>{action(2);report("S’han retirat les cites i les notificacions del rellotge.")};
  el("backHome").onclick=()=>{action(0);go(20)};
  el("sync").onclick=sync;
  for(const name of ["work","home","auto","location","lead"]){
    el(name).onchange=()=>{
      el("advanceCue").hidden=true;
      if(el("auto").checked)sync();
      else if(name==="auto"||!el(name).checked){
        send("C");report("S’ha retirat la còpia anterior. Prem Sincronitza per actualitzar-la.");
      }else report("Prem Sincronitza per aplicar els canvis.");
    };
  }
  el("advanceCue").onclick=()=>{
    if(!action(7)){report("No hi ha cap avís pendent. Mou la reunió o comprova el silenci i les trucades.");return}
    report("Hem avançat el rellotge de mostra. Toca l’avís a l’esfera per veure la cita.");
  };
  el("move").onclick=()=>{
    workAt+=900;times();
    if(el("auto").checked && el("work").checked)sync();
    else report("Reunió ajornada 15 min. Tria Feina i sincronitza per veure el canvi.");
  };
  for(const [id,n] of [["sendText",5],["sendCall",6]]){
    el(id).onclick=()=>{
      if(!action(n,el("details").checked?1:0)){report("Desbloqueja el rellotge i desactiva «No molestis».");return}
      report(n===6?"Toca «Rebutja la trucada» a l’esfera.":"Toca l’avís de l’esfera per obrir el missatge.");
    };
  }
  return function refresh(){
    const value=g.pocketState(),active=!!(value&1);
    if(!active&&!showing)return;
    const pin=g.pairing();
    alarms(active&&((value>>1)&15)===3,!!(value&32));
    if(value===previous&&pin===previousPin)return;
    const mode=(value>>1)&15,calls=(value>>12)&65535;
    const wasLocked=previous>=0&&!!(previous&32);
    if(!showing){
      workAt=Math.floor(g.now()/300)*300+1500;
      homeAt=workAt+2700;times();reset();declined=calls;
    }
    if(!active || (pin&&previousPin!==pin))reset();
    previous=value;previousPin=pin;
    showing=active;wrapper.hidden=!active;controls.hidden=active;
    const locked=!!(value&32);
    canvas.setAttribute("aria-label",pin&&!locked?"Bluetooth. PIN de mostra "+pin+".":standard);
    if(!active)return;
    wrapper.dataset.mode=String(mode);
    el("linked").hidden=mode!==3 || locked;
    el("wakeEdit").hidden=ring||locked;
    el("phoneStudio").hidden=mode!==3 || locked;
    el("restartPhone").hidden=mode!==0 || locked;
    form.hidden=mode!==2 || locked;
    el("phoneStatus").textContent=locked?"Bloquejat":mode===3?"Enllaç actiu":mode===2?"Vinculació":"Sense connexió";
    el("pairHint").textContent=locked?"Prem BOOT una vegada per desbloquejar el rellotge.":
      mode===3?"Prova les alarmes, l’agenda i les notificacions. El simulador no accedeix al teu telèfon.":
      mode===2?"Escriu aquí el PIN del rellotge com si fossis al mòbil. Aquesta vinculació només dura dins del simulador.":
      "Torna a vincular la Mica o surt de la prova. Les cites de mostra s’han esborrat del rellotge.";
    if(mode===3 && wasLocked && !locked && el("auto").checked)sync();
    if(calls!==declined){declined=calls;report("Trucada de mostra rebutjada des del rellotge.")}
  };
}
