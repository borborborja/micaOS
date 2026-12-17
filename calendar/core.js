// UTC seconds at the boundary with Pocket. Only the simulator expects wall
// time encoded as UTC. Civil days are Monday-based and use half-open ranges.
const clock = (() => {
  const formatters = new Map(), enc = new TextEncoder();
  const day = 86400, low = 1704067200, high = 4102444799;
  const midnight = value => Math.floor(value/day)*day;
  const weekday = date => (new Date(date*1000).getUTCDay()+6)%7;
  const date = value => new Date(value*1000).toISOString().slice(0,10);
  const hhmm = value => new Date(value*1000).toISOString().slice(11,16);
  function wall(sec,zone) {
    if(zone==="UTC")return sec;
    if(!formatters.has(zone)){
      if(!zone||zone.length>100||formatters.size>=100)throw Error("Fus horari no admès.");
      formatters.set(zone,new Intl.DateTimeFormat("en-GB",{timeZone:zone,year:"numeric",month:"2-digit",
        day:"2-digit",hour:"2-digit",minute:"2-digit",second:"2-digit",hourCycle:"h23"}));
    }
    const p={};
    for(const f of formatters.get(zone).formatToParts(new Date(sec*1000)))p[f.type]=+f.value;
    return Date.UTC(p.year,p.month-1,p.day,p.hour%24,p.minute,p.second)/1000;
  }
  function instant(civil,zone){
    if(zone==="UTC")return civil;
    const before=civil-day;
    const first=civil-(wall(before,zone)-before);
    const delta=civil-wall(first,zone);
    // On the skipped and repeated hour, use the offset before the change.
    return delta && wall(first+delta,zone)===civil ? first+delta : first;
  }
  function windowAt(now,zone){
    const today=midnight(wall(now,zone));
    return {from:Math.max(low,instant(today-14*day,zone)),to:Math.min(high,instant(today+76*day,zone)),zone,now};
  }
  function clean(input,bytes=160){
    const text=String(input??"").normalize("NFC").replace(/[\x00-\x1f\x7f-\x9f\u202a-\u202e\u2066-\u2069]/g," ").replace(/\s+/g," ").trim();
    if(enc.encode(text).length<=bytes)return text;
    let out="",size=0;
    for(const c of text){
      size+=enc.encode(c).length;
      if(size>bytes)break;
      out+=c;
    }
    return out.trimEnd();
  }
  function merge(events,range,limit=96){
    const past=[],future=[],seen=new Set();
    for(const e of events){
      if(!Number.isSafeInteger(e.from)||!Number.isSafeInteger(e.to)||e.to<=e.from||
          e.to<=range.from||e.from>=range.to||!e.title)continue;
      const key=JSON.stringify([e.from,e.to,e.title.toLocaleLowerCase("ca"),!!e.allDay]);
      if(seen.has(key))continue;
      seen.add(key);
      (e.to>range.now?future:past).push(e);
    }
    const byTime=(a,b)=>a.from-b.from || a.to-b.to;
    const rows=future.sort(byTime).concat(past.sort((a,b)=>-byTime(a,b))).slice(0,limit).sort(byTime);
    return {rows,partial:seen.size>rows.length};
  }
  function frames(events,range,id,lead,includePlace,virtual=false,partial=false){
    const chosen=merge(events,range);
    const seconds=v=>Math.max(low,Math.min(high,virtual?wall(v,range.zone):v));
    const from=seconds(range.from),to=seconds(range.to);
    const rows=chosen.rows.map(e=>{
      let start=seconds(e.from),end=seconds(e.to);
      if(end<=start && virtual)end=Math.min(high,start+e.to-e.from);
      return {...e,start,end};
    }).filter(e=>e.end>from&&e.start<to&&e.end>e.start).sort((a,b)=>a.start-b.start);
    const omitted=partial||chosen.partial||rows.length<chosen.rows.length;
    const lines=["C*"+[id,rows.length,lead,from,to,+omitted].join(",")];
    rows.forEach((e,i)=>{
      const flags=((e.color&7)<<1)|Number(!!e.allDay);
      const left="E+"+[id,i,e.start,e.end,flags].join(",")+"\t"+(clean(e.title,59)||"Cita")+"\t";
      lines.push(left+(includePlace?clean(e.place,Math.min(71,172-enc.encode(left).length)):""));
    });
    lines.push("C="+id);
    return lines;
  }
  return {day,low,high,midnight,weekday,date,hhmm,wall,instant,windowAt,clean,merge,frames};
})();
