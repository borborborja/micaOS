// W1 keeps legacy clients and exported profiles independent of local access.
// W2 is used only after an authenticated watch advertises the labels.
const MicaWireless=(()=>{
  const enc=new TextEncoder(),text=new TextDecoder("utf-8",{fatal:true,ignoreBOM:true});
  const hex=bytes=>Array.from(bytes,b=>b.toString(16).padStart(2,"0")).join("");
  const fail=()=>Error("La llista de xarxes ha canviat o és incompleta. Torna-la a llegir.");
  const nameOK=s=>typeof s==="string" && s.length>0 && enc.encode(s).length<=32 && !/[\x00-\x1f\x7f]/.test(s) && text.decode(enc.encode(s))===s;
  function make(ssid,password,open=false){
    if(!nameOK(ssid))throw Error("Escriu un nom de xarxa d’entre 1 i 32 bytes.");
    if(typeof password!=="string"||/[\x00-\x1f\x7f]/.test(password)||text.decode(enc.encode(password))!==password)
      throw Error("Revisa la contrasenya de la xarxa.");
    const size=enc.encode(password).length;
    if(!size&&!open)throw Error("Escriu la contrasenya de la xarxa.");
    if(size&&(size<8||size>63&&!/^[0-9a-f]{64}$/i.test(password)))
      throw Error("La contrasenya ha de tenir entre 8 i 63 bytes o 64 dígits hexadecimals.");
    return {ssid,password,secured:!!password};
  }
  function check(state){
    if(!state||!Array.isArray(state.rows)||state.rows.length>5||!Number.isInteger(state.revision)||
       state.revision<1||state.revision>0xffffffff||typeof state.enabled!=="boolean"||
       !Number.isInteger(state.last)||state.last<0||state.last>state.rows.length||
       !Number.isInteger(state.status)||state.status<0||state.status>4)throw fail();
    const seen=new Set(),rows=[];
    for(const entry of state.rows){
      if(!entry||!nameOK(entry.ssid)||seen.has(entry.ssid)||typeof entry.secured!=="boolean")throw fail();
      seen.add(entry.ssid);
      const row={ssid:entry.ssid,secured:entry.secured};
      if(state.labels===true){
        const trust=entry.trust??0;
        if(!Number.isInteger(trust)||trust<0||trust>2||trust&&!row.secured)throw fail();
        row.trust=trust;
      }
      rows.push(row);
    }
    return {rows,revision:state.revision,last:state.last,status:state.status,enabled:state.enabled,
      ...(state.labels===true?{labels:true}:{})};
  }
  function read(lines){
    const header=/^N\|[12]\|([a-f0-9]{8})\|([01])\|([0-5])\|([0-4])\|([0-5])$/.exec(lines[0]);
    if(!header||+header[5]!==lines.length-1)throw fail();
    const labels=header[0][2]==="2";
    const rows=lines.slice(1).map(s=>{
      const match=(labels?/^W\|([01])\|((?:[0-9a-f]{2}){1,32})\|([012])$/:/^W\|([01])\|((?:[0-9a-f]{2}){1,32})$/).exec(s);
      if(!match)throw fail();
      return {ssid:text.decode(Uint8Array.from(match[2].match(/../g),v=>parseInt(v,16))),secured:match[1]==="1",trust:+match[3]};
    });
    return check({revision:parseInt(header[1],16),enabled:header[2]==="1",last:+header[3],status:+header[4],labels,rows});
  }
  function pack(state,merge=false){
    const {rows,enabled,revision}=state;
    check({...state,last:0,status:0,revision:merge?1:revision});
    if(merge && (!enabled||!rows.length))throw fail();
    const rev=merge?0:revision;
    const labels=!merge&&state.labels===true;
    const out=[87,labels?2:1,+merge,+enabled,rows.length,rev&255,(rev>>>8)&255,(rev>>>16)&255,rev>>>24];
    for(const r of rows){
      const name=enc.encode(r.ssid);
      const field=name.length|(labels?(r.trust??0)<<6:0);
      if(r.password===undefined){
        if(merge)throw fail();
        out.push(field,255,...name);
      }else{
        const entry=make(r.ssid,r.password,!r.secured);
        if(entry.secured!==r.secured)throw fail();
        const key=enc.encode(entry.password);
        out.push(field,key.length,...name,...key);
        key.fill(0);
      }
    }
    const bytes=Uint8Array.from(out);out.fill(0);
    return bytes;
  }
  const toHex=(state,merge=false)=>{const bytes=pack(state,merge);const data=hex(bytes);bytes.fill(0);return data};
  function profile(data){
    const raw=data?.known;
    if(raw!==undefined && (!Array.isArray(raw)||raw.length>4))throw fail();
    const list=[data,...(raw||[])];
    if(!data?.ssid&&raw?.length)throw fail();
    if(data?.ssid===""&&data?.password==="")return [];
    const rows=list.map(r=>make(r?.ssid,r?.password,r?.password===""));
    if(new Set(rows.map(r=>r.ssid)).size!==rows.length)throw fail();
    return rows;
  }
  function credentials(rows){
    const entries=rows.map(({ssid,password})=>({ssid,password}));
    return entries.length?{...entries[0],...(entries.length>1?{known:entries.slice(1)}:{})}:{ssid:"",password:""};
  }
  const el=(tag,cls="",value="")=>{
    const item=document.createElement(tag);item.className=cls;item.textContent=value;return item;
  };
  function button(label,call,cls="",name){
    const b=el("button",cls,label);b.type="button";b.onclick=call;
    if(name){b.setAttribute("aria-label",name);b.title=name}
    return b;
  }
  function style(root){
    const tag=el("style","",/*WIFI_STYLE*/);
    root.append(tag);
  }
  function describe(state){
    const last=state.rows[state.last-1]?.ssid;
    if(!state.enabled)return "Wi-Fi en pausa. Les xarxes es conserven.";
    if(!state.rows.length)return "Encara no hi ha cap xarxa desada.";
    if(state.status===1)return "Provant la connexió…";
    if(state.status===2&&last)return "Connectada a "+last;
    const before=state.status===4?"No s’ha pogut connectar. ":"";
    return before+(last?"Última connexió · "+last:"La Mica es connectarà quan calgui.");
  }
  // The list is edited in memory until the surrounding form is saved.
  function list(root,opts={}){
    let state,dirty=false,removing=-1;
    const box=el("div","wn");
    root.replaceChildren(box);style(root);
    const changed=()=>{
      dirty=true;state.last=0;state.status=0;removing=-1;render();opts.changed?.(state);
    };
    const upsert=(row)=>{
      const index=state.rows.findIndex(v=>v.ssid===row.ssid);
      if(index<0&&state.rows.length===5)throw Error("Ja tens cinc xarxes. Treu-ne una abans d’afegir-ne una altra.");
      if(index>=0)state.rows[index]=row;else state.rows.push(row);
      changed();
    };
    const shift=(i,j)=>{
      if(opts.before?.()===false)return;
      state.rows.splice(j,0,...state.rows.splice(i,1));changed();
      box.querySelectorAll(".wnName")[j]?.focus({preventScroll:true});
    };
    function render(){
      box.replaceChildren();
      if(!state)return;
      if(!opts.profile){
        const label=el("label","wnCheck");
        const auto=el("input");auto.type="checkbox";auto.checked=state.enabled;
        auto.onchange=()=>{state.enabled=auto.checked;changed()};
        label.append(auto,el("span","","Connexió automàtica"));box.append(label);
      }
      const top=el("div","wnTop");top.append(el("strong","","Xarxes conegudes"),el("span","",state.rows.length+" / 5"));
      box.append(top);
      if(!opts.profile||!state.rows.length)box.append(el("p","wnHint",describe(state)));
      if(state.labels&&!opts.profile)box.append(el("p","wnHint","Pocket només es connecta per Wi-Fi a Casa o en xarxes de confiança. Les xarxes obertes només serveixen per a internet."));
      state.rows.forEach((row,i)=>{
        const entry=el("div","wnRow");
        const name=button("",()=>{if(opts.before?.()!==false)opts.edit(row)},"wnName","Edita "+row.ssid);
        name.append(el("b","",row.ssid),el("small","",(i?"Prioritat "+(i+1):"Preferida")+" · "+(row.secured?"Protegida":"Oberta")));
        const up=button("↑",()=>shift(i,i-1),"wnIcon","Puja "+row.ssid);
        const down=button("↓",()=>shift(i,i+1),"wnIcon","Baixa "+row.ssid);
        up.disabled=i===0;down.disabled=i===state.rows.length-1;
        const remove=button("−",()=>{removing=i;render();box.querySelector(".wnRemove button")?.focus({preventScroll:true})},"wnIcon wnRed","Oblida "+row.ssid);
        entry.append(name,up,down,remove);box.append(entry);
        if(state.labels&&!opts.profile&&row.secured){
          const label=el("label","wnTrust","Accés local");
          const select=el("select");
          select.setAttribute("aria-label","Accés local de "+row.ssid);
          ["Només internet","De confiança","Casa"].forEach((value,k)=>{
            const option=el("option","",value);option.value=String(k);select.append(option);
          });
          select.value=String(row.trust??0);
          select.onchange=()=>{
            row.trust=Number(select.value);changed();
            box.querySelectorAll(".wnTrust select")[state.rows.slice(0,i).filter(r=>r.secured).length]?.focus({preventScroll:true});
          };
          label.append(select);box.append(label);
        }
        if(removing===i){
          const ask=el("div","wnRemove");
          ask.append(el("p","","Vols oblidar «"+row.ssid+"»?"),
            button("Cancel·la",()=>{removing=-1;render()}),
            button("Oblida",()=>{state.rows.splice(i,1);changed();opts.removed?.(row)},"wnRed"));
          box.append(ask);
        }
      });
      if(state.rows.length)box.append(el("p","wnHint","Toca el nom per canviar la clau. Les fletxes mouen la xarxa per ordre de preferència."));
      if(state.rows.length<5 && opts.add)box.append(button("+ Afegeix una xarxa",()=>{if(opts.before?.()!==false)opts.add()},"wnAdd"));
    }
    return {
      restore(data){state=data?{...data,rows:data.rows.map(r=>({...r}))}:null;dirty=false;removing=-1;render()},
      get state(){return state},get dirty(){return dirty},upsert
    };
  }
  function remote(root,host){
    const mount=el("div","wn"),hint=el("p","wnHint"),data=el("div"),fields=el("div","wnFields");
    const status=el("p","wnNotice");status.setAttribute("role","status");
    let title=el("b"),open=el("input"),ssid=el("input"),key=el("input"),pending=false,epoch=0;
    open.type="checkbox";
    for(const input of [ssid,key]){
      input.autocapitalize="off";input.spellcheck=false;input.autocomplete="off";
    }
    ssid.maxLength=32;ssid.placeholder="Nom de la Wi-Fi";
    key.type="password";key.autocomplete="new-password";key.maxLength=64;
    const field=(name,control)=>{const label=el("label","",name);label.append(control);return label};
    const check=el("label","wnCheck");check.append(open,el("span","","Xarxa oberta sense contrasenya"));
    const formButtons=el("div","wnButtons");
    const read=button("Llegeix les xarxes",()=>run("N"),"wnAction");
    const save=button("Desa a la Mica",()=>run("W"),"wnAction");
    const undo=button("Desfés",()=>{hide();pool.restore(original);notice("");buttons()});
    const editor=el("div","wnForm"),actions=el("div","wnButtons");
    const notice=(s,bad=false)=>{status.textContent=s;status.classList.toggle("wnRed",bad)};
    let original=null;
    function hide(){fields.hidden=true;ssid.value=key.value="";open.checked=false;ssid.readOnly=false;key.disabled=false}
    function show(row){
      if(!fields.hidden&&(ssid.value||key.value))return notice("Acaba o cancel·la l’edició abans de continuar.",true);
      hide();fields.hidden=false;title.textContent=row?"Canvia la clau":"Nova xarxa de 2,4 GHz";
      ssid.readOnly=!!row;ssid.value=row?.ssid||"";
      (row?key:ssid).focus();buttons();
    }
    const pool=list(data,{add:()=>show(),edit:show,before:()=>fields.hidden,changed:()=>{
      notice("Prem «Desa a la Mica» per aplicar els canvis.");buttons();
    },removed:hide});
    function buttons(){
      save.disabled=pending||!original||!pool.dirty&&fields.hidden;
      undo.disabled=pending||!pool.dirty&&fields.hidden;
      read.disabled=pending||!fields.hidden||pool.dirty;
      data.inert=pending||!fields.hidden;
      fields.inert=pending;
    }
    function collect(){
      if(fields.hidden)return;
      const row=make(ssid.value,key.value,open.checked);
      pool.upsert(row);hide();buttons();
    }
    function reset(){
      epoch++;pending=false;original=null;pool.restore(null);hide();buttons();
      editor.hidden=true;read.textContent="Llegeix les xarxes";
      hint.textContent="Autoritza la consulta a la pantalla de la Mica. Només es llegeixen els noms i l’estat de les xarxes.";
      notice("");
    }
    async function run(op){
      if(pending)return;
      const generation=epoch;
      let payload;
      try{
        if(op==="W"){
          collect();
          if(!original||!pool.dirty)return;
          payload=pack(pool.state);
        }
        pending=true;buttons();notice("Esperant la Mica…");
        const state=await host.request(op,payload,notice);
        if(generation!==epoch)return;
        if(op==="W" && (state.enabled!==pool.state.enabled || state.rows.length!==pool.state.rows.length ||
           state.rows.some((row,i)=>row.ssid!==pool.state.rows[i].ssid || row.secured!==pool.state.rows[i].secured ||
             (row.trust??0)!==(pool.state.rows[i].trust??0))))throw fail();
        original=state;pool.restore(state);editor.hidden=false;read.textContent="Torna a llegir";
        hint.textContent="La Mica prova les xarxes de 2,4 GHz en l’ordre que triïs. En canviar la contrasenya, revisa també l’accés local.";
        const after=!state.enabled?"Wi-Fi en pausa.":state.rows.length?
          "La Mica les provarà quan el Bluetooth i el panell estiguin lliures.":"Ja no hi ha cap xarxa desada.";
        notice(op==="W"?"Canvis desats i verificats. "+after:"");
      }catch(e){if(epoch===generation)notice(e.message||"No s’ha pogut llegir el rellotge.",true)}
      finally{payload?.fill(0);if(epoch===generation){pending=false;buttons()}}
    }
    key.oninput=()=>{open.checked=false};
    ssid.oninput=()=>{key.value="";open.checked=key.disabled=false};
    open.onchange=()=>{key.disabled=open.checked;key.value=""};
    formButtons.append(button("Cancel·la",()=>{hide();buttons();notice("")}),button("A la llista",()=>{
      try{collect()}catch(e){notice(e.message,true)}
    }));
    fields.append(title,field("Nom de la xarxa",ssid),field("Contrasenya nova",key),check,formButtons);
    actions.append(undo,save);editor.append(data,fields,actions);
    mount.append(hint,read,editor,status);root.replaceChildren(mount);reset();
    return {reset,notice,get pending(){return pending},get dirty(){return pool.dirty||!fields.hidden}};
  }
  return {make,read,pack,toHex,check,profile,credentials,list,remote};
})();
