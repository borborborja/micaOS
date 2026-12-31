function mount(host){
  const view=calendarView(host.locale,host.label),reader=workerParser();
  const native=host.mode==="pocket",fileOnly=host.mode==="file",offline=host.mode==="demo"||fileOnly;
  const now=()=>Math.floor(Date.now()/1000);
  const windowAt=()=>clock.windowAt(now(),host.zone?.()||Intl.DateTimeFormat().resolvedOptions().timeZone);
  const cache=new Map();
  let subscriptions=[],files=[],editor="",local={rows:[]},tools="",lock=false,epoch=0;
  let active=null,refreshAt=0,lastPaint=0,localAt=0,visible=!native,controller=new AbortController();
  const freshID=()=>Array.from(crypto.getRandomValues(new Uint8Array(8)),n=>n.toString(16).padStart(2,"0")).join("");
  const stampAt=t=>clock.hhmm(clock.wall(t,windowAt().zone));
  const send=req=>host.request(req,controller.signal);
  const entries=()=>[...subscriptions,...files];
  const available=()=>subscriptions.some(s=>s.enabled);
  const sourceName=s=>s.kind==="file"?"Fitxer":s.kind==="sample"?"Exemple":s.kind==="ics"?"iCal":"CalDAV";
  function report(msg="",bad=false,key="Status"){
    const label=get(key);label.textContent=msg;label.hidden=!msg;label.classList.toggle("mcError",bad);
  }
  function check(n){
    if(n!==epoch||lock)throw Error("La sessió ha canviat.");
  }
  function busy(value){
    for(const id of ["Edit","Actions","Sources","Send"]){
      for(const field of get(id).querySelectorAll("button,input,select"))field.disabled=value;
    }
    get("Refresh").disabled=value;
    if(!value&&native)for(const id of ["Auto","Sync","Clear"])get(id).disabled=!local.connected;
  }
  function run(action){
    if(lock||active)return active;
    const n=epoch;
    busy(true);
    active=Promise.resolve().then(()=>{check(n);return action(n)}).catch(e=>{
      if(n===epoch&&!lock)report(e.message||"No s’ha pogut completar l’operació.",true);
    }).finally(()=>{if(n===epoch){busy(false);active=null}});
    return active;
  }
  function updateOptions(opts){
    if(!native)return;
    get("Auto").checked=!!opts.automatic;
    get("Place").checked=!!opts.locations;
    get("Lead").value=String(opts.lead||0);
    get("Auto").disabled=!opts.connected;
    if(!opts.connected)report("Pots consultar l’agenda. Connecta la Mica per sincronitzar-la.",false,"SyncText");
    else if(opts.status)report(opts.status,false,"SyncText");
  }
  async function readLocal(n,options=false){
    if(!host.read)return;
    const data=await host.read();check(n);
    if(!visible)return;
    local=data;localAt=now();
    if(options)updateOptions(data);
  }
  function combined(range,onlyRemote=false){
    const events=[];
    let incomplete=false;
    if(!onlyRemote){
      const known=host.extra?.(range)||local;
      incomplete=!!known.partial;
      for(const e of known.rows)events.push({...e,name:e.name||known.name||"Telèfon"});
    }
    for(const s of onlyRemote?subscriptions:entries()){
      if(!s.enabled)continue;
      const reading=cache.get(s.id);
      if(!reading||reading.error||reading.partial)incomplete=true;
      for(const e of reading?.rows||[])events.push({...e,name:s.name,color:s.color});
    }
    const result=clock.merge(events,range,onlyRemote?96:16000);
    result.partial||=incomplete;
    return result;
  }
  function cards(){
    const area=get("Sources");
    area.replaceChildren();
    function line(title,small,color,bad=false){
      const row=node("div","","mcSource"),body=node("div");
      body.append(node("b",title),node("small",small,bad?"mcError":""));
      row.append(swatch(node("i","","mcDot"),color),body);
      area.append(row);
      return row;
    }
    if(native)line(local.name||"Calendaris del dispositiu",local.note||"Selecciona els calendaris des de Pocket.",0,!!local.error);
    for(const s of entries()){
      const c=cache.get(s.id);
      const time=c?.at?" · "+stampAt(c.at):"";
      const text=!s.enabled?"En pausa":c?.error?c.error+(c.at?" Última lectura"+time+".":""):
        !c?"Pendent d’actualitzar":c.rows.length+(c.rows.length===1?" cita":" cites")+time+(c.partial?" · Dades parcials":"");
      const row=line(s.name,sourceName(s)+" · "+text,s.color,s.enabled&&!!c?.error);
      const opt=button("•••",()=>{tools=tools===s.id?"":s.id;cards()},"mcOptions");
      opt.setAttribute("aria-label","Opcions de "+s.name);
      opt.setAttribute("aria-expanded",String(tools===s.id));
      row.append(opt);
      if(tools===s.id){
        const actions=node("div","","mcLine mcTools");
        if(["ics","dav"].includes(s.kind))actions.append(button("Edita",()=>edit(s)));
        actions.append(button(s.enabled?"Pausa":"Activa",()=>run(n=>change(s,false,n))),
          button("Elimina",()=>run(n=>change(s,true,n))));
        area.append(actions);
      }
    }
    if(!area.children.length)area.append(node("p",offline?"Obre un fitxer .ics per provar les teves cites.":"Afegeix un enllaç iCal o un calendari CalDAV."));
    get("Refresh").hidden=offline||(!available()&&!native);
    if(active)busy(true);
  }
  function paint(publish=true){
    if(lock||!visible)return;
    const range=windowAt(),data=combined(range);
    view.update(data.rows,range,data.partial);cards();
    lastPaint=now();
    if(publish)host.publish?.(data,range);
  }
  function close(){
    get("Edit").reset();get("Edit").hidden=true;
    get("Choices").replaceChildren();get("Found").hidden=true;
    get("Actions").hidden=false;editor="";
  }
  function reset(){
    epoch++;controller.abort();controller=new AbortController();
    active=null;reader.cancel();tools="";close();busy(false);view.clear();
    get("Sources").replaceChildren();report();report("",false,"SyncText");
  }
  function showForm(){
    const dav=get("Kind").value==="dav";
    get("DAV").hidden=!dav;
    get("URL").placeholder=dav?"https://exemple.cat/dav/":"https://exemple.cat/agenda.ics";
    get("Found").hidden=true;
    get("Choices").replaceChildren();
  }
  function edit(s){
    if(lock||active)return;
    close();report();
    if(!s&&subscriptions.length>=8){report("Ja tens vuit subscripcions. Elimina’n una abans de continuar.",true);return}
    editor=s?.id||freshID();
    get("Kind").value=s?.kind||"ics";
    get("Name").value=s?.name||"";
    get("URL").value=s?.url||"";
    get("Login").value=s?.login||"";
    get("Password").value=s?.password||"";
    get("Color").value=String(s?.color??((subscriptions.length+1)%8));
    get("Actions").hidden=true;get("Edit").hidden=false;showForm();
    get("URL").focus();
  }
  function draft(){
    const address=calendarURL(get("URL").value);
    const previous=subscriptions.find(s=>s.id===editor);
    const password=get("Password").value;
    if(previous&&password&&password===previous.password&&new URL(previous.url).origin!==new URL(address).origin)
      throw Error("Per canviar de servidor, crea una subscripció nova. No es reenviarà la contrasenya.");
    const select=get("Kind").value==="dav"&&!get("Found").hidden;
    const url=select?calendarURL(get("Choices").value,address):address;
    return source({kind:get("Kind").value,url,login:get("Login").value.trim(),password,
      name:get("Name").value.trim()||new URL(url).hostname,id:editor,color:+get("Color").value,enabled:true});
  }
  async function find(n){
    report("Cercant calendaris…");
    const result=await discover(send,draft());
    check(n);
    get("Choices").replaceChildren(...result.map(e=>new Option(e.name,e.url)));
    get("Found").hidden=false;get("Choices").onchange();
    report("Tria el calendari que vols afegir.");
  }
  async function store(next,n){
    next=sources(next);
    check(n);
    await host.save(next);
    check(n);
    subscriptions=next;
    host.changed?.();
  }
  async function fetchSource(s,range,n){
    const result=await fetchEvents(send,reader.parse,s,range);
    check(n);
    return {...result,at:now(),zone:range.zone};
  }
  async function save(n){
    const s=draft();
    if(subscriptions.some(other=>other.id!==s.id&&other.url===s.url&&other.login===s.login))
      throw Error("Ja tens aquest calendari.");
    report("Comprovant l’accés i les cites…");
    const result=await fetchSource(s,windowAt(),n);
    const previous=subscriptions.find(other=>other.id===s.id);
    const next=subscriptions.filter(other=>other.id!==s.id);
    await store([...next,s],n);
    cache.set(s.id,result);
    close();tools="";refreshAt=now()+600;paint();
    report("Calendari desat. "+result.rows.length+(result.rows.length===1?" cita":" cites")+" dins del període.");
    host.modified?.(!!previous?.enabled&&(previous.url!==s.url||previous.login!==s.login||previous.kind!==s.kind));
  }
  async function change(s,remove,n){
    const transient=files.includes(s);
    if(remove&&!transient&&host.confirm&&!await host.confirm(s.name))return;
    check(n);
    const updated={...s,enabled:!s.enabled};
    let value;
    if(!remove&&updated.enabled&&!transient){
      report("Comprovant el calendari…");
      value=await fetchSource(updated,windowAt(),n);
    }
    const apply=list=>remove?list.filter(i=>i.id!==s.id):list.map(i=>i.id===s.id?updated:i);
    if(transient)files=apply(files);else await store(apply(subscriptions),n);
    if(value)cache.set(s.id,value);else if(remove||!transient)cache.delete(s.id);
    close();tools="";paint();
    report(remove?"Calendari eliminat.":s.enabled?"Calendari en pausa.":"Calendari activat.");
    host.modified?.(s.enabled);
  }
  function insertFile(name,result,kind="file"){
    const id=freshID();
    files.push({id,kind,name:clock.clean(name,60),color:files.length%8,enabled:true});
    cache.set(id,{...result,at:now()});
  }
  async function importFile(file,n){
    if(file.size>2097152)throw Error("Tria un fitxer .ics de fins a 2 MiB.");
    if(files.length>=8)throw Error("Treu un calendari de la sessió per obrir-ne un altre.");
    report("Llegint el calendari…");
    const text=await file.text();check(n);
    const result=await reader.parse([text],windowAt());
    check(n);
    insertFile(file.name,result);paint();
    report("Fitxer obert només en aquesta sessió. "+result.rows.length+(result.rows.length===1?" cita":" cites")+
      (result.partial?". Algunes cites s’han omès.":" dins del període."));
  }
  async function refresh(n,manual=false,withLocal=false){
    if(manual)report("Actualitzant els calendaris…");
    const range=windowAt();
    if(withLocal)await readLocal(n,manual);
    const queue=subscriptions.filter(s=>s.enabled);
    let errors=0;
    async function next(){
      while(queue.length){
        check(n);
        const s=queue.shift();
        try{cache.set(s.id,await fetchSource(s,range,n))}
        catch(e){
          check(n);errors++;
          const old=cache.get(s.id);
          cache.set(s.id,{...(old?.zone===range.zone?old:{}),error:e.message||"Sense connexió."});
        }
      }
    }
    await Promise.all([next(),next()]);
    check(n);
    refreshAt=now()+(errors?120:600);
    paint();
    if(manual||errors)report(errors?"Alguns calendaris no s’han pogut actualitzar. Revisa les fonts.":"Calendaris actualitzats a les "+stampAt(now())+".",!!errors);
  }
  async function snapshot(){
    if(active)await active;
    const n=epoch;
    check(n);
    if(available()&&now()+15>=refreshAt)await run(i=>refresh(i));
    check(n);
    const enabled=subscriptions.filter(s=>s.enabled);
    const data=combined(windowAt(),true);
    return {...data,unavailable:enabled.some(s=>!cache.get(s.id)?.at),stale:enabled.some(s=>!!cache.get(s.id)?.error)};
  }
  async function sync(clear,n){
    if(!clear&&available()&&now()>=refreshAt)await refresh(n);
    if(!clear&&subscriptions.some(s=>s.enabled&&!cache.get(s.id)?.at))
      throw Error("Falten calendaris. Torna a actualitzar-los o posa’ls en pausa abans d’enviar.");
    const range=windowAt(),data=combined(range);
    const options={locations:get("Place").checked,automatic:get("Auto").checked,lead:+get("Lead").value};
    check(n);
    report(clear?"Retirant les cites…":"Sincronitzant…",false,"SyncText");
    try{
      const response=await host.sync(clear,options,data,range);
      check(n);
      if(clear&&native)get("Auto").checked=false;
      report(response,false,"SyncText");
    }catch(e){if(n===epoch)report(e.message,true,"SyncText")}
  }
  function restore(list,samples=[]){
    reset();subscriptions=sources(list);files=[];cache.clear();refreshAt=0;local={rows:[]};
    for(const sample of samples)insertFile(sample.name,{rows:sample.rows},"sample");
    if(!lock){
      paint(samples.length>0);
      if(available())run(n=>refresh(n));
    }
  }
  function tick(){
    if(lock||active||!visible||document.hidden||editor)return;
    const reread=native&&now()-localAt>=600;
    if(available()&&now()>=refreshAt)run(n=>refresh(n,false,reread));
    else if(reread)run(async n=>{await readLocal(n);paint(false)});
    else if(!get("Root").closest("[hidden]")&&now()-lastPaint>=60)paint(false);
  }
  function locked(value){
    if(lock===value)return;
    lock=value;get("Root").hidden=value;
    if(value)reset();
    else{refreshAt=0;paint();tick()}
  }
  function clear(){
    lock=false;get("Root").hidden=false;reset();cache.clear();local={rows:[]};subscriptions=[];files=[];refreshAt=0;
    get("Place").checked=get("Auto").checked=false;
  }
  function jump(id){
    const target=get(id);target.focus({preventScroll:true});target.scrollIntoView({block:"start"});
  }
  get("Links").hidden=offline;
  get("Manage").onclick=()=>jump("Heading");
  get("ToWatch").onclick=()=>jump("WatchHeading");
  get("Add").hidden=offline;
  get("Import").hidden=native;
  get("Send").hidden=offline&&!fileOnly;
  get("AutoRow").hidden=get("LeadRow").hidden=!native;
  get("Hint").textContent=fileOnly?
    "Obre un fitxer .ics per enviar les cites per Bluetooth. Per actualitzar iCal i CalDAV, obre Mica Web amb el pont local o utilitza Pocket.":offline?
    "Prova local. Obre Mica Web o Pocket per subscriure’t a iCal o CalDAV. Els fitxers no surten d’aquesta sessió.":
    native?"Pocket desa les subscripcions protegides al dispositiu. Tria els calendaris locals a la pantalla anterior. Els canvis de sincronització s’apliquen quan prems «Envia a la Mica».":
      "Les subscripcions s’actualitzen cada 10 min amb Mica Web oberta. Desa el perfil xifrat al Mac per conservar-les. Els fitxers .ics només duren aquesta sessió.";
  get("Kind").onchange=showForm;
  for(const field of ["URL","Login","Password"])get(field).oninput=showForm;
  get("Choices").onchange=()=>{get("Name").value=get("Choices").selectedOptions[0]?.textContent||""};
  get("Edit").onsubmit=e=>{e.preventDefault();run(save)};
  get("Add").onclick=()=>edit();
  get("Cancel").onclick=()=>{close();report()};
  get("Discover").onclick=()=>run(find);
  get("Refresh").onclick=()=>run(n=>refresh(n,true,true));
  get("Import").onclick=()=>get("File").click();
  get("File").onchange=()=>{
    const file=get("File").files[0];
    get("File").value="";
    if(file)run(n=>importFile(file,n));
  };
  get("Sync").onclick=()=>run(n=>sync(false,n));
  get("Clear").onclick=()=>run(n=>sync(true,n));
  if(!native&&(!offline||fileOnly))report("Connecta la Mica a Bluetooth per enviar-hi les cites. Es reemplaçarà l’agenda actual.",false,"SyncText");
  return {restore,paint,locked,clear,tick,snapshot,
    list:()=>subscriptions.map(s=>({...s})),hasFiles:()=>files.some(f=>f.kind==="file"),
    hasData:()=>entries().length>0,reading:()=>combined(windowAt()),
    status:(message,error=false)=>report(message,error,"SyncText"),
    preview:async()=>{
      visible=true;
      if(active)await active;
      if(!visible)return;
      return run(async n=>{await readLocal(n,true);if(available()&&now()>=refreshAt)await refresh(n);else paint(false)});
    },
    reload:()=>{refreshAt=0;tick()},
    conceal:()=>{visible=false;close();view.clear();local={rows:[]};get("Sources").replaceChildren();report();report("",false,"SyncText")},
    init:async()=>{
      try{restore(await host.load());await active}
      catch(e){report(e.message,true);get("Actions").hidden=true;throw e}
    }
  };
}
return {mount,sources,clock};
