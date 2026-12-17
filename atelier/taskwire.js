// MTS1 is also the on-flash record. A read or replacement transmits
// exactly one versioned list. The generic app catalogue has no task data.
const MicaTasks=(()=>{
  "use strict";
  const enc=new TextEncoder(),dec=new TextDecoder("utf-8",{fatal:true});
  const zero="0".repeat(16),limit=24,hash=/^[0-9a-f]{16}$/;
  const glyphs=/^[\x20-\x7eÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·]+$/u;
  const goodName=s=>typeof s==="string"&&s===s.trim()&&glyphs.test(s)&&enc.encode(s).length<=80;
  const goodDate=d=>typeof d==="string"&&(!d||/^(19|20|21)\d{6}$/.test(d)&&
    new Date(Date.UTC(+d.slice(0,4),+d.slice(4,6)-1,+d.slice(6))).toISOString().slice(0,10).replace(/-/g,"")===d);
  function validate(list){
    const fail=()=>Error("La llista de tasques té dades incorrectes o repetides. Torna-la a llegir.");
    if(!hash.test(list.source)||!Array.isArray(list.rows)||list.rows.length>limit)throw fail();
    const seen=new Set();
    for(const t of list.rows){
      if(!hash.test(t.id)||!hash.test(t.base)||t.id===zero||seen.has(t.id)||(t.base!==zero&&list.source===zero)||
          !goodName(t.title)||!goodDate(t.due)||!Number.isInteger(t.priority)||t.priority<0||t.priority>9||
          typeof t.done!=="boolean")throw fail();
      seen.add(t.id);
    }
    return list;
  }
  function row(s){
    if(!/^[a-f0-9]{32}[01]\d{9}.+$/u.test(s))throw Error("La tasca ha arribat incompleta.");
    return {id:s.slice(0,16),base:s.slice(16,32),done:s[32]==="1",priority:+s[33],
      due:s.slice(34,42)==="00000000"?"":s.slice(34,42),title:s.slice(42)};
  }
  const line=t=>t.id+t.base+Number(t.done)+t.priority+(t.due||"00000000")+t.title;
  const body=list=>"MTS1"+validate(list).source+"\n"+list.rows.map(r=>line(r)+"\n").join("");
  function encode(list){
    if(!/^[0-9a-f]{8}$/.test(list.version))throw Error("Torna a llegir les tasques abans de desar els canvis.");
    return enc.encode(list.version+body(list));
  }
  function read(lines,crc){
    const fail=()=>Error("La llista de tasques ha arribat incompleta. Torna-ho a provar.");
    const header=/^J\|([a-f0-9]{8})\|([a-f0-9]{16})\|(\d{1,2})$/.exec(lines[0]);
    if(!header||+header[3]!==lines.length-1||lines.slice(1).some(l=>!l.startsWith("T|")))throw fail();
    const list=validate({version:header[1],source:header[2],rows:lines.slice(1).map(l=>row(l.slice(2)))});
    const empty=!list.rows.length&&list.source===zero;
    if(crc(enc.encode(body(list)))!==list.version && !(empty&&list.version==="00000000"))throw fail();
    return list;
  }
  function load(bytes){
    const lines=dec.decode(bytes).split("\n"),head=lines.shift();
    if(!/^MTS1[0-9a-f]{16}$/.test(head)||lines.pop()!=="")throw Error("Fitxer de tasques incorrecte.");
    return validate({source:head.slice(4),rows:lines.map(row)});
  }
  function create(title,due="",priority=0){
    const id=Array.from(crypto.getRandomValues(new Uint8Array(8)),v=>v.toString(16).padStart(2,"0")).join("");
    return {id,base:zero,title,due,priority,done:false};
  }
  return {zero,limit,validate,goodName,goodDate,read,body,encode,load,create};
})();
