// Deliberately limited to reads. Each bridge generates the HTTP method,
// Depth and XML itself from an operation and two UTC timestamps.
function calendarURL(value,base){
  let u;
  try{
    if(!value||/[\x00-\x1f\x7f\\]/.test(value))throw Error();
    u=new URL(String(value).trim().replace(/^webcals?:\/\//i,"https://"),base);
    if(u.protocol!=="https:"||!u.hostname||u.password||u.username||u.hash||u.href.includes("#")||
       u.href.length>2048||u.port==="0")throw Error();
  }catch{throw Error("Escriu una adreça HTTPS o webcal vàlida, sense usuari ni contrasenya.")}
  if(base && u.origin!==new URL(base).origin)
    throw Error("El servidor redirigeix a un altre domini o port. Introdueix l’adreça final per autoritzar-la.");
  return u.href;
}
function source(raw){
  const {name,url,kind,id,color,enabled,login,password}=raw||{};
  if(!["ics","dav"].includes(kind)||typeof name!=="string"||!clock.clean(name,60)||
     typeof url!=="string"||typeof id!=="string"||!/^[a-f0-9]{16}$/.test(id)||
     !Number.isInteger(color)||color<0||color>7||typeof enabled!=="boolean"||
     typeof login!=="string"||typeof password!=="string"||!!login!==!!password||
     login.length>320||password.length>512||/[:\x00-\x1f\x7f]/.test(login)||/[\x00-\x1f\x7f]/.test(password))
    throw Error("Revisa el nom i l’accés. Per a un calendari privat, indica l’usuari i una contrasenya d’aplicació.");
  return {name:clock.clean(name,60),url:calendarURL(url),kind,id,color,enabled,login,password};
}
function sources(input){
  if(!Array.isArray(input)||input.length>8||new Set(input.map(s=>s.id)).size!==input.length)
    throw Error("Pots tenir fins a vuit subscripcions.");
  return input.map(source);
}
const stamp=t=>new Date(t*1000).toISOString().replace(/[-:]/g,"").slice(0,15)+"Z";
async function query(send,s,op,range){
  let url=s.url;
  for(let n=0;n<4;n++){
    const req={op,url,login:s.login,password:s.password};
    if(op==="report")Object.assign(req,{start:stamp(range.from),end:stamp(range.to)});
    const result=await send(req);
    if([301,302,303,307,308].includes(result.status)){
      url=calendarURL(result.location,url);
      continue;
    }
    if(result.status===401||result.status===403)throw Error("Accés denegat. Comprova l’usuari, la contrasenya d’aplicació i els permisos de lectura.");
    if(result.status===404||result.status===405)throw Object.assign(Error("No s’ha trobat el calendari. Revisa l’adreça o cerca els calendaris."),{missing:true});
    if(result.status===507)throw Error("Hi ha massa resultats. Tria un calendari més petit.");
    if(![200,207].includes(result.status)||typeof result.body!=="string")throw Error("El servidor no ha retornat cap calendari vàlid.");
    if(result.body.length>2097152)throw Error("El calendari supera el límit de 2 MiB.");
    return {body:result.body,url};
  }
  throw Error("Massa redireccions. Revisa l’adreça del calendari.");
}
const DAV="DAV:",CAL="urn:ietf:params:xml:ns:caldav";
const elements=(root,key,ns=DAV)=>Array.from(root?.getElementsByTagNameNS(ns,key)||[]);
const content=(root,key,ns)=>elements(root,key,ns)[0]?.textContent?.trim()||"";
function properties(xml){
  if(/<!DOCTYPE|<!ENTITY/i.test(xml))throw Object.assign(Error("Resposta XML no admesa."),{missing:true});
  const root=new DOMParser().parseFromString(xml,"application/xml").documentElement;
  if(root.localName!=="multistatus"||root.namespaceURI!==DAV)throw Object.assign(Error("El servidor no ha retornat una resposta CalDAV."),{missing:true});
  if(elements(root,"number-of-matches-within-limits",CAL).length)throw Error("La llista de cites del servidor és incompleta.");
  const success=status=>/^HTTP\/[\d.]+\s+2\d\d(\s|$)/i.test(status);
  return elements(root,"response").map(node=>{
    const groups=elements(node,"propstat").filter(p=>success(content(p,"status"))).map(p=>elements(p,"prop")[0]).filter(Boolean);
    const get=(k,ns)=>groups.map(p=>elements(p,k,ns)[0]).find(Boolean);
    const status=Array.from(node.children).find(e=>e.localName==="status")?.textContent.trim();
    if(status&&!success(status))throw Error("El servidor ha retornat una llista incompleta.");
    return {get,href:content(node,"href"),title:get("displayname")?.textContent?.trim(),
      calendar:!!elements(get("resourcetype"),"calendar",CAL).length};
  });
}
async function discover(send,s,component=""){
  async function inspect(url,op="discover"){
    const response=await query(send,{...s,url},op);
    return {url:response.url,entries:properties(response.body)};
  }
  let info;
  try{info=await inspect(s.url)}
  catch(e){
    if(!e.missing||new URL(s.url).pathname!=="/"||new URL(s.url).search)throw e;
    info=await inspect(calendarURL("/.well-known/caldav",s.url));
  }
  function collections({url,entries}){
    const unique=new Map();
    for(const entry of entries){
      if(!entry.calendar||!entry.href)continue;
      // RFC 4791 §5.2.3. An absent set makes no restriction on the collection.
      if(component){
        const supported=entry.get("supported-calendar-component-set",CAL);
        if(supported&&!elements(supported,"comp",CAL).some(el=>(el.getAttribute("name")||"").toUpperCase()===component))continue;
      }
      const target=calendarURL(entry.href,url);
      unique.set(target,{url:target,name:clock.clean(entry.title||"Calendari "+(unique.size+1),60)});
      if(unique.size===100)break;
    }
    return [...unique.values()];
  }
  const direct=collections(info);
  if(direct.length)return direct;
  function link(info,key,ns){
    const href=info.entries.map(r=>content(r.get(key,ns),"href")).find(Boolean);
    return href?calendarURL(href,info.url):"";
  }
  let home=link(info,"calendar-home-set",CAL);
  if(!home){
    const principal=link(info,"current-user-principal",DAV);
    if(principal){
      const person=await inspect(principal);
      home=link(person,"calendar-home-set",CAL);
    }
  }
  const found=collections(await inspect(home||info.url,"list"));
  if(!found.length&&component==="VTODO")throw Error("No s’ha trobat cap llista de tasques. Prova l’adreça completa d’una col·lecció que admeti VTODO.");
  if(!found.length)throw Error("No s’han trobat calendaris. Prova l’adreça completa de la col·lecció CalDAV.");
  return found;
}
async function fetchEvents(send,parse,s,range){
  const {body}=await query(send,s,s.kind==="ics"?"ics":"report",range);
  if(s.kind==="ics")return parse([body],range);
  const bodies=[];
  for(const entry of properties(body)){
    const calendar=entry.get("calendar-data",CAL)?.textContent;
    if(calendar)bodies.push(calendar);
    else if(!entry.calendar)throw Error("Falten dades d’algunes cites. Es conserva l’última lectura.");
  }
  if(bodies.length>4000)throw Error("Més de 4.000 cites. Tria un calendari més petit.");
  return parse(bodies,range);
}
function workerParser(){
  const running=new Set();
  function parse(bodies,range){
    return new Promise((resolve,reject)=>{
      const bytes=Uint8Array.from(atob(/*CALENDAR_WORKER*/),s=>s.charCodeAt(0));
      const url=URL.createObjectURL(new Blob([bytes],{type:"text/javascript"}));
      let worker,timer;
      const finish=(value,error)=>{
        clearTimeout(timer);
        worker?.terminate();
        URL.revokeObjectURL(url);
        running.delete(abort);
        if(error)reject(Error(error));else resolve(value);
      };
      const abort=()=>finish(null,"S’ha aturat la lectura.");
      try{
        worker=new Worker(url);
        running.add(abort);
        worker.onmessage=e=>finish(e.data,e.data.error);
        worker.onerror=e=>{e.preventDefault();finish(null,"No s’ha pogut llegir el calendari.")};
        timer=setTimeout(()=>finish(null,"El calendari és massa complex. Redueix les recurrències."),6000);
        worker.postMessage({bodies,range});
      }catch{finish(null,"Aquest navegador no pot obrir el lector de calendaris.")}
    });
  }
  return {parse,cancel(){for(const abort of running)abort()}};
}
