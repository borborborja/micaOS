// Visible only after a deliberate "Gestiona" and an authorized J reply.
// A draft is scoped to the current connection. No storage APIs or background sync.
const taskPanel=(()=>{
  let original=null,draft=null,editing="",finished=false,confirm="",revision=0;
  let plan=null,accounts=[],abort=null,stale=false;
  const panel=$("taskEditor"),dav=$("taskDav"),form=$("taskForm");
  const remote=!!service.taskRequest&&typeof MicaTaskDAV!=="undefined";
  const shown=()=>!panel.hidden;
  const dirty=()=>!!draft&&MicaTasks.body(draft)!==MicaTasks.body(original);
  const input=()=>!!editing||!!$("taskTitle").value.trim();
  let pending=false;
  function notifyPending(){
    const next=shown()&&(dirty()||input());
    if(pending!==next){pending=next;service.pendingTasks?.(pending)}
  }
  const copy=list=>({...list,rows:list.rows.map(t=>({...t}))});
  const fmt=d=>d?d.slice(6)+"/"+d.slice(4,6)+"/"+d.slice(0,4):"Sense data";
  const meta=t=>[fmt(t.due),t.priority?(t.priority<5?"Alta":t.priority>5?"Baixa":"Normal"):"",t.base===MicaTasks.zero?"Local":"CalDAV"].filter(Boolean).join(" · ");
  const info=(message="",bad=false)=>{
    $("taskMessage").hidden=!message;
    $("taskMessage").textContent=message;
    $("taskMessage").classList.toggle("problem",bad);
    if(message)report(message,bad);
  };
  function resetForm(){
    editing=confirm="";$("taskTitle").value="";$("taskDate").value="";$("taskPriority").value="0";
    $("taskAction").textContent="Nova tasca";$("taskCancelEdit").hidden=true;
    $("taskAdd").textContent="Afegeix a la llista";
  }
  function reviewOff(){
    plan=null;
    $("taskChanges").replaceChildren();$("taskReview").hidden=true;
    $("taskAccount").hidden=false;
    for(const elm of [form,$("taskRows"),$("taskReload"),$("taskWidget")])elm.inert=false;
  }
  function close(){
    ++revision;abort?.abort();abort=null;
    if(!shown())return;
    panel.hidden=true;$("programList").hidden=false;dav.open=false;
    accounts=[];draft=original=null;stale=false;
    reviewOff();resetForm();notifyPending();info();
    $("taskRows").replaceChildren();$("taskSource").replaceChildren();$("taskCollection").replaceChildren();
    $("taskSourceBox").hidden=$("taskCollections").hidden=true;
    $("taskManual").hidden=false;
    for(const name of ["taskURL","taskLogin","taskPassword"])$(name).value="";
    $("taskHost").textContent="";
    showConnection();
  }
  function canLeave(){
    if(!shown()||!dirty()&&!input())return true;
    info("Desa els canvis o prem «Desfés» abans de sortir.",true);return false;
  }
  function render(){
    if(!draft)return;
    notifyPending();
    const total=draft.rows.length,done=draft.rows.filter(t=>t.done).length;
    $("taskSummary").textContent=done===total&&total?"Tot fet":done+" de "+total+" fetes";
    $("taskCount").textContent=total+" / "+MicaTasks.limit;
    $("taskProgress").value=total?done/total:0;
    $("taskPending").textContent="Pendents · "+(total-done);$("taskDone").textContent="Fetes · "+done;
    $("taskPending").setAttribute("aria-pressed",!finished);$("taskDone").setAttribute("aria-pressed",finished);
    $("taskCommit").hidden=!dirty()&&!input();
    $("taskSave").disabled=!dirty()||input()||stale;
    $("taskAdd").disabled=!editing&&total>=MicaTasks.limit;
    $("taskReload").disabled=false;
    $("taskUnlink").hidden=draft.source===MicaTasks.zero;
    $("taskDavHint").textContent=draft.source===MicaTasks.zero?
      "Vincula una llista de tasques. Podràs triar quines tasques locals vols publicar.":
      "Tens una llista vinculada. Tria el mateix compte i la mateixa col·lecció per comparar-la amb la Mica.";
    const rows=$("taskRows");
    rows.replaceChildren();
    const visible=draft.rows.filter(t=>t.done===finished).sort((a,b)=>
      (a.due||"z").localeCompare(b.due||"z")||(a.priority||10)-(b.priority||10));
    $("taskHelp").hidden=!visible.length;
    const now=new Date(),date=new Date(now-now.getTimezoneOffset()*60000).toISOString().slice(0,10).replace(/-/g,"");
    for(const t of visible){
      const item=el("div","taskItem");
      const toggle=button("","taskToggle",()=>{
        t.done=!t.done;confirm="";info();render();
      });
      toggle.setAttribute("aria-label",(t.done?"Reobre":"Completa")+" · "+t.title);
      toggle.setAttribute("aria-pressed",t.done);
      const edit=button(t.title,"taskEdit",()=>{
        if(input()&&editing!==t.id){info("Acaba l’edició de la tasca actual.",true);return}
        editing=t.id;confirm="";info();
        $("taskTitle").value=t.title;
        $("taskAction").textContent="Edita la tasca";
        $("taskDate").value=t.due?t.due.replace(/^(.{4})(..)(..)$/,"$1-$2-$3"):"";
        $("taskPriority").value=t.priority===0||t.priority===5?"0":t.priority<5?"1":"9";
        $("taskCancelEdit").hidden=false;$("taskAdd").textContent="Aplica els canvis";
        render();$("taskTitle").focus();form.scrollIntoView({block:"nearest"});
      });
      edit.setAttribute("aria-label","Edita · "+t.title);
      edit.append(el("small",!t.done&&t.due&&t.due<date?"overdue":"",meta(t)));
      const del=button(confirm===t.id?"Confirma":"Treu","taskDelete",()=>{
        if(confirm===t.id){
          draft.rows=draft.rows.filter(x=>x!==t);confirm="";
          if(editing===t.id)resetForm();
          if(!draft.rows.some(r=>r.base!==MicaTasks.zero))draft.source=MicaTasks.zero;
          info(t.base!==MicaTasks.zero?"Es conserva a CalDAV. En tornar a comparar, la podràs tornar a baixar.":"");
        }else{confirm=t.id;info("Treu aquesta tasca només de la Mica. Pots desfer el canvi abans de desar.")}
        render();
      });
      del.setAttribute("aria-label",(confirm===t.id?"Confirma":"Treu")+" · "+t.title);
      item.append(toggle,edit,del);rows.append(item);
    }
    if(!visible.length)rows.append(el("p","empty",finished?"Encara no tens tasques fetes.":total?"No queda cap tasca pendent.":"Afegeix una tasca o tria una llista de CalDAV."));
  }
  function loaded(list){
    original=list;draft=copy(list);stale=false;reviewOff();resetForm();render();
  }
  function edit(){
    const title=trimName($("taskTitle").value),due=$("taskDate").value.replace(/-/g,"");
    const priority=+$("taskPriority").value;
    if(!MicaTasks.goodName(title)){
      info("Escriu un títol de fins a 80 bytes amb lletres, accents, números o signes del rellotge.",true);return;
    }
    if(!MicaTasks.goodDate(due)||!$("taskDate").validity.valid){info("Revisa la data de venciment.",true);return}
    if(editing){
      const previous=draft.rows.find(t=>t.id===editing);
      previous.title=title;previous.due=due;
      if(priority!==(previous.priority===0||previous.priority===5?0:previous.priority<5?1:9))previous.priority=priority;
      finished=previous.done;
    }else{
      if(draft.rows.length>=MicaTasks.limit){info("Ja hi ha 24 tasques. Treu-ne una abans de continuar.",true);return}
      finished=false;draft.rows.push(MicaTasks.create(title,due,priority));
    }
    info();resetForm();render();
  }
  async function run(fn){
    if(removed||busy||!online)return;
    const stamp=revision;
    const check=()=>{if(stamp!==revision||!active||removed||!online)throw Error("Operació cancel·lada.")};
    abort=new AbortController();
    const signal=abort.signal;
    const send=async req=>{check();const result=await service.taskRequest(req,signal);check();return result};
    setBusy(true);report("");info();
    try{
      if(arrangeCheck)await arrangeCheck;
      check();await fn(send,check);
    }catch(e){
      if(stamp!==revision||removed)return;
      if(e.message===reasons.stale)stale=true;
      const warning=plan&&MicaTaskDAV.summary(plan).writes?" Si s’ha interromput l’enviament, torna a comparar per verificar quins canvis s’han aplicat.":"";
      reviewOff();render();info((e.message||"Revisa la connexió.")+warning,true);
    }finally{
      abort=null;
      if(!removed){setBusy(false);showConnection();if($("taskMessage").textContent&&!$("taskMessage").hidden)report($("taskMessage").textContent,$("taskMessage").classList.contains("problem"))}
    }
  }
  async function persist(list,check){
    const read=await requestStudio("T","",MicaTasks.encode(list));
    check();
    if(MicaTasks.body(read)!==MicaTasks.body(list))throw Error("La llista verificada no coincideix amb l’enviada. Torna a llegir-la.");
    loaded(read);
    await service.changed?.("T");
  }
  function open(){
    return run(async(send,check)=>{
      const list=await requestStudio("J");check();
      closeHome();$("programList").hidden=true;panel.hidden=false;
      finished=false;loaded(list);report("");
      $("taskOffline").hidden=remote;dav.hidden=!remote;
      service.reveal?.();panel.scrollIntoView({block:"start"});
    });
  }
  function selected(){
    const saved=accounts.find(a=>a.id===$("taskSource").value);
    if(saved)return MicaTaskDAV.account({url:saved.url,login:saved.login,saved:saved.id});
    return MicaTaskDAV.account({url:$("taskURL").value,login:$("taskLogin").value,password:$("taskPassword").value});
  }
  function clean(){
    if(stale||dirty()||input()){
      info(stale?"Torna a llegir la Mica. Conserva els canvis pendents abans de desfer l’esborrany.":
        "Acaba l’edició i desa la llista a la Mica abans de comparar-la.",true);return false;
    }
    return true;
  }
  async function sources(){
    if(!shown()||!dav.open||!remote||!service.taskSources||plan||accounts.length)return;
    const rev=revision;
    try{
      const data=await service.taskSources();
      if(rev!==revision||!dav.open||!shown())return;
      accounts=data.filter(s=>s.id&&s.name&&s.url);
      const pick=$("taskSource");
      pick.replaceChildren(new Option("Un altre compte",""),...accounts.map(s=>new Option(s.name+" · "+new URL(s.url).hostname,s.id)));
      $("taskSourceBox").hidden=!accounts.length;
    }catch{if(rev===revision)info("No s’han pogut llegir les subscripcions. Pots indicar les dades manualment.",true)}
  }
  function compare(){
    if(!clean())return;
    return run(async(send,check)=>{
      const config=selected();
      report("Llegint la col·lecció de CalDAV…");
      const next=MicaTaskDAV.compare(send,config,original);
      const result=await next;check();plan=result;
      showPlan();report("");
    });
  }
  function totals(){
    const s=MicaTaskDAV.summary(plan),over=s.count>MicaTasks.limit;
    const label=$("taskTotals");
    label.classList.toggle("problem",over);
    label.textContent=[s.count+" / 24 a la Mica",s.reads+" per baixar",s.writes+" per enviar",
      plan.unchanged+" iguals",s.conflicts?s.conflicts+" conflictes pendents":"",
      plan.skipped?plan.skipped+" sense importar per format, recurrència o caràcters no admesos":"",
      over?"Tria menys tasques.":""].filter(Boolean).join(" · ");
    $("taskApply").disabled=over||!s.changes;
    $("taskApply").textContent=s.changes?"Sincronitza · "+s.changes:"Cap canvi seleccionat";
  }
  function showPlan(){
    $("taskAccount").hidden=true;$("taskReview").hidden=false;
    for(const elm of [form,$("taskRows"),$("taskReload"),$("taskWidget")])elm.inert=true;
    const list=$("taskChanges");
    list.replaceChildren();$("taskHost").textContent=plan.config.url;
    const describe=r=>[r.title,fmt(r.due),r.done?"Feta":"Pendent",r.priority?"Prioritat "+r.priority:""].filter(Boolean).join(" · ");
    for(const step of plan.updates){
      const item=el("div","taskChange"+(step.note==="Conflicte"?" conflict":""));
      item.append(el("strong","",step.note));
      if(step.local)item.append(el("small","","Mica · "+describe(step.local)));
      if(step.remote)item.append(el("small","","CalDAV · "+describe(step.remote.row)));
      const choice=el("select");
      choice.setAttribute("aria-label","Acció · "+(step.local||step.remote.row).title);
      for(const action of step.choices)choice.append(new Option(MicaTaskDAV.text[action],action));
      choice.value=step.action;choice.onchange=()=>{step.action=choice.value;totals()};
      choice.disabled=step.choices.length===1;
      item.append(choice);list.append(item);
    }
    if(!plan.updates.length)list.append(el("p","empty",plan.unchanged?"Ja està tot al dia.":"Cap tasca compatible en aquesta llista."));
    totals();$("taskReview").scrollIntoView({block:"nearest"});
  }
  function apply(){
    if(!plan||!clean())return;
    run(async(send,check)=>{
      const pending=plan,summary=MicaTaskDAV.summary(pending);
      if(summary.writes){
        const fresh=await requestStudio("J");check();
        if(fresh.version!==pending.list.version)throw Error(reasons.stale);
      }
      const updated=await MicaTaskDAV.apply(send,pending,(i,n)=>report("Enviant a CalDAV · "+(i+1)+" / "+n));
      check();await persist(updated,check);
      info("Llista verificada. "+summary.reads+" baixades i "+summary.writes+" enviades a CalDAV."+
        (summary.conflicts?" Queden "+summary.conflicts+" conflictes pendents.":""));
    });
  }
  $("taskExit").onclick=()=>{if(canLeave()){close();report("");transact("?");service.reveal?.()}};
  $("taskWidget").onclick=()=>{if(canLeave())stageWidget("T")};
  $("taskPending").onclick=()=>{finished=false;confirm="";render()};
  $("taskDone").onclick=()=>{finished=true;confirm="";render()};
  $("taskTitle").oninput=()=>{info();render()};
  $("taskTitle").onkeydown=e=>{if(e.key==="Enter"&&!e.isComposing){e.preventDefault();edit()}};
  $("taskAdd").onclick=edit;
  $("taskCancelEdit").onclick=()=>{resetForm();info();render()};
  $("taskUndo").onclick=()=>{loaded(original);info()};
  $("taskSave").onclick=()=>run(async(send,check)=>{
    await persist(draft,check);info("Llista desada i verificada a la Mica.");
  });
  $("taskReload").onclick=()=>{if(canLeave())run(async(send,check)=>{
    const list=await requestStudio("J");check();loaded(list);info("Llista actualitzada.");
  })};
  dav.ontoggle=sources;
  $("taskDiscover").onclick=()=>run(async(send,check)=>{
    const account=MicaTaskDAV.account({url:$("taskURL").value,login:$("taskLogin").value,password:$("taskPassword").value},false);
    report("Cercant col·leccions de CalDAV…");
    const result=await MicaTaskDAV.discover(send,account);check();
    $("taskCollection").replaceChildren(...result.map(s=>new Option(s.name,s.url)));
    $("taskCollections").hidden=false;$("taskURL").value=$("taskCollection").value;
    report("");
  });
  $("taskSource").onchange=()=>{
    $("taskManual").hidden=!!$("taskSource").value;
    $("taskPassword").value="";info();
  };
  $("taskURL").oninput=()=>{$("taskCollections").hidden=true};
  $("taskCollection").onchange=()=>{$("taskURL").value=$("taskCollection").value};
  $("taskCompare").onclick=compare;
  $("taskBack").onclick=()=>{reviewOff();info()};
  $("taskApply").onclick=apply;
  $("taskUnlink").onclick=()=>{
    if(!clean())return;
    draft.source=MicaTasks.zero;
    for(const t of draft.rows)t.base=MicaTasks.zero;
    render();info("Les tasques passaran a ser locals quan desis la llista. Els originals es conservaran al servidor.");
  };
  return {open,close,canLeave,shown,dirty:()=>dirty()||input()};
})();
