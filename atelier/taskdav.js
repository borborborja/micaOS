// Loaded by Mica Web and Pocket only. The AP and offline demo use the
// same local list, with no network bridge or access to saved credentials.
const MicaTaskDAV=(()=>{
  "use strict";
  const clock={clean:(s,n)=>String(s).replace(/[\x00-\x1f\x7f]/g," ").trim().slice(0,n)};
  /*DAV_COMMON*/
  const {zero,limit}=MicaTasks,enc=new TextEncoder();
  const etag=/^"[!#-\x5b\x5d-\x7e]{1,160}"$/;
  let localDigest=null;
  function setDigest(fn){localDigest=fn}
  async function digest(text){
    if(!crypto.subtle){
      const id=await localDigest?.(text);
      if(!/^[a-f0-9]{16}$/.test(id))throw Error("No s’ha pogut validar la tasca amb el dispositiu.");
      return id;
    }
    const bytes=await crypto.subtle.digest("SHA-256",enc.encode(text));
    return Array.from(new Uint8Array(bytes,0,8),n=>n.toString(16).padStart(2,"0")).join("");
  }
  const state=t=>JSON.stringify([t.title,t.due,t.priority,t.done]);
  const fingerprint=t=>digest(state(t));
  function account(input,collection=true){
    const raw=String(input.url||"").trim(),login=String(input.login||"").trim(),password=String(input.password||"");
    const saved=input.saved;
    if((!saved&&!!login!==!!password)||login.length>320||password.length>512||login.includes(":")||
       /[\x00-\x1f\x7f]/.test(login+password))throw Error("Revisa l’usuari i la contrasenya d’aplicació.");
    const u=new URL(calendarURL(raw));
    if(u.search||u.href.includes("?"))throw Error("Indica la URL CalDAV sense paràmetres.");
    if(collection&&!u.pathname.endsWith("/"))u.pathname+="/";
    if(saved&&u.href!==raw)throw Error("Aquesta subscripció necessita la URL de la col·lecció acabada en /.");
    return {url:u.href,login,password,...(saved?{saved}:{})};
  }
  function fold(line){
    let out="",len=0;
    for(const letter of line){
      const size=enc.encode(letter).length;
      if(len+size>75){out+="\r\n ";len=1}
      out+=letter;len+=size;
    }
    return out;
  }
  const escaped=s=>s.replace(/[\\,;]/g,c=>"\\"+c);
  const unescape=s=>s.replace(/\\([nN\\,;])/g,(_,c)=>c==="n"||c==="N"?"\n":c);
  const strong=r=>r&&etag.test(r.tag)&&!!r.member;
  const skip=()=>{throw Error("Tasca no compatible")};
  // Keep the original lines of each accepted object. An edit changes only
  // requested fields and timestamps. Unknown properties survive the PUT.
  async function parse(body,url,href,tag){
    if(typeof body!=="string"||body.includes("\0")||enc.encode(body).length>24000)skip();
    const lines=body.replace(/\r\n?/g,"\n").replace(/\n[ \t]/g,"").trim().split("\n");
    const markers=lines.filter(l=>/^(BEGIN|END):/i.test(l)).map(s=>s.toUpperCase()).join("|");
    if(markers!=="BEGIN:VCALENDAR|BEGIN:VTODO|END:VTODO|END:VCALENDAR"||
        lines.some(l=>/^(METHOD|RRULE|RDATE|EXRULE|EXDATE|RECURRENCE-ID|ATTENDEE|ORGANIZER|DURATION)[:;]/i.test(l)))skip();
    const start=lines.findIndex(l=>/^BEGIN:VTODO$/i.test(l)),end=lines.findIndex(l=>/^END:VTODO$/i.test(l));
    const data=new Map();
    for(let i=start+1;i<end;i++){
      const part=/^([A-Z0-9-]+)(;[^:]*)?:(.*)$/i.exec(lines[i]);
      if(!part)skip();
      const name=part[1].toUpperCase();
      if(!["UID","SUMMARY","STATUS","COMPLETED","DUE","PRIORITY","PERCENT-COMPLETE","SEQUENCE","DTSTART","DTSTAMP","LAST-MODIFIED"].includes(name))continue;
      if(data.has(name))skip();
      data.set(name,{index:i,value:part[3],params:part[2]||""});
    }
    const value=k=>data.get(k)?.value||"";
    const uid=value("UID"),title=unescape(value("SUMMARY")).normalize("NFC");
    if(!uid||uid.length>1024||!MicaTasks.goodName(title)||/ENCODING=|ALTREP=/i.test(data.get("SUMMARY")?.params))skip();
    const status=value("STATUS").toUpperCase();
    if(!["","NEEDS-ACTION","IN-PROCESS","COMPLETED"].includes(status))skip();
    const done=status==="COMPLETED"||(!status&&(!!value("COMPLETED")||value("PERCENT-COMPLETE")==="100"));
    const date=value("DUE"),due=date.slice(0,8);
    if(date&&!/^\d{8}(?:T\d{6}Z?)?$/.test(date) || !MicaTasks.goodDate(due) ||
       !/^\d?$/.test(value("PRIORITY")) || !/^\d{0,8}$/.test(value("SEQUENCE")))skip();
    const priority=Number(value("PRIORITY"));
    const id=/^mica-([a-f0-9]{16})@micaos$/.exec(uid)?.[1]||await digest("VTODO\n"+uid);
    if(id===zero)skip();
    const row={title,due,priority,done,id};
    row.base=await fingerprint(row);
    let member="";
    if(href){
      const target=calendarURL(href,url);
      if(!target.startsWith(url))skip();
      const segment=target.slice(url.length);
      if(/^[a-zA-Z0-9._~-]{1,180}\.ics$/.test(segment))member=segment;
    }
    return {tag,member,row,lines,data,end};
  }
  function write(remote,task,now=Date.now()){
    const updated=stamp(Math.floor(now/1000));
    const lines=remote?[...remote.lines]:["BEGIN:VCALENDAR","VERSION:2.0","PRODID:-//micaOS//Tasques 1//CA",
      "BEGIN:VTODO","UID:mica-"+task.id+"@micaos","CREATED:"+updated,"END:VTODO","END:VCALENDAR"];
    const added=[];
    const put=(name,value,params="")=>{
      const prop=remote?.data.get(name),line=value===null?null:name+params+":"+value;
      if(prop)lines[prop.index]=line;
      else if(line)added.push(line);
    };
    const old=remote?.row;
    if(!old||task.title!==old.title)put("SUMMARY",escaped(task.title),remote?.data.get("SUMMARY")?.params);
    if(!old||task.priority!==old.priority)put("PRIORITY",task.priority||null);
    if(!old||task.due!==old.due){
      const previous=remote?.data.get("DUE"),start=remote?.data.get("DTSTART")?.value;
      const due=task.due?task.due+(previous?.value.slice(8)||""):"";
      if(start&&due&&(start>=due||start.length!==due.length))
        throw Error("El venciment ha de ser posterior a l’inici i tenir el mateix format. Canvia’l a CalDAV.");
      put("DUE",due||null,previous?.params||(due.length===8?";VALUE=DATE":""));
    }
    if(!old||task.done!==old.done){
      put("STATUS",task.done?"COMPLETED":"NEEDS-ACTION");
      put("PERCENT-COMPLETE",task.done?"100":"0");
      put("COMPLETED",task.done?updated:null);
    }
    put("LAST-MODIFIED",updated);put("DTSTAMP",updated);
    const sequence=remote?.data.get("SEQUENCE");
    if(sequence)put("SEQUENCE",String(+sequence.value+1));
    lines.splice(remote?remote.end:6,0,...added);
    const body=lines.filter(l=>l!==null).map(fold).join("\r\n")+"\r\n";
    if(enc.encode(body).length>24576)throw Error("La tasca supera els 24 KiB.");
    return body;
  }
  function error(status){
    if([401,403].includes(status))return Error("Accés denegat. Revisa la contrasenya d’aplicació i els permisos de la llista.");
    if([409,412].includes(status))return Error("Ha canviat una tasca a CalDAV. Torna a comparar les llistes.");
    if(status===507)return Error("CalDAV ha retornat massa resultats. Tria una llista més petita.");
    return Error("CalDAV ha respost amb el codi "+status+". Comprova l’adreça final i que la col·lecció admet VTODO.");
  }
  async function read(send,config){
    const result=await send({...config,op:"todos"});
    if(result.status!==207||typeof result.body!=="string")throw error(result.status);
    if(result.body.length>2097152)throw error(507);
    const entries=properties(result.body);
    if(entries.length>2000)throw error(507);
    const items=new Map(),members=new Set();
    let skipped=0;
    for(const entry of entries){
      if(entry.calendar)continue;
      const raw=entry.get("calendar-data",CAL)?.textContent;
      let item;
      if(!raw)throw Error("CalDAV ha retornat tasques sense contingut. Revisa els permisos de lectura.");
      try{item=await parse(raw,config.url,entry.href,entry.get("getetag")?.textContent?.trim()||"")}
      catch(e){if(e.message!=="Tasca no compatible")throw e;skipped++;continue}
      const {id}=item.row;
      if(items.has(id)||item.member&&members.has(item.member))throw Error("CalDAV ha retornat tasques repetides.");
      items.set(id,item);
      if(item.member)members.add(item.member);
    }
    return {items,skipped};
  }
  const text={
    keep:"Deixa pendent",local:"Conserva a la Mica",link:"Enllaça",pull:"Baixa a la Mica",
    push:"Envia a CalDAV",create:"Publica a CalDAV",detach:"Desvincula",skip:"Omet"
  };
  async function compare(send,config,list){
    const source=await digest("CalDAV\n"+config.url+"\n"+config.login);
    if(list.source!==zero&&source!==list.source)
      throw Error("Hi ha una altra llista vinculada. Tria el mateix compte i URL o desvincula-la abans de canviar.");
    const {items,skipped}=await read(send,config),updates=[];
    let unchanged=0,space=limit-list.rows.length;
    const add=(local,remote,note,choices,action=choices[0])=>updates.push({local,remote,note,choices,action});
    for(const local of list.rows){
      const remote=items.get(local.id);
      if(!remote){
        if(local.base===zero)add(local,null,"Només a la Mica",["local","create"]);
        else add(local,null,"Absent o incompatible a CalDAV",["keep","detach"]);
        continue;
      }
      items.delete(local.id);
      const here=await fingerprint(local),there=remote.row.base;
      if(here===there){
        if(local.base===there)unchanged++;
        else add(local,remote,"Mateix contingut",["link"]);
      }else if(here===local.base){
        add(local,remote,"Canvi a CalDAV",["pull","keep"]);
      }else if(there===local.base){
        add(local,remote,strong(remote)?"Canvi a la Mica":"CalDAV sense versió segura",
          strong(remote)?["push","keep"]:["keep","pull"]);
      }else{
        add(local,remote,"Conflicte",strong(remote)?["keep","pull","push"]:["keep","pull"]);
      }
    }
    const order=(a,b)=>a.row.done-b.row.done||(a.row.due||"z").localeCompare(b.row.due||"z")||
      (a.row.priority||10)-(b.row.priority||10);
    for(const remote of [...items.values()].sort(order)){
      const pull=!remote.row.done&&space>0;
      if(pull)space--;
      add(null,remote,"Només a CalDAV",["pull","skip"],pull?"pull":"skip");
    }
    return {config,list,source,updates,unchanged,skipped};
  }
  function summary(plan){
    let changes=0,reads=0,writes=0,extra=0,conflicts=0;
    for(const item of plan.updates){
      if(!item.choices.includes(item.action))throw Error("Tria una acció vàlida.");
      if(item.action==="pull"){reads++;if(!item.local)extra++}
      if(item.action==="push"||item.action==="create")writes++;
      if(["pull","push","create","link","detach"].includes(item.action))changes++;
      if(item.action==="keep"&&item.note==="Conflicte")conflicts++;
    }
    return {changes,reads,writes,conflicts,count:plan.list.rows.length+extra};
  }
  async function apply(send,plan,progress){
    const stats=summary(plan);
    if(stats.count>limit)throw Error("La Mica admet fins a 24 tasques. Tria’n menys.");
    const rows=new Map(plan.list.rows.map(r=>[r.id,r]));
    const work=[];
    for(const {local,remote,action} of plan.updates){
      if(action==="pull"||action==="link")rows.set(remote.row.id,remote.row);
      if(action==="detach")rows.set(local.id,{...local,base:zero});
      if(action==="push"||action==="create"){
        if(remote&&!strong(remote))throw Error("El servidor no ha proporcionat una versió segura per editar la tasca.");
        const member=remote?.member||"mica-"+local.id+".ics",etag=remote?.tag||"*";
        work.push({id:local.id,data:{...plan.config,op:"putTodo",confirm:true,member,etag,body:write(remote,local)}});
      }
    }
    // Validate all changes before the first PUT. A conditional create and
    // stable UID make a retry safe even after a lost final response.
    let completed=0;
    for(const {data} of work){
      progress?.(completed,work.length);
      const result=await send(data);
      if(![200,201,204].includes(result.status))throw error(result.status);
      ++completed;
    }
    if(work.length){
      const {items}=await read(send,plan.config);
      for(const {id} of work){
        const r=items.get(id)?.row;
        if(!r||state(r)!==state(rows.get(id)))throw Error("No s’ha pogut verificar la resposta de CalDAV. Torna a comparar.");
        rows.set(id,r);
      }
    }
    const list={...plan.list,rows:[...rows.values()]};
    list.source=list.rows.some(r=>r.base!==zero)?plan.source:zero;
    return MicaTasks.validate(list);
  }
  return {account,discover:(send,s)=>discover(send,s,"VTODO"),compare,summary,apply,text,write,parse,setDigest};
})();
