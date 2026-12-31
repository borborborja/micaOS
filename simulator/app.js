"use strict";
(async () => {
  const el=id=>document.getElementById(id);
  const bytes=Uint8Array.from(atob(el("program").textContent),c=>c.charCodeAt(0));
  el("program").remove();
  // Controls and transports keep one handle while a validated design
  // replaces the previous WASM guest atomically.
  const g={...await createSimulator(bytes,Math.floor(Date.now()/1000)-new Date().getTimezoneOffset()*60,location.hash==="#camera")};
  const canvas=el("screen"), ctx=canvas.getContext("2d",{alpha:false});
  const routeButtons=[...document.querySelectorAll("[data-route]")];
  const colors=[...document.querySelectorAll(".colors button:not(#reset)")];
  const clocks=[...MicaButtons.clockNames];
  let previousHome="";
  const name=el("name"),dial=el("dial"),pixel=el("pixel"),lang=el("lang");
  let previousState=-1,previousTime=performance.now(),color=0;
  let buffer,frame,offset,previousFace=-1,revision=-1;
  const keyField=key=>el("demo-"+key);
  const decoder=new TextDecoder(),encoder=new TextEncoder();
  const str=(ptr,n)=>decoder.decode(new Uint8Array(g.memory.buffer,ptr,n)).split("\0")[0];
  let buttonVersion=-1,installed=[];
  function buttonChoices(force=false){
    const value=g.demoButtonsRevision();
    if(value===buttonVersion&&!force)return;
    buttonVersion=value;
    const fields=new Int32Array(g.memory.buffer,g.getSettings(),21);
    const bindings={shortcut:fields[7],triple:fields[19],hold:fields[20]};
    MicaButtons.ids.forEach((key,i)=>bindings[key]=str(g.keyApp(i),13));
    MicaButtons.show(keyField,bindings,installed);
    el("keyVoice").hidden=!MicaButtons.keys.some(key=>bindings[key]===4);
    const actions=MicaButtons.keys.map((key,i)=>["Dos clics","Tres clics","Mantén"][i]+" · "+keyField(key).selectedOptions[0].textContent);
    el("boot").title=actions.join("\n");
    el("boot").setAttribute("aria-description",actions.join(". "));
  }
  MicaButtons.keys.forEach((key,i)=>keyField(key).addEventListener("change",()=>{
    const choice=MicaButtons.read(keyField);
    const id=new Uint8Array(g.memory.buffer,g.keyApp(i),13);
    id.fill(0);id.set(encoder.encode(choice[MicaButtons.ids[i]]));
    const applied=g.demoShortcut(i,choice[key]);
    buttonChoices(true);
    el("keyNote").textContent=applied?"Drecera aplicada. Prova-la amb BOOT des de l’esfera.":
      "Torna a l’esfera, desbloqueja-la i acaba els canvis pendents abans de tornar-ho a provar.";
    draw();
  }));
  let lastPanel=-1,lastSwipes=-1,lastScene=-1,lastNote=-1,lastToday=-1;
  el("swipes").onchange=()=>{
    if(!g.demoSwipes(el("swipes").selectedIndex))el("swipes").selectedIndex=g.swipes();
    draw();
  };
  let demoCalendar=null;
  function showState(state) {
    if(demoCalendar){
      const lock=!!(state&(4096|(1<<19)));
      demoCalendar.locked(lock);
      if(lock&&tab==="agenda")showTab("start");
    }
    const panel=g.panelPage(),swipes=g.swipes(),scene=g.shopPage()===8?g.scenePage():-1;
    const note=g.noteState(),today=g.dayPage(),home=MicaStage.home(g,state);
    if(+canvas.dataset.wifi!==g.wifiPage() || +canvas.dataset.wifiVersion!==g.wifiVersion()){
      canvas.dataset.wifi=String(g.wifiPage());canvas.dataset.wifiVersion=String(g.wifiVersion());
      canvas.dataset.wifiCount=String(g.wifiCount());previousState=-1;
    }
    if(home.key!==previousHome){previousState=-1;previousHome=home.key}
    if(+canvas.dataset.calendar!==g.calendarView() || +canvas.dataset.date!==g.calendarDay() || +canvas.dataset.calendarSize!==g.calendarSize()){
      canvas.dataset.calendar=String(g.calendarView());canvas.dataset.date=String(g.calendarDay());
      canvas.dataset.calendarSize=String(g.calendarSize());previousState=-1;
    }
    if(today!==lastToday){lastToday=today;previousState=-1;canvas.dataset.today=String(today)}
    if(note!==lastNote){lastNote=note;previousState=-1;canvas.dataset.note=String(note)}
    if(panel!==lastPanel || swipes!==lastSwipes || lastScene!==scene){
      previousState=-1;lastPanel=panel;lastSwipes=swipes;lastScene=scene;
      canvas.dataset.panel=String(panel);
      el("swipes").selectedIndex=swipes;
    }
    const face=g.dial(),version=g.inventoryRevision();
    const changed=revision!==version;
    if(changed){
      const {faces,apps}=MicaButtons.catalog(g,str);
      installed=apps;
      dial.length=4;
      for(let j=0;j<4;j++){
        const option=new Option(faces[j]||"Lliure");
        option.hidden=option.disabled=!faces[j];
        dial.append(option);clocks[4+j]=faces[j]||"Mica";
      }
      dial.append(new Option(clocks[8]),new Option(clocks[9]));
    }
    buttonChoices(changed);
    if (previousState===state && previousFace===face && !changed)return;
    revision=version;previousFace=face;
    previousState=state;
    canvas.dataset.state=String(state>>>0);
    const scheduled=!!(state&(1<<31));
    el("reminderLabel").textContent=scheduled?"Ves a l’avís":"Recordatori";
    el("reminder").disabled=!!(state&((1<<29)|(1<<30)));
    const sleep=(state>>13)&7;
    color=(state>>3)&7;
    colors.forEach((b,i)=>b.setAttribute("aria-pressed",i===color));
    dial.selectedIndex=face;
    pixel.selectedIndex=(state>>2)&1;
    lang.selectedIndex=(state>>6)&3;
    let route=-1, label="Aplicació", tip="Llisca des de la vora esquerra per tornar enrere. Per obrir el menú, toca Apps.";
    if(state&(1<<19)) {
      label="Apagat";
      tip="El rellotge s’ha apagat. Prem Reinicia per tornar a començar.";
    } else if(g.powerMenuOpen()) {
      label="Apagada";
      tip="Llisca el botó vermell cap a la dreta per apagar o toca Cancel·la per tornar.";
    } else if(state&4096) {
      label="Bloquejat";
      tip="Prem BOOT una vegada per desbloquejar el rellotge.";
    } else if(sleep>=2) {
      label=sleep===2?"Repòs":sleep===4?(note===3?"En pausa":"Gravant"):"Pantalla apagada";
      tip="Prem BOOT o prova Aixeca el canell per activar el rellotge.";
    } else if(state&(1<<30)) {
      label="Avís";
      tip="Toca Tanca o ajorna l’avís cinc minuts. Pots saltar aquest temps amb «Ves a l’avís».";
    } else if(state&(1<<29)) {
      label="Confirmació";route=0;
      tip="Has demanat un avís per regar les plantes d’aquí a un minut. Toca Desa per confirmar-lo o Cancel·la per descartar-lo.";
    } else if(home.mode || home.widget){
      route=home.mode?47:20;label=home.label;tip=home.tip;
    } else if(panel){
      route=panel<3?43:44;
      label=["","Dreceres","Dreceres BOOT","Notificacions","Notificació","Esborra","Respon","Escriu","Confirma","Imatge","Simulació"][panel];
      tip=["","Toca el botó vermell per obrir el menú d’apagada o ajusta la brillantor.",
        "Toca una fila per executar la drecera. Per canviar-la, obre Botó BOOT a Fes-la teva.",
        "Toca una targeta per llegir-la. Llisca des de la vora inferior per sortir.",
        "Toca Respon o Imatge si hi ha aquestes opcions. Les notificacions són de prova.",
        "Pots treure notificacions de mostra. El simulador no té accés al mòbil.",
        "Tria una frase o escriu una resposta de prova.",
        "Escriu i toca la tecla de confirmació per revisar el text.",
        "Envia simula una resposta. El text no surt del rellotge virtual.",
        "Aquesta miniatura és de mostra. Toca Torna per llegir el missatge.",
        "Acció simulada. No s’ha enviat res a cap telèfon."][panel];
    } else if(scene>=0){
      route=45;label="Llanterna";
      tip=["Tria el color i la intensitat. Els controls s’amaguen al cap de cinc segons.",
        "Toca la llum per recuperar els controls.","Toca Encén o surt de la llanterna."][scene];
    } else if(scheduled && (state&1024) && !(state&(1<<16))) {
      route=0;label="Avís desat";
      tip="Pots esperar amb el rellotge a la vista o tocar «Ves a l’avís» per avançar el temps de la simulació.";
    } else if(state&(1<<26)) {
      route=0;label="Resposta";
      tip="Llisca per llegir la resposta de mostra. El micròfon del rellotge queda en pausa mentre llegeixes.";
    } else if(state&1024) {
      route=0;
      label="Assistent";
      const mode=g.voiceState();
      tip=mode&8?"El canvi de ràdio és simulat. Toca «Usa el Wi-Fi» per veure què passa sense el telèfon.":
        mode&4?"Tria com vols rebre la resposta i com vols parlar-hi sense el mòbil.":
        mode&16?"Conversa de mostra per Wi-Fi. Llisca per llegir els missatges. Penja per tornar al mòbil.":
        mode&512?"La Mica prepara la resposta. Pots lliscar per llegir els missatges anteriors.":
        mode&256 && state&(1<<17)?"Ja pots llegir la resposta dins del xat. Toca «Atura la veu» per seguir llegint en silenci.":
        mode&2048?"Toca «Xat» per veure els missatges anteriors o mantén premut «Parla» per continuar.":
        mode&256?"Llisca per llegir la conversa. Mantén premut «Parla» per fer una altra pregunta.":
        state&(1<<16)?"Deixa anar el botó o el personatge i espera la resposta de mostra.":
        "Prem la mascota o BOOT per parlar. Toca l’engranatge per triar el xat i la veu. La conversa és de mostra.";
    } else if(g.wifiPage()){
      route=49;label="Wi-Fi · Simulació";
      tip="Són xarxes de mostra. Prova el teclat amb una clau inventada de vuit caràcters o més.";
    } else if(g.calendarView()>=0){
      route=48;label="Calendari · "+["Mes","Setmana","Dia","Llista","Cita"][g.calendarView()];
      tip="Toca un dia o una cita. Llisca de costat per canviar de període i toca la data de dalt per tornar a avui.";
    } else if(today>=0) {
      route=2;label=today===0?"Avui":today<=g.dayCount()?"Agenda":"Notificació";
      tip=today===0?"Toca la cita per obrir-la o fes lliscar el dit per les targetes.":
        today<=g.dayCount()?"Nota de reunió obre la gravadora sense iniciar cap gravació.":"Treu només elimina aquest avís del rellotge.";
    } else if(state&2048) {
      route=1;
      label=["Notes","Preparant","Gravant","En pausa","Reproduint"][note];
      tip=note===3?"Toca Reprèn per continuar o el botó central per desar la nota. La pausa no compta com a gravació.":
        note===4?"Salta quinze segons endavant o enrere. L’àudio és de mostra.":
        state&(1<<18)?"Toca Pausa o afegeix una marca. El botó central i PWR desen la nota de mostra.":
        "Toca el botó vermell o prem PWR per iniciar una gravació de mostra. Llisca per canviar el tipus de nota.";
    } else if(state&256) {
      route=20;
      label=clocks[face];
      tip="Mantén premuda l’esfera per editar l’inici. "+
        (swipes===2?"Llisca avall per veure les notificacions.":"Llisca avall per obrir les dreceres.");
    } else if(state&512) {
      route=21;
      label="Aplicacions";
      tip="Fes lliscar el menú amunt o avall i toca una aplicació per obrir-la.";
    }
    if(el("page").textContent!==label)el("page").textContent=label;
    if(el("hint").textContent!==tip)el("hint").textContent=tip;
    routeButtons.forEach(b=>b.setAttribute("aria-pressed",+b.dataset.route===route));
  }
  const refreshPanel=panelDemo(g,el,go,canvas);
  const refreshPocket=pocketDemo(g,el,go,canvas);
  const refreshStudio=workshopDemo(g,el,go,canvas);
  function draw(dt=6) {
    const ptr=g.render(dt);
    if(!frame || buffer!==g.memory.buffer || ptr!==offset) {
      buffer=g.memory.buffer;offset=ptr;
      frame=new ImageData(new Uint8ClampedArray(buffer,ptr,466*466*4),466,466);
    }
    ctx.putImageData(frame,0,0);
    MicaStage.reserve(!!(g.state()&((1<<12)|(1<<18)|(1<<29)|(1<<30)))||g.shopPage()===-2);
    const voice=String(g.voiceState());
    if(canvas.dataset.voice!==voice){canvas.dataset.voice=voice;previousState=-1;}
    if(g.portalStage())previousState=-1;
    else showState(g.state());
    refreshPocket();refreshPanel();refreshStudio();
    MicaStage.overview(g,g.state());refreshTab();
  }
  function loop(now) {
    if (now-previousTime>=13) {
      draw(Math.round(Math.min(100,now-previousTime)));
      previousTime=now;
    }
    requestAnimationFrame(loop);
  }
  function go(route){g.action(route);draw();}
  function visit(route){
    go(route);
    const status=el("sampleEvent");
    status.hidden=route!==32&&route!==50;
    if(!status.hidden)status.textContent=g.state()&4096?"Desbloqueja la Mica per rebre el missatge.":
      g.demoQuiet()?"No molestis és actiu. Desactiva’l a Dreceres per rebre el missatge.":"Missatge rebut. Toca la notificació o obre Notificacions.";
    if(![42,6].includes(route) && matchMedia("(max-width:880px)").matches)
      el("stage").scrollIntoView({block:"start"});
  }
  routeButtons.forEach(b=>b.addEventListener("click",()=>visit(+b.dataset.route)));
  let finger=null;
  function point(e,down) {
    const b=canvas.getBoundingClientRect();
    g.pointer((e.clientX-b.left)*466/b.width,(e.clientY-b.top)*466/b.height,down?1:0);
  }
  canvas.addEventListener("pointerdown",e=>{
    if (finger!==null || e.button!==0) return;
    finger=e.pointerId;
    canvas.setPointerCapture(finger);
    point(e,true);draw();
  });
  canvas.addEventListener("pointermove",e=>{if(e.pointerId===finger)point(e,true)});
  function release(e) {
    if(finger===null || (e && e.pointerId!==finger))return;
    if(e && e.type==="pointerup")point(e,true);
    draw();finger=null;g.pointer(0,0,0);draw();
  }
  for(const event of ["pointerup","pointercancel","lostpointercapture"])canvas.addEventListener(event,release);
  window.addEventListener("blur",()=>release());
  function hardwareKey(key,button) {
    let pressed=null,started=0,longPress=0;
    function press(id) {
      if(pressed!==null)return;
      pressed=id;started=performance.now();
      button.classList.add("down");
      if(key===0)g.key(0,1);
      else{
        g.key(1,3);
        longPress=setTimeout(()=>{longPress=0;g.key(1,2);draw()},1500);
      }
      draw();
    }
    function lift(id,cancel=false) {
      if(id===null || pressed!==id)return;
      pressed=null;button.classList.remove("down");
      if(key===0){if(cancel)g.cancelButtons();else g.key(0,0)}
      else{
        if(longPress && !cancel)g.key(1,performance.now()-started>720?2:1);
        clearTimeout(longPress);longPress=0;g.key(1,4);
      }
      draw();
    }
    button.addEventListener("pointerdown",e=>{
      if(e.button!==0 || pressed!==null)return;
      button.setPointerCapture(e.pointerId);press(e.pointerId);
    });
    button.addEventListener("pointerup",e=>lift(e.pointerId));
    button.addEventListener("lostpointercapture",e=>lift(e.pointerId,true));
    button.addEventListener("contextmenu",e=>e.preventDefault());
    for(const action of ["keydown","keyup"])button.addEventListener(action,e=>{
      if(e.key!==" " && e.key!=="Enter")return;
      e.preventDefault();
      if(action==="keydown")press("key");
      else lift("key");
    });
    button.addEventListener("click",e=>{if(!e.detail && !e.pointerType && pressed===null){press("assist");lift("assist")}});
    button.addEventListener("blur",()=>lift(pressed,true));
    window.addEventListener("blur",()=>{lift(pressed,true);if(!key)g.cancelButtons()});
    document.addEventListener("visibilitychange",()=>{
      if(document.hidden){lift(pressed,true);if(!key)g.cancelButtons()}
    });
  }
  hardwareKey(0,el("boot"));hardwareKey(1,el("pwr"));
  document.addEventListener("keydown",e=>{
    if(canvas.hidden||e.composedPath().some(x=>x.matches?.("input,select,textarea")) || e.ctrlKey || e.metaKey || e.altKey || e.repeat)return;
    const cmd={ArrowLeft:34,ArrowRight:35,ArrowUp:36,ArrowDown:g.state()&256?46:37,Escape:37}[e.key];
    if(cmd){e.preventDefault();go(cmd);}
  });
  function personalize(toClock=false) {
    const raw=name.value.trim().normalize("NFC");
    const encoded=new TextEncoder().encode(raw);
    const valid=encoded.length<=24 && /^[ -~ÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·]+$/u.test(raw);
    name.setAttribute("aria-invalid",!valid);el("badname").hidden=valid;
    if(valid){
      const bytes=new Uint8Array(g.memory.buffer,g.nickname(),25);
      bytes.fill(0);bytes.set(encoded);
    }
    if(toClock)g.action(20);
    g.personalize(pixel.selectedIndex,color,dial.selectedIndex,lang.selectedIndex);
    draw();
  }
  name.addEventListener("input",()=>personalize());
  for(const control of [pixel,dial,lang])control.addEventListener("change",()=>personalize(control===dial));
  colors.forEach((b,i)=>b.addEventListener("click",()=>{color=i;personalize()}));
  el("reset").addEventListener("click",()=>{
    if(confirm("Vols reiniciar la prova? Es perdran els canvis sense desar. Pots guardar el disseny amb «Desa el perfil»."))location.reload();
  });
  // Keep the five navigation targets and the single watch in sync.
  const wipeProfile=setupDemoProfile(g,el,bytes,(next,design)=>{
    refreshStudio.reset();
    Object.assign(g,next);
    if(demoCalendar)demoCalendar.paint();
    lastToday=lastPanel=lastSwipes=lastScene=lastNote=buttonVersion=previousFace=previousState=revision=-1;
    name.value=design.name;name.setAttribute("aria-invalid","false");el("badname").hidden=true;
    el("keyNote").textContent="";
    showTab("start");draw(17);
    el("stage").scrollIntoView({block:"start"});
  },refreshStudio.homePending);
  const navigation=[...document.querySelectorAll("nav button,#labToggle,header [data-tab]")];
  const sections=[...document.querySelectorAll(".actions>[data-page]")];
  let tab="start",shown="",afterPortal=null;
  function refreshTab(){
    const next=!el("workshop").hidden?"studio":!el("ap").hidden||!el("pocket").hidden?"devices":tab;
    if(next!==shown){
      shown=next;
      for(const b of navigation){
        if(b.dataset.tab===shown)b.setAttribute("aria-current","page");
        else b.removeAttribute("aria-current");
      }
    }
    if(afterPortal&&!g.portalStage()){
      const fn=afterPortal;afterPortal=null;queueMicrotask(fn);
    }
  }
  function showCalendar(){
    if(!demoCalendar){
      const {clock}=MicaCalendar;
      const zone=Intl.DateTimeFormat().resolvedOptions().timeZone;
      const base=clock.midnight(g.now());
      const example=(title,offset,hour,place,allDay=false)=>{
        const local=base+offset*86400+hour*3600;
        return {from:clock.instant(local,zone),to:clock.instant(local+(allDay?86400:3600),zone),title,place,allDay};
      };
      let seq=5000;
      demoCalendar=MicaCalendar.mount({mode:"demo",publish:(data,range)=>{
        for(const line of clock.frames(data.rows,range,++seq,0,true,true,data.partial)){
          const frame=new Uint8Array(g.memory.buffer,g.frameAddress(),180);
          frame.fill(0);frame.set(encoder.encode(line));
          const sent=g.sendFrame();frame.fill(0);
          if(!sent){demoCalendar.status("Connecta el mòbil virtual per veure les cites a la Mica.",true);break}
        }
      }});
      demoCalendar.restore([],[
        {name:"Personal",rows:[
          example("Matí de mercat",-3,10,"Plaça Major"),example("Dinar amb la Joana",0,14,"Girona"),
          example("Cinema",1,19,"Sala 2"),example("Ruta en bici",4,9,"Estany de Banyoles"),
          example("Aniversari de la Laia",8,0,"",true),example("Excursió",16,8,"Vall de Núria")]},
        {name:"Estudi",rows:[example("Estudi de so",0,9,"Girona"),example("Taller de fotografia",2,18,"Ateneu"),
          ...Array.from({length:7},(_,i)=>example("Reunió d’equip",i*7+1,11,"Estudi"))]}
      ]);
    }else demoCalendar.paint();
    go(48);
  }
  function showTab(next){
    if(!el("workshop").hidden){
      if(el("leaveStudio").disabled||next==="studio")return;
      el("leaveStudio").click();
    }
    if(!el("pocket").hidden)el("backHome").click();
    if(g.portalStage()){
      afterPortal=()=>showTab(next);el("quit").click();return;
    }
    if(next==="studio"){el("tryApps").click();return}
    if(tab==="profile"&&next!=="profile")wipeProfile();
    if(next==="agenda"&&g.state()&(4096|(1<<19)))return;
    tab=next;
    if(next==="agenda")showCalendar();
    for(const s of sections)s.hidden=s.dataset.page!==next;
    refreshTab();
    if(matchMedia("(max-width:880px)").matches)el("toolbox").scrollIntoView({block:"start"});
    else if(scrollY>60)window.scrollTo({top:0});
  }
  for(const b of navigation)b.onclick=()=>showTab(b.dataset.tab);
  el("manageAgenda").onclick=()=>showTab("agenda");
  document.querySelector('[data-page="agenda"] [data-tab="start"]').onclick=()=>showTab("start");
  el("openVoice").onclick=()=>visit(0);
  el("openNotes").onclick=()=>visit(1);
  el("sampleCamera").onclick=()=>{
    const slot=g.demoCamera();
    const tip=el("sampleCameraTip");
    if(slot<0){
      tip.textContent=slot===-2?"Tens les vuit places ocupades. Allibera’n una al Taller per afegir Casa.":
        "Torna a l’esfera, desbloqueja la Mica i acaba els canvis pendents abans d’obrir Casa.";
      return;
    }
    tip.textContent="A Casa, tria una càmera, toca Mira i després Usa el Wi-Fi. Si encara no en tens cap, afegeix-la a Configura Casa.";
    visit(11+slot);
  };
  el("version").textContent=str(g.buildNumber(),24);
  draw(17);
  if(location.hash==="#panell")go(6);
  if(["#pocket","#alarmes"].includes(location.hash))go(42);
  if(["#apps","#casa","#camera","#pomodoro","#tasques"].includes(location.hash))el("tryApps").click();
  if(location.hash==="#crea"||location.hash.startsWith("#crea/"))el("tryDesigns").click();
  el("demoBoot").addEventListener("toggle",()=>{
    if(el("demoBoot").open)el("demoBoot").scrollIntoView({block:"nearest"});
  });
  el("testBoot").onclick=()=>{
    go(20);el("boot").focus({preventScroll:true});
    document.querySelector(".display").scrollIntoView({block:"center"});
  };
  if(location.hash==="#boto"){showTab("settings");el("demoBoot").open=true;}
  if(location.hash==="#ajustos")showTab("settings");
  if(location.hash==="#veu")showTab("voice");
  if(location.hash==="#mostres")showTab("lab");
  if(location.hash==="#perfil")showTab("profile");
  if(location.hash==="#connecta")showTab("devices");
  if(location.hash==="#notes")go(1);
  if(location.hash==="#avui")go(2);
  if(location.hash==="#calendari")showTab("agenda");
  el("wifiShortcut").onclick=()=>go(49);
  if(location.hash==="#wifi"){showTab("settings");go(49)}
  if(location.hash==="#inici")go(47);
  if(location.hash==="#ordena")el("arrangeHome").click();
  if(location.hash==="#dreceres")go(43);
  if(location.hash==="#notificacions"||location.hash==="#avisos"){go(32);go(32);go(location.hash==="#avisos"?32:50);go(44)}
  if(location.hash==="#llanterna")go(45);
  if(location.hash==="#camera")go(11);
  if(["#pets","#mascotes"].includes(location.hash))el("tryPets").click();
  requestAnimationFrame(loop);
})().catch(err=>{
  document.getElementById("page").textContent="Error";
  const hint=document.getElementById("hint");
  hint.classList.add("error");
  hint.textContent="No s’ha pogut iniciar la simulació. Obre el fitxer descarregat en un navegador actual amb WebAssembly.";
  console.error(err);
});
