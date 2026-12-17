// Optional, session-only events. Calendar links, URLs, attachments, attendee
// details and alarm commands are never followed, evaluated or transferred.
const agenda=(()=>{
  let retained=[],items=[],zone=-1,lead=10,sequence=0,stamp=0,openBeforeLock=false,revision=0,retryAt=0;
  let hiddenDraft=null,calendar=null,nextPush=0,expected=0;
  function localRows(range){
    return {rows:items.map(e=>({title:e.title,place:e.place,name:"Cites puntuals",color:0,allDay:e.allDay,
      from:e.allDay?MicaCalendar.clock.instant(e.from,range.zone):e.from,
      to:e.allDay?MicaCalendar.clock.instant(e.to,range.zone):e.to}))};
  }
  function publish(data,range){
    if(!g||g.state()&(4096|(1<<19)))return;
    const batch=MicaCalendar.clock.frames(data.rows,range,++sequence,lead,true,true,data.partial);
    batch.forEach(send);
    expected=batch.length-2;nextPush=Date.now()+600000;zone=settings().zone;
  }
  function options(){
    return {mode:direct?"file":"web",zone:name,extra:localRows,publish,
      request:(req,signal)=>api("/web/calendar",req,{signal}),
      save:async()=>{},changed:()=>touchProfile(),
      confirm:label=>confirm("Vols eliminar la subscripció a «"+label+"» d’aquesta Mica?"),
      sync:async(clear,opts,data,range)=>{
        const dev=radio;
        if(!dev?.verified)throw Error("Connecta la Mica a Bluetooth i torna a Calendari.");
        if(btBusy()||dev.writing||studio?.busy||usb||profileBusy||houseBusy||voiceBusy||call||notes.busy()||media)
          throw Error("Acaba les altres operacions abans de sincronitzar.");
        if(!clear&&!data.rows.length)throw Error("No hi ha cites en aquest període. Per buidar el rellotge prem «Retira les cites».");
        if(!confirm((clear?"Vols retirar l’agenda de «":"Vols substituir l’agenda de «")+dev.appearance.name+"»?"+
            (clear?"":" S’hi enviaran "+Math.min(data.rows.length,96)+" cites"+(opts.locations?" amb els llocs.":", sense els llocs."))))return "S’ha cancel·lat l’operació.";
        dev.working=true;controlsBLE();
        try{
          if(!clear&&!dev.calendar)await queryAppearance(dev);
          if(!clear&&!dev.calendar)throw Error("Actualitza la Mica a RC11 o superior per enviar el calendari complet.");
          const batch=clear?["C"]:MicaCalendar.clock.frames(data.rows,range,++sequence,lead,opts.locations,false,data.partial);
          if(!clear)await sendClock(dev);
          for(const row of batch){
            if(dev.stop||g.state()&4096)throw Error("Enviament interromput.");
            await writeGATT(dev,enc.encode(row));
          }
          return clear?"S’han retirat les cites de la Mica.":"Calendari confirmat per Bluetooth · "+(batch.length-2)+" cites.";
        }catch(e){throw Error(describeBLE(e))}
        finally{dev.working=false;if(dev===radio)controlsBLE()}
      }};
  }
  const fields=["eventTitle","eventPlace","eventStart","eventDuration"];
  const hasDraft=()=>!!(hiddenDraft||$("eventTitle").value.trim()||$("eventPlace").value.trim());
  const dirty=()=>hasDraft()||items.some(e=>e.unsaved);
  const name=()=>zones[settings().zone].resolvedOptions().timeZone;
  const message=(s="",bad=false)=>feedback("dayNotice",s,bad);
  const title=(raw,n)=>clip(raw.replace(/[\x00-\x1f\x7f]/g," ").replace(/\s+/g," ").trim().normalize("NFC"),n);
  const inputTime=t=>new Date(t*1000).toISOString().slice(0,16);
  function wall(sec,formatter){
    const c=Object.fromEntries(formatter.formatToParts(new Date(sec*1000)).map(x=>[x.type,+x.value]));
    return Date.UTC(c.year,c.month-1,c.day,c.hour,c.minute,c.second)/1000;
  }
  function absolute(local,formatter){
    // RFC 5545 §3.3.5: repeated local times refer to the first occurrence.
    // Seed with the pre-transition offset, then verify the exact wall clock.
    const previous=local-86400;
    let instant=local-(wall(previous,formatter)-previous);
    for(let i=0;i<3;i++){
      const delta=local-wall(instant,formatter);
      if(!delta)return instant;
      instant+=delta;
    }
    throw Error("Aquesta hora no existeix a la zona seleccionada.");
  }
  function localEvent(e,formatter){
    const start=e.allDay?e.from:wall(e.from,formatter),end=e.allDay?e.to:wall(e.to,formatter);
    if(start>=end||start<1704067200||end>=4102444800||!e.title)throw Error("Revisa el títol, la data i la durada.");
    return {...e,start,end};
  }
  function parseICS(raw){
    const formatters=new Map(),local=zones[settings().zone],result=[];
    const error=()=>{throw Error("Valor de calendari incorrecte.")};
    const decode=v=>(v||"").replace(/\\([nN\\,;])/g,(_,s)=>s==="n"||s==="N"?" ":s);
    function date(field){
      const parts=/^(\d{4})(\d\d)(\d\d)(?:T(\d\d)(\d\d)(\d\d)(Z)?)?$/.exec(field?.value||"");
      if(!parts)error();
      const [,year,month,day,hour,minute,second,z]=parts,whole=hour===undefined;
      const sec=Date.UTC(+year,+month-1,+day,+hour||0,+minute||0,+second||0)/1000;
      if(sec<1704067200||sec>=4102444800||new Date(sec*1000).toISOString().replace(/[-:]/g,"").slice(0,whole?8:15)!==field.value.replace(/Z$/,""))error();
      if(whole||z)return {sec,whole};
      const tzid=field.params.match(/;TZID="?([^";]+)"?/i)?.[1];
      if(tzid&&!formatters.has(tzid)){
        if(tzid.length>80||formatters.size>=20)error();
        formatters.set(tzid,new Intl.DateTimeFormat("en-GB",{timeZone:tzid,year:"numeric",month:"2-digit",
          day:"2-digit",hour:"2-digit",minute:"2-digit",second:"2-digit",hourCycle:"h23"}));
      }
      return {sec:absolute(sec,tzid?formatters.get(tzid):local),whole:false};
    }
    let event=null,depth=0,seen=0;
    for(const line of raw.replace(/\r?\n[ \t]/g,"").split(/\r?\n/)){
      if(line.toUpperCase()==="BEGIN:VEVENT"){
        if(++seen>4000)throw Error("Tria un calendari amb menys de 4.000 actes.");
        event=new Map();depth=0;continue;
      }
      if(!event)continue;
      if(/^BEGIN:/i.test(line)){depth++;continue}
      if(depth){if(/^END:/i.test(line))depth--;continue}
      if(line.toUpperCase()==="END:VEVENT"){
        const get=k=>event.get(k);
        try{
          if(["RRULE","RDATE","RECURRENCE-ID","EXDATE"].some(get)||get("STATUS")?.value.toUpperCase()==="CANCELLED")continue;
          const {sec:from,whole:allDay}=date(get("DTSTART"));
          const until=get("DTEND")?date(get("DTEND")):null;
          if(until?until.whole!==allDay:!allDay||get("DURATION"))continue;
          const to=until?.sec??from+86400;
          const e={title:title(decode(get("SUMMARY")?.value),59),place:title(decode(get("LOCATION")?.value),65),from,to,allDay};
          if(localEvent(e,local).end>g.now())result.push(e);
        }catch{/* Unsupported dates and unknown TZIDs must not silently shift an event. */}
        finally{event=null}
        continue;
      }
      const colon=line.indexOf(":");
      if(colon<1)continue;
      const params=line.slice(0,colon),k=params.split(";",1)[0].toUpperCase();
      if(["DTSTART","DTEND","DURATION","SUMMARY","LOCATION","STATUS","RRULE","RDATE","RECURRENCE-ID","EXDATE"].includes(k))
        event.set(k,{params,value:line.slice(colon+1)});
    }
    if(!seen)throw Error("Tria un calendari .ics amb cites.");
    return {result,seen};
  }
  function send(line){
    if(enc.encode(line).length>172)throw Error("El text de la cita és massa llarg.");
    putText(g,g.frameAddress(),180,line);
    const ok=g.sendFrame();
    new Uint8Array(g.memory.buffer,g.frameAddress(),180).fill(0);
    if(!ok)throw Error("Desbloqueja la Mica i comprova que el mòbil virtual està connectat.");
  }
  function commit(list,minutes=lead){
    if(g.state()&(4096|(1<<19)))throw Error("Torna a obrir la Mica.");
    const z=settings().zone;
    const rows=list.map(e=>localEvent(e,zones[z])).filter(e=>e.end>g.now()).sort((a,b)=>a.start-b.start);
    if(rows.length>10)throw Error("Ja tens 10 cites. Treu-ne una abans de continuar.");
    const previous=items,oldLead=lead;
    items=rows;lead=minutes;
    try{calendar.paint()}catch(e){items=previous;lead=oldLead;calendar.paint(false);throw e}
    zone=z;revision++;retryAt=0;render();
  }
  // Export only the chosen, reviewed event. Never replay imported alarms,
  // URLs, participants, organizer information or an untrusted UID.
  function save(item){
    if(g.state()&(4096|(1<<19))||!items.includes(item))return;
    const iso=t=>new Date(t*1000).toISOString().replace(/[-:]/g,"").replace(/\.\d{3}Z$/,"Z");
    const stamp=t=>item.allDay?";VALUE=DATE:"+iso(t).slice(0,8):":"+iso(t);
    const escape=s=>s.replace(/[\\,;]/gu,"\\$&").replace(/\r?\n/gu,"\\n");
    function fold(line){
      let out="",len=0;
      for(const char of line){
        const bytes=enc.encode(char).length;
        if(len+bytes>75){out+="\r\n ";len=1}
        out+=char;len+=bytes;
      }
      return out;
    }
    item.uid??=randomID()+"@mica.local";
    const lines=["BEGIN:VCALENDAR","VERSION:2.0","PRODID:-//micaOS//Mica Web//CA","BEGIN:VEVENT",
      "UID:"+item.uid,"DTSTAMP:"+iso(Math.floor(Date.now()/1000)),
      "DTSTART"+stamp(item.from),"DTEND"+stamp(item.to),"SUMMARY:"+escape(item.title),
      item.place?"LOCATION:"+escape(item.place):"","END:VEVENT","END:VCALENDAR"].filter(Boolean);
    const file=new Blob([lines.map(fold).join("\r\n")+"\r\n"],{type:"text/calendar;charset=utf-8"});
    const link=document.createElement("a"),source=URL.createObjectURL(file);
    link.href=source;link.download="Mica-"+iso(item.start).slice(0,8)+".ics";link.click();
    item.unsaved=false;
    setTimeout(()=>URL.revokeObjectURL(source),20000);
    message("Obre el fitxer .ics al calendari per afegir-hi la cita. Revisa l’hora i els avisos abans de desar-la.");
  }
  function draft(raw,from="la nota"){
    const value=title(raw,59);
    if(!value||g.state()&(4096|(1<<19)))return;
    if(items.length>=10)throw Error("L’agenda és plena. Treu-ne una cita abans de preparar-ne una altra.");
    if(hasDraft()&&!confirm("Vols substituir l’esborrany pendent a Agenda?"))return;
    showTab("agenda");
    if(tab!=="agenda")return;
    $("eventTitle").value=value;$("eventPlace").value="";
    $("eventDuration").value="30";
    $("eventStart").value=inputTime(Math.ceil((g.now()+900)/300)*300);
    message("Esborrany a partir de "+from+". Revisa el títol i l’hora. Quan afegeixis la cita, podràs baixar-la en .ics.");
    $("eventTitle").focus();$("dayForm").scrollIntoView({block:"center"});
  }
  function render(){
    calendar.paint(false);
    const list=$("dayList");
    list.replaceChildren();$("dayLead").value=String(lead);$("dayZone").textContent=name();
    $("dayClear").hidden=!items.length;
    $("dayAdd").disabled=items.length>=10;
    for(const item of items){
      const row=node("div","");
      const date=inputTime(item.start),when=date.slice(8,10)+"/"+date.slice(5,7)+" · "+
        (item.allDay?"Tot el dia":date.slice(11)+" – "+inputTime(item.end).slice(11));
      const remove=uiButton("Treu","flat",()=>{
        try{commit(items.filter(e=>e!==item));message("Cita retirada.")}
        catch(e){message(e.message,true)}
      });
      remove.setAttribute("aria-label","Treu · "+item.title);
      const download=uiButton(".ics","flat",()=>save(item));
      download.title="Baixa la cita al calendari";
      download.setAttribute("aria-label","Baixa .ics · "+item.title);
      const actions=node("div","","dayActions");
      actions.append(download,remove);
      row.append(node("b",item.title),node("small",when+(item.place?" · "+item.place:"")),actions);
      list.append(row);
    }
    if(!$("eventStart").value)$("eventStart").value=inputTime(Math.ceil((g.now()+900)/300)*300);
  }
  function setup(){
    calendar=MicaCalendar.mount(options());
    $("mcLeadRow").before($("dayLead").closest("label"));
    $("dayForm").onsubmit=e=>{
      e.preventDefault();
      try{
        const at=new Date($("eventStart").value+"Z").getTime()/1000;
        if(!Number.isFinite(at))throw Error("Tria una data i una hora vàlides.");
        const from=absolute(at,zones[settings().zone]),to=from+(+$("eventDuration").value)*60;
        const item={from,to,allDay:false,unsaved:true,title:title($("eventTitle").value,59),place:title($("eventPlace").value,65)};
        if(to<=Date.now()/1000)throw Error("La cita ja ha acabat.");
        if(items.some(e=>e.from===from&&e.title===item.title))throw Error("Aquesta cita ja és a l’agenda.");
        commit([...items,item]);$("eventTitle").value=$("eventPlace").value="";
        message("Cita afegida. Prem «.ics» per conservar-la al calendari quan tanquis la pestanya.");
      }catch(err){message(err.message,true)}
    };
    $("dayLead").onchange=()=>{
      try{commit(items,+$("dayLead").value);message("Avisos actualitzats.")}
      catch(e){$("dayLead").value=String(lead);message(e.message,true)}
    };
    $("dayClear").onclick=()=>{
      if(confirm("Vols treure totes les cites de la Mica virtual?")){
        try{commit([]);message("Agenda buida.")}catch(e){message(e.message,true)}
      }
    };
    $("dayImport").onclick=()=>$("dayFile").click();
    $("dayFile").onchange=async()=>{
      const file=$("dayFile").files[0],entry=revision;
      $("dayFile").value="";
      if(!file)return;
      try{
        if(file.size>1048576)throw Error("Tria un fitxer .ics de fins a 1 MiB.");
        const contents=await file.text();
        if(entry!==revision||tab!=="agenda"||g.state()&4096)return;
        const {result,seen}=parseICS(contents),list=items.slice();
        for(const e of result.sort((a,b)=>a.from-b.from)){
          if(list.length===10)break;
          if(!list.some(row=>row.from===e.from&&row.title===e.title))list.push(e);
        }
        const added=list.length-items.length;
        if(added)commit(list);
        message("Cites afegides · "+added+" de "+seen+(added<seen?". S’han omès cites passades, repetides, no admeses o sense espai.":""),!added);
      }catch(e){message(e.message,true)}
    };
  }
  function clear(){
    calendar?.clear();nextPush=expected=0;
    items=[];lead=10;stamp=retryAt=0;zone=-1;revision++;openBeforeLock=false;hiddenDraft=null;
    $("dayForm").reset();$("dayList").replaceChildren();message();
  }
  function tick(state){
    if(!g)return;
    const locked=!!(state&(4096|(1<<19)));
    if(locked){
      if(!openBeforeLock){
        // A temporary watch lock hides the fields without discarding a draft.
        openBeforeLock=true;revision++;calendar.locked(true);
        if(hasDraft())hiddenDraft=fields.map(id=>$(id).value);
        $("dayForm").reset();$("dayList").replaceChildren();message();
        if(tab==="agenda")showTab("start");
      }
      return;
    }
    if(openBeforeLock){
      openBeforeLock=false;calendar.locked(false);
      if(hiddenDraft)fields.forEach((id,i)=>{$(id).value=hiddenDraft[i]});
      hiddenDraft=null;
      if(tab==="agenda")render();
    }
    if(g.dayRequest())showTab("agenda");
    const now=g.now();
    if(now===stamp)return;
    stamp=now;calendar.tick();
    if((items.length||calendar.hasData())&&performance.now()>=retryAt&&
        (g.calendarSize()!==expected||zone!==settings().zone||Date.now()>=nextPush||items.some(e=>e.end<=now))){
      if(zone!==settings().zone)calendar.reload();
      try{commit(items)}catch(e){
        retryAt=performance.now()+15000;
        if(tab==="agenda")message(e.message,true);
      }
    }
  }
  return {setup,render,tick,clear,draft,dirty:()=>dirty()||calendar?.hasFiles(),
    hasData:()=>items.length>0||hasDraft()||calendar?.hasData(),
    subscriptions:()=>direct?retained:calendar?.list()||[],restore:list=>{retained=direct?list:[];calendar.restore(direct?[]:list)}};
})();
