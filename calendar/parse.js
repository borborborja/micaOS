// Runs in a disposable, time-limited Worker. Only these fields can leave it.
// No URLs, attachments, attendees, categories, notes or alarm actions.
function expandCalendar(bodies,range){
  const events=new Map(),rows=[];
  let skipped=0,parsed=0,steps=0,partial=false;
  const val=(c,k)=>c.getFirstPropertyValue(k);
  const zoneOf=(c,k)=>c.getFirstProperty(k)?.getParameter("tzid");
  const civil=t=>Date.UTC(t.year,t.month-1,t.day,t.hour,t.minute,t.second)/1000;
  function seconds(time,zone){
    if(!time||!Number.isInteger(time.year)||time.year<1||time.year>9999)throw Error();
    if(!time.isDate && time.zone && time.zone!==ICAL.Timezone.localTimezone)
      return time.toUnixTime(); // UTC or an embedded VTIMEZONE
    return clock.instant(civil(time),(time.isDate?null:zone)||range.zone);
  }
  for(const body of bodies){
    if(typeof body!=="string"||!/^BEGIN:VCALENDAR\s*$/mi.test(body.replace(/^\uFEFF/,"")))throw Error();
    const calendars=ICAL.parse(body.replace(/^\uFEFF/,"").trim());
    for(const entry of typeof calendars[0]==="string"?[calendars]:calendars){
      const book=new ICAL.Component(entry);
      if(book.name!=="vcalendar")throw Error();
      const cancel=String(val(book,"method")).toUpperCase()==="CANCEL";
      for(const c of book.getAllSubcomponents("vevent")){
        if(++parsed>4000)throw Error("limit");
        try{
          const key=val(c,"uid") || ("#missing-"+parsed);
          if(!events.has(key))events.set(key,new Map());
          const group=events.get(key),prop="recurrence-id";
          const rid=val(c,prop);
          const stamp=rid?seconds(rid,zoneOf(c,prop)):"main";
          const sequence=Number(val(c,"sequence")||0);
          if((group.get(stamp)?.sequence??-1)>sequence)continue;
          const cancelled=cancel||String(val(c,"status")).toUpperCase()==="CANCELLED";
          group.set(stamp,{c,cancelled,sequence});
        }catch{skipped++}
      }
    }
  }
  function details(c,group){
    const start=val(c,"dtstart");
    const zone=zoneOf(c,"dtstart"),finish=val(c,"dtend"),duration=val(c,"duration");
    const title=clock.clean(val(c,"summary")||val(group.get("main")?.c||c,"summary"))||"Cita";
    const place=clock.clean(val(c,"location"));
    const allDay=!!start.isDate;
    if(finish && (duration||finish.isDate!==start.isDate))throw Error();
    const begin=seconds(start,zone);
    const length=finish?seconds(finish,zoneOf(c,"dtend"))-begin:60;
    if(finish && length<0)throw Error();
    const days=finish && allDay?(civil(finish)-civil(start))/86400:1;
    if(allDay&&days<1)throw Error();
    function end(time,z,from){
      if(!duration&&!allDay)return from+(length||60);
      const date=time.clone();
      // Calendar days respect changes in local offset. Hours and minutes
      // in a DURATION are elapsed time, including on a DST transition.
      if(!duration){date.day+=days;return seconds(date,z)}
      if(duration.isNegative)throw Error();
      date.day+=duration.weeks*7+duration.days;
      return seconds(date,z)+duration.hours*3600+duration.minutes*60+duration.seconds;
    }
    return {start,zone,title,place,allDay,end,begin};
  }
  function expand(c,group,exception){
    const base=details(c,group);
    const {start,zone}=base;
    const seen=new Set(),exclude=new Set(),ranges=[];
    let untilRange=range.to;
    // A changed occurrence can also move (or cancel) the rest of the
    // series. Match by its original instant before applying the new time.
    if(!exception)for(const [at,item] of group){
      const rid=item.c.getFirstProperty("recurrence-id");
      if(String(rid?.getParameter("range")).toUpperCase()!=="THISANDFUTURE")continue;
      if(item.cancelled){ranges.push({at});continue}
      const change=details(item.c,group);
      const original=rid.getFirstValue();
      if(change.allDay!==base.allDay)throw Error();
      const delta=civil(change.start)-civil(original);
      untilRange=Math.max(untilRange,range.to+at-change.begin+86400);
      ranges.push({at,change,delta});
    }
    ranges.sort((a,b)=>a.at-b.at);
    for(const prop of c.getAllProperties("exdate")){
      for(const date of prop.getValues())exclude.add(seconds(date,prop.getParameter("tzid")||zone));
    }
    function add(time,occurrenceZone=zone,overrideEnd){
      const key=seconds(time,occurrenceZone);
      if(key>=untilRange||seen.has(key)||exclude.has(key)||(!exception&&group.has(key)))return;
      seen.add(key);
      let def=base,from=key;
      if(ranges.length){
        let lo=0,hi=ranges.length;
        while(lo<hi){
          const mid=(lo+hi)>>1;
          if(ranges[mid].at<=key)lo=mid+1;else hi=mid;
        }
        if(lo){
          const {change,delta}=ranges[lo-1];
          if(!change)return;
          def=change;
          time=time.clone();
          time.zone=def.start.zone;
          time.adjust(Math.trunc(delta/86400),0,0,delta%86400);
          occurrenceZone=def.zone;
          from=seconds(time,occurrenceZone);
          overrideEnd=null;
        }
      }
      if(from>=range.to)return;
      const {allDay,title,place}=def;
      const to=overrideEnd?seconds(overrideEnd,occurrenceZone):def.end(time,occurrenceZone,from);
      if(!Number.isSafeInteger(from)||!Number.isSafeInteger(to)||from>=to)throw Error();
      if(to<=range.from)return;
      if(rows.length>=2000){partial=true;return}
      rows.push({from,to,allDay,title,place});
    }
    add(start);
    if(exception)return;
    for(const prop of c.getAllProperties("rdate")){
      for(const date of prop.getValues()){
        const z=prop.getParameter("tzid")||zone;
        if(date instanceof ICAL.Period)add(date.start,z,date.getEnd());
        else add(date,z);
      }
    }
    if(!c.hasProperty("rrule"))return;
    // Compare exclusions as instants, including UTC exceptions to an IANA series.
    c.removeAllProperties("rdate");
    c.removeAllProperties("exdate");
    for(const r of c.getAllProperties("rrule")){
      const rule=r.getFirstValue();
      if(!rule||rule.interval<1||rule.freq==="SECONDLY")throw Error();
      if(rule.until && rule.until.zone===ICAL.Timezone.utcTimezone && start.zone===ICAL.Timezone.localTimezone){
        const wall=clock.wall(rule.until.toUnixTime(),zone||range.zone);
        const until=ICAL.Time.fromJSDate(new Date(wall*1000),true);
        until.zone=ICAL.Timezone.localTimezone;
        rule.until=until;
      }
    }
    const iter=new ICAL.Event(c,{exceptions:[]}).iterator();
    let time;
    while((time=iter.next())){
      if(++steps>60000){partial=true;break}
      if(seconds(time,zone)>=untilRange)break;
      add(time);
      if(rows.length>=2000){partial=true;break}
    }
  }
  for(const group of events.values()){
    const main=group.get("main");
    if(main?.cancelled)continue;
    for(const [stamp,entry] of group){
      if(entry.cancelled)continue;
      try{expand(entry.c,group,stamp!=="main")}catch{skipped++}
    }
  }
  if(skipped&&skipped>=parsed)throw Error();
  return {rows,skipped,partial:partial||skipped>0};
}
self.onmessage=({data})=>{
  try{self.postMessage(expandCalendar(data.bodies,data.range))}
  catch(e){self.postMessage({error:e.message==="limit"?"Més de 4.000 cites. Tria un calendari més petit.":"El calendari iCal no és vàlid o conté dates que no es poden llegir."})}
};
