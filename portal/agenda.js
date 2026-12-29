// A list exists only in this AP session. Keep common RFC 5545 and Pocket
// frame semantics without asking for calendar accounts or adding a server.
const apAgenda=(()=>{
  let items=[],revision=0,dirty=false;
  const zone=()=>MicaOnce.zones[info.zone].resolvedOptions().timeZone;
  const now=()=>Math.floor(Date.now()/1000);
  const localClock=()=>panelClock.wall(now(),zone());
  const count=n=>n===1?"1 cita":n+" cites";
  function draw(){
    const section=$("agendaRows");
    section.replaceChildren();$("agendaReview").hidden=!items.length;
    $("agendaCount").textContent=items.length+" de 96 cites";
    for(const entry of items){
      const time=panelClock.wall(entry.from,zone()),title=MicaDesk.el("div");
      title.append(MicaDesk.el("b","",entry.title),MicaDesk.el("small","",
        panelClock.date(time)+(entry.allDay?" · Tot el dia":" · "+panelClock.hhmm(time))+(entry.place?" · "+entry.place:"")));
      const line=MicaDesk.el("div","ap-event");
      const remove=MicaDesk.button("Treu",()=>{items=items.filter(item=>item!==entry);dirty=true;draw()},"alt");
      remove.setAttribute("aria-label","Treu de l’esborrany · "+entry.title);
      line.append(title,remove);section.append(line);
    }
  }
  function refresh(){
    const available=Number.isInteger(info.agenda);
    $("apEvents").hidden=!available;
    $("clearEvents").hidden=!available||!info.agenda;
    $("agendaSummary").textContent=available?count(info.agenda)+" a la Mica. Pots preparar-ne fins a 96 per als propers 76 dies.":
      "Per enviar cites del mòbil, tria els calendaris a Agenda de Pocket i sincronitza per Bluetooth.";
    if(!available)return;
    $("eventZone").textContent="· "+field("zone").options[info.zone].textContent;
    if(!$("apEventTime").value)$("apEventTime").value=new Date((Math.ceil(localClock()/1800)*1800+1800)*1000).toISOString().slice(0,16);
    draw();
  }
  function add(rows,total){
    const range=panelClock.windowAt(now(),zone());
    const selected=panelClock.merge([...items,...rows].filter(e=>e.to>range.now&&e.from>=range.from&&e.to<=range.to),range,96);
    const diff=selected.rows.filter(e=>!items.includes(e)).length;
    if(!diff)throw Error("Cap cita nova. Revisa les dates, les repeticions i el límit de 96 cites.");
    if(selected.partial)throw Error("Hi ha més de 96 cites. Tria un calendari més curt.");
    items=selected.rows;dirty=true;draw();
    show("Afegides · "+diff+(diff<total?" · No importades · "+(total-diff):""));
  }
  $("apEvents").onsubmit=event=>{
    event.preventDefault();
    try{
      const title=panelClock.clean($("apEventName").value,59),place=panelClock.clean($("apPlace").value,65);
      if(!title)throw Error("Escriu un títol.");
      const at=$("apEventTime").valueAsNumber/1000;
      const from=MicaOnce.absolute(at,MicaOnce.zones[info.zone]);
      add([{title,place,from,to:from+Number($("apEventDuration").value)*60,allDay:false}],1);
      $("apEventName").value=$("apPlace").value="";
    }catch(e){show(e.message,true)}
  };
  $("apICS").onchange=async()=>{
    const file=$("apICS").files[0],ticket=++revision;
    if(!file)return;
    $("apICS").value="";
    try{
      if(file.size>2*1024*1024)throw Error("Tria un calendari de fins a 2 MiB.");
      const raw=new TextDecoder("utf-8",{fatal:true}).decode(await file.arrayBuffer());
      if(ticket!==revision||!info)return;
      const {result,seen}=MicaOnce.parseICS(raw,MicaOnce.zones[info.zone],localClock(),panelClock.clean);
      add(result.map(e=>e.allDay?{...e,from:panelClock.instant(e.from,zone()),to:panelClock.instant(e.to,zone())}:e),seen);
    }catch(e){if(ticket===revision)show(e.message,true)}
  };
  const publish=clear=>{
    if(!info||!Number.isInteger(info.agenda)||active)return;
    const places=$("apPlaces").checked,range=panelClock.windowAt(now(),zone());
    const lines=clear?["C"]:panelClock.frames(items,range,Date.now()%0x7ffffffe+1,+$("apLead").value,places);
    if(!clear&&(!items.length||lines.length!==items.length+2||items.some(e=>e.to<=range.now)))
      return show("Revisa les cites caducades o fora del període.",true);
    if(!confirm(clear?"Retira l’agenda de la Mica?":"Substitueix l’agenda de la Mica per "+count(items.length)+" "+
       (places?"amb els llocs?":"sense els llocs?")))return;
    run($(clear?"clearEvents":"sendEvents"),async()=>{
      const generation=revision;
      $("agenda").inert=true;
      try{
        if(!clear&&!info.clockOK)await api("/settings",JSON.stringify({utc:now()}));
        await api("/agenda",lines.join("\n"));
        const fresh=await (await api("/state")).json();
        if(generation!==revision||!info||fresh.session!==info.session)return;
        info.agenda=fresh.agenda;info.clockOK=fresh.clockOK;refresh();
        if(info.agenda!==(clear?0:items.length))throw Error("No s’ha pogut comprovar la llista al rellotge.");
        if(!clear)dirty=false;
        show(clear?"Agenda retirada del rellotge.":"Agenda confirmada al rellotge · "+count(info.agenda)+".");
      }finally{$("agenda").inert=false}
    });
  };
  $("sendEvents").onclick=()=>publish(false);$("clearEvents").onclick=()=>publish(true);
  function reset(){
    ++revision;items=[];dirty=false;
    $("apEvents").reset();$("agendaRows").replaceChildren();
    $("apPlaces").checked=false;$("apLead").value="10";$("agendaReview").hidden=true;
    for(const key of ["agendaCount","eventZone","agendaSummary"])$(key).textContent="";
  }
  return {reset,refresh,get dirty(){return dirty||!!$("apEventName").value||!!$("apPlace").value}};
})();
