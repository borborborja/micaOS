/* Private control surface. Reads return only counts and switches. Never
 * include credentials in a design, localStorage, profile or status message. */
const MicaCopies=(()=>{
  const encoder=new TextEncoder();
  const states=["Al dia","En espera","Copiant…","Connecta Pocket","Revisa el Wi-Fi","Revisa l’hora",
    "Comprova la connexió i el certificat","Revisa l’accés","Revisa la carpeta","El servidor ha rebutjat la còpia",
    "El contingut no coincideix","Error en desar","En pausa","Connecta l’USB","Es tornarà a provar","Error de lectura"];
  const invalid=()=>Error("La Mica ha retornat un estat incomplet. Torna’l a llegir.");
  function parse(lines){
    const row=lines[0]?.split("|");
    if(lines.length!==1||row?.length!==13||row[0]!=="Q"||row[1]!=="1"||!/^[a-f0-9]{8}$/.test(row[2])||
       row.slice(3).some(s=>!/^(0|[1-9]\d{0,9})$/.test(s)))throw invalid();
    const [mask,flags,paused,local,remote,a,d,active,id,wifi]=row.slice(3).map(Number);
    if(mask>3||![0,1,4,5,8,9,12,13].includes(flags)||paused>1||local>99||remote>99||!states[a]||!states[d]||
       ![0,1,2,4].includes(active)||id>4294967294||wifi>1)throw invalid();
    return {rev:row[2],mask,flags,paused,pending:[local,remote],issues:[a,d],active,id,wifi};
  }
  function folder(value){
    const s=value.trim();
    const error=()=>Error("Indica una carpeta HTTPS existent, sense credencials ni paràmetres.");
    if(!/^https:\/\/[^/?#\\@]+(?:\/[^?#\\]*)?$/i.test(s)||/[\x00-\x1f\x7f]/.test(s))throw error();
    let url;
    try{
      const path=s.replace(/^https:\/\/[^/]+/i,"");
      for(const segment of path.split("/")){
        const decoded=decodeURIComponent(segment);
        if([".",".."].includes(decoded)||/[\x00-\x1f\x7f/%\\]/.test(decoded))throw error();
      }
      url=new URL(s);
    }catch{throw error()}
    if(!url.host||url.host.length>80||url.port==="0"||!/^[a-z0-9.-]+$/.test(url.hostname)||
       url.username||url.password||url.search||url.hash||url.pathname.includes("//"))throw error();
    if(!url.pathname.endsWith("/"))url.pathname+="/";
    const text=url.href;
    if(text.length>256||!/^[a-zA-Z0-9/@!$&'()*+,=:.~_%-]+$/.test(text))throw error();
    return text;
  }
  function body(state,mask,flags,key,url,user,pass){
    if(!state||!Number.isInteger(mask)||!Number.isInteger(flags)||mask<0||mask>3||flags<0||flags>15||(!mask&&flags))throw invalid();
    if(mask&1){
      if(!(key==="-"&&(state.mask&1))&&!/^[a-f0-9]{32}$/.test(key))
        throw Error("Activa Android des de Mica Pocket al telèfon que rebrà les gravacions.");
    }else key="";
    if(!(mask&2)){url=user=pass=""}
    else if(url==="-"&&(state.mask&2)){user=pass=""}
    else{
      url=folder(url);user=user.trim();
      if(!user||/[\x00-\x1f\x7f:]/.test(user)||encoder.encode(user).length>80)
        throw Error("Revisa l’usuari de WebDAV. Admet fins a 80 bytes i no pot contenir dos punts.");
      if(!pass||/[\x00-\x1f\x7f]/.test(pass)||encoder.encode(pass).length>160)
        throw Error("Cal una contrasenya d’aplicació de fins a 160 bytes.");
    }
    return encoder.encode(["MAB1"+state.rev+mask+flags.toString(16),key,url,user,pass].join("\n"));
  }
  function panel(host,bridge){
    const root=host.shadowRoot||host.attachShadow({mode:"open"});
    root.innerHTML=/*COPIES_UI*/;
    const $=id=>root.getElementById(id);
    const android=$("android"),dav=$("dav"),edit=$("edit"),include=$("include"),erase=$("erase"),
          power=$("power"),locked=$("locked"),url=$("folder"),login=$("login"),pass=$("password"),replace=$("replace");
    let state=null,dirty=false,active=false,epoch=0;
    function pending(flag){
      if(dirty!==flag){dirty=flag;bridge.pending?.(flag)}
    }
    function message(text,error=false){
      const first=$("notice").hidden;
      $("notice").textContent=text;$("notice").hidden=!text;
      $("notice").classList.toggle("bad",error);
      if(text&&(error||dirty||!first))$("notice").scrollIntoView({block:"nearest"});
    }
    function clear(){url.value=login.value=pass.value=""}
    function reset(){
      epoch++;state=null;pending(false);active=false;clear();
      $("editPanel").hidden=true;$("read").disabled=false;$("read").textContent="Llegeix la Mica";
      $("status").hidden=true;$("intro").hidden=false;$("fields").disabled=false;message("");
    }
    function changes(){
      const any=android.checked||dav.checked;
      const stored=!!(state.mask&2);
      $("dirty").hidden=!dirty;$("saved").hidden=dirty;
      if(dirty){
        $("destination").textContent=android.checked&&dav.checked?"Android + WebDAV":
          android.checked?"Android":dav.checked?"WebDAV":"Desactiva les còpies";
        $("effect").textContent=!any?"Es mantindran els fitxers de cada lloc.":
          (include.checked?"Gravacions actuals i noves":"Només gravacions noves")+
          (erase.checked?" · Allibera espai en verificar":" · Conserva els originals");
      }
      $("options").hidden=!any;
      $("replaceRow").hidden=!android.checked||!(state.mask&1)||!bridge.android;
      $("androidHelp").hidden=!android.checked&&!android.disabled;
      $("davInfo").hidden=!dav.checked;
      $("editRow").hidden=!dav.checked||!stored;
      $("details").hidden=!dav.checked||stored&&!edit.checked;
      if($("details").hidden)clear();
      $("caution").hidden=!any||!erase.checked;
      $("newPolicy").hidden=!state.mask||!any||include.checked||!state.pending.some(Boolean);
      $("save").textContent=any?"Desa a la Mica":"Desactiva les còpies";
      $("save").disabled=!dirty||(!any&&!state.mask);
    }
    function show(info){
      state=info;clear();pending(false);
      $("intro").hidden=true;$("status").hidden=false;$("editPanel").hidden=false;
      $("read").textContent="Actualitza";
      android.checked=!!(state.mask&1);dav.checked=!!(state.mask&2);
      android.disabled=!bridge.android&&!android.checked;
      replace.checked=edit.checked=include.checked=false;
      erase.checked=!!(state.flags&1);power.checked=!!(state.flags&4);locked.checked=!!(state.flags&8);
      $("androidHelp").textContent=android.disabled?"Per afegir Android, obre Notes → Còpies d’àudio a Mica Pocket.":
        "Pocket rep les notes per Bluetooth. Per continuar amb la pantalla del mòbil apagada, activa el segon pla.";
      $("wifi").textContent=state.wifi?"La Mica usarà el Wi-Fi desat i pausarà el Bluetooth durant la pujada.":
        "Cal desar una xarxa a Ajustos → Wi-Fi. Les gravacions quedaran en espera.";
      $("server").hidden=false;
      $("headline").textContent=state.paused?"Còpies en pausa":!state.mask?"Còpies desactivades":
        state.active?"Copiant R"+String(state.id).padStart(3,"0"):state.issues.includes(11)?"Revisa la memòria de la Mica":
        state.pending.some(Boolean)?"Còpies pendents":"Tot al dia";
      $("counts").replaceChildren();
      for(const [i,name] of ["Android","WebDAV"].entries())if(state.mask&(1<<i)){
        const line=document.createElement("p");
        line.textContent=name+" · "+state.pending[i]+" "+(state.pending[i]===1?"pendent":"pendents")+" · "+states[state.issues[i]];
        $("counts").append(line);
      }
      $("policy").textContent=state.mask?((state.flags&1?"Allibera espai en verificar":"Conserva els originals")+
        (state.flags&4?" · Només amb USB":"")+(state.flags&8?" · També amb bloqueig":"")):"Cap gravació sortirà de la Mica.";
      changes();
    }
    async function run(save){
      if(active)return;
      if(!save&&dirty&&!confirm("Torna a llegir la Mica i descarta els canvis sense desar?"))return;
      const generation=epoch;
      let payload;
      try{
        active=true;$("fields").disabled=true;$("read").disabled=true;
        const mask=+android.checked+2*dav.checked;
        const flags=mask?+erase.checked+2*include.checked+4*power.checked+8*locked.checked:0;
        if(save){
          let key="-";
          if((mask&1)&&(!(state.mask&1)||replace.checked))key=await bridge.android?.();
          if(epoch!==generation)return;
          payload=body(state,mask,flags,key,(state.mask&2)&&!edit.checked?"-":url.value,login.value,pass.value);
          pass.value="";
          message("Comprova les destinacions i confirma-ho al rellotge.");
          await bridge.request("Y",payload);
          if(epoch!==generation)return;
        }else message("Llegint la Mica…");
        const info=await bridge.request("Q");
        if(epoch!==generation)return;
        if(save&&(parseInt(info.rev,16)!==parseInt(state.rev,16)+1||info.mask!==mask||info.flags!==(flags&13)))
          throw Error("No s’ha pogut verificar el canvi. Torna a llegir la Mica.");
        show(info);
        message(save?mask?"Configuració verificada al rellotge.":"Còpies desactivades. Les gravacions es conserven.":"");
      }catch(e){if(epoch===generation)message(e.message||"Revisa la connexió amb la Mica.",true)}
      finally{
        payload?.fill(0);
        if(epoch===generation){active=false;$("fields").disabled=false;$("read").disabled=false}
      }
    }
    $("read").onclick=()=>run(false);
    $("save").onclick=()=>run(true);
    $("discard").onclick=()=>{show(state);message("")};
    $("fields").oninput=()=>{pending(true);message("");changes()};
    reset();
    return {reset,load:()=>run(false),get dirty(){return dirty},get known(){return !!state}};
  }
  return {parse,panel,folder,body};
})();
