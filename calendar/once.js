// Local, single-occurrence iCalendar reader shared by Mica Web and the AP.
const MicaOnce=(()=>{
  const zones=["Europe/Madrid","UTC","Europe/London","America/New_York","America/Los_Angeles","Asia/Tokyo","Australia/Sydney","America/Chicago"].map(timeZone=>
  new Intl.DateTimeFormat("en-GB",{timeZone,year:"numeric",month:"2-digit",day:"2-digit",hour:"2-digit",minute:"2-digit",second:"2-digit",hourCycle:"h23"}));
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
  function parseICS(raw,local,now,title){
    const formatters=new Map(),result=[];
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
          if(localEvent(e,local).end>now)result.push(e);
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
  return {zones,wall,absolute,localEvent,parseICS};
})();
