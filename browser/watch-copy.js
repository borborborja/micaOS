// Public, non-secret subset of Pocket backup v1. A web profile can contain
// secrets. Export settings by allow-list, never by serialising the profile.
const MicaSettingsCopy=(()=>{
  const codec=new TextEncoder(),decoder=new TextDecoder("utf-8",{fatal:true});
  const labels={name:"Nom",lang:"Idioma",zone:"Fus horari",brightness:"Brillantor",idle:"Temps fins al repòs",
    dark:"Temps fins a apagar la pantalla",aod:"Pantalla ambient",raise:"Aixeca per activar",cover:"Tapa per apagar",
    economy:"Estalvi de bateria",volume:"Volum",dnd:"No molestis",order:"Prioritat de connexió",
    daily:"Alarma diària",alarm:"Hora de l’alarma",alarmSound:"So de l’alarma",speech:"Resposta de l’assistent",
    face:"Esfera activa",color:"Color",pixel:"Personatge",pages:"Ordre de l’inici",swipes:"Gestos de l’esfera",
    shortcut:"Dos clics",triple:"Tres clics",hold:"Pulsació llarga",lightTone:"To de llanterna",lightLevel:"Intensitat",
    weather:"Previsió del temps",city:"Municipi",lat:"Latitud",lon:"Longitud"};
  const limits={lang:3,zone:7,brightness:8,idle:4,dark:4,volume:100,order:2,alarm:1439,alarmSound:3,speech:3,
    face:9,color:4,pixel:1,swipes:2,shortcut:16,triple:16,hold:16,lightTone:2,lightLevel:3,lat:900000,lon:1800000};
  const titles={lang:["English","Castellano","Català","Italiano"],color:["Menta","Préssec","Cel","Corall","Lavanda"],
    order:["Quan calgui","Bluetooth → Wi-Fi","Wi-Fi → Bluetooth"],pixel:["Halo","Píxel o mascota"],
    zone:["Madrid","UTC","Londres","Nova York","Los Angeles","Tòquio","Sydney","Chicago"],
    idle:["10 s","15 s","30 s","1 min","2 min"],dark:["Mai","1 min","5 min","15 min","1 h"],
    swipes:["Dreceres i Apps","Dreceres i Notificacions","Notificacions i Apps"],
    alarmSound:["Campana","Albada","Pols","Només pantalla"],lightTone:["Blanca","Càlida","Vermella"],
    speech:["Veu · conversa","Text · conversa","Veu · prem","Text · prem"]};
  const refs={shortcut:"doubleApp",triple:"tripleApp",hold:"holdApp"};
  const object=o=>!!o&&typeof o==="object"&&!Array.isArray(o);
  function fields(snapshot){
    if(!object(snapshot))throw Error("La còpia no té ajustos del rellotge.");
    const out={};
    for(const k of Object.keys(labels)){
      if(!Object.hasOwn(snapshot,k))continue;
      let v=snapshot[k];
      const fail=()=>{throw Error("Valor no vàlid per a «"+labels[k]+"».")};
      if(k==="name"||k==="city"||k==="pages"){
        if(typeof v!=="string"||/[\0-\x1f\x7f]/.test(v)||codec.encode(v).length>({name:24,city:32,pages:20})[k]||
            k==="name"&&!v.trim()||k==="pages"&&v&&(!/^[0-9DWALRBVHPT]*[0-9][0-9DWALRBVHPT]*$/.test(v)||new Set(v).size!==v.length))fail();
      }else{
        const max=limits[k]||1,min=k==="lightLevel"?1:k==="lat"||k==="lon"?-max:0;
        if(!Number.isInteger(v)||v<min||v>max)fail();
      }
      out[k]=v;
      if(refs[k]){
        const target=snapshot[refs[k]]??"";
        if(typeof target!=="string"||(v===16?!/^[a-z][a-z0-9_]{0,11}$/.test(target):target!==""))fail();
        out[refs[k]]=target;
      }
    }
    if(!Object.keys(out).length)throw Error("No s’hi han trobat ajustos compatibles del rellotge.");
    return out;
  }
  function value(k,current){
    const v=current[k];
    if(k==="alarm")return String(Math.floor(v/60)).padStart(2,"0")+":"+String(v%60).padStart(2,"0");
    if(k==="volume")return v+" %";
    if(k==="lat"||k==="lon")return String(v/10000);
    if(k==="brightness")return (v+1)+" / 9";
    if(k==="face")return MicaButtons.clockNames[v]||"Esfera "+(v+1);
    if(refs[k])return current[refs[k]]||["Assistent","Gravadora","Avui","Rellotges","Ordre de veu","Temps","Música","Òrbita","Bluetooth","Panell web","Ajustos","Menú","Esfera","No molestis","Estalvi","Cap"][v];
    return titles[k]?.[v]??(typeof v==="string"?v||"Per defecte":limits[k]?String(v):v?"Sí":"No");
  }
  function serialize(state){
    return JSON.stringify({format:"mica-backup",version:1,created:Date.now(),watch:fields(state),pocket:{},files:[]},null,2);
  }
  function parse(bytes,archive=false){
    let data;
    try{data=JSON.parse(decoder.decode(bytes))}catch{throw Error("Tria una còpia JSON de Pocket o de Mica Web.")}
    if(!object(data)||Object.keys(data).length!==6||data.format!=="mica-backup"||data.version!==1||!Number.isSafeInteger(data.created)||data.created<0||
       data.created>32503680000000||!object(data.pocket)||!object(data.watch)||!Array.isArray(data.files)||!archive&&data.files.length)
      throw Error("El fitxer no és una còpia de configuració de Pocket.");
    return data;
  }
  async function read(file){
    if(!file?.size||file.size>4194304)throw Error("Tria una còpia de configuració JSON de fins a 4 MiB.");
    return fields(parse(await file.arrayBuffer()).watch);
  }
  function download(blob,name){
    const a=document.createElement("a"),uri=URL.createObjectURL(blob);
    a.download=name;a.href=uri;a.click();setTimeout(()=>URL.revokeObjectURL(uri),30000);
  }
  function panel(host,options){
    const {el}=MicaDesk;
    const tr=options.translate||(s=>s);
    const button=(caption,...args)=>MicaDesk.button(tr(caption),...args);
    let generation=0,last=null,writing=false;
    const card=el("div","pk-card"),choices=el("div","pk-card"),message=el("p","pk-hint");
    const report=(s,bad=false)=>{message.textContent=tr(s);message.classList.toggle("danger",bad);message.hidden=!s};
    message.setAttribute("role","status");message.hidden=true;choices.hidden=true;choices.id="copyReview";
    const upload=el("input");upload.type="file";upload.accept=".json,application/json"+(options.archive?",.zip,application/zip":"");upload.hidden=true;upload.id="copyFile";
    const status=el("p","",tr(options.description));
    const deliver=(blob,filename)=>{
      last=new File([blob],filename,{type:blob.type});
      (options.download||download)(last,filename);
      report("Còpia preparada. Desa-la en un lloc de confiança.");
      share.hidden=!canShare();
    };
    const save=button("Desa els ajustos en JSON",()=>{
      try{deliver(new Blob([serialize(options.state())],{type:"application/json"}),"Mica-ajustos.json")}
      catch(e){report(e.message,true)}
    });
    save.id="copyJSON";
    const canShare=()=>{try{return !!last&&navigator.canShare?.({files:[last]})}catch{return false}};
    const share=button("Comparteix la còpia",async()=>{
      if(!canShare())return;
      try{await navigator.share({files:[last]})}
      catch(e){if(e.name!=="AbortError")report("No s’ha pogut compartir. Desa el fitxer per enviar-lo.",true)}
    },"pk-secondary");
    share.hidden=true;
    const choose=button("Tria un fitxer per restaurar",()=>upload.click(),"pk-secondary");
    choose.id="copyRestore";
    card.append(el("h3","",options.title||"Configuració portable"),status,save);
    if(options.entries||options.collect){
      const zip=button(options.collect?"Desa els ajustos i els fitxers en ZIP":tr("Desa el ZIP")+" · "+options.entries.size+" "+tr("fitxers"),async()=>{
        const mine=generation;
        try{
          card.inert=true;report("Preparant la còpia amb fitxers…");
          const files=options.collect?await options.collect():options.entries;
          if(mine!==generation)return;
          const blob=await options.archive.write(options.state(),files);
          if(mine===generation)deliver(blob,"Mica-copia.zip");
        }catch(e){if(mine===generation)report(e.message,true)}
        finally{card.inert=false}
      });
      zip.id="copyZIP";card.append(zip);
    }
    card.append(share,choose,upload,el("p","pk-hint",tr("El JSON inclou els ajustos i, si n’hi ha, el lloc de la previsió. Les claus, el bloqueig i les dades del mòbil queden fora.")));
    if(options.archive)card.append(el("p","pk-hint",tr("Admet JSON i ZIP de Mica Web i Pocket. Per a còpies xifrades o dades del telèfon, fes servir Pocket.")));
    const reset=()=>{++generation;last=null;share.hidden=true;choices.hidden=true;choices.replaceChildren();upload.value="";report("")};
    upload.onchange=async()=>{
      const file=upload.files[0];if(!file||writing)return;
      reset();const mine=generation;
      try{
        report("Comprovant la còpia…");
        const prefix=await file.slice(0,8).text();
        if(prefix==="MICA-BK1")throw Error("Aquesta còpia està xifrada. Obre-la des de Pocket.");
        const packed=prefix.startsWith("PK");
        if(packed&&!options.archive)throw Error("Per restaurar un ZIP, llegeix la Mica per USB o Bluetooth des de Mica Web o Pocket.");
        const {state:data,entries,titles}=packed?await options.archive.read(file):{state:await read(file)};
        if(mine!==generation)return;
        report("");
        const actual=fields(options.state());
        const list=el("div","pk-checks");
        const rows=[];
        const apply=button(options.action,async()=>{
          const selected={},files=new Map();
          for(const [k,c] of rows)if(c.checked){
            if(entries?.has(k))files.set(k,entries.get(k));
            else{selected[k]=data[k];if(refs[k])selected[refs[k]]=data[refs[k]]}
          }
          if(!Object.keys(selected).length&&!files.size||mine!==generation||writing)return;
          if(!confirm(tr(options.confirm)+(files.size?"\n"+tr("Fitxers seleccionats")+" · "+files.size+". "+tr("Cada fitxer es desa per separat."):"")))return;
          writing=true;choices.inert=card.inert=true;
          try{
            await options.restore(selected,files);
            if(mine===generation){
              reset();report(options.success);
              if(files.size&&!options.collect)card.querySelector("#copyZIP")?.remove();
            }
          }catch(e){if(mine===generation)report(e.message,true)}
          finally{writing=false;choices.inert=card.inert=false}
        });
        apply.id="copyApply";
        const update=()=>{apply.disabled=!rows.some(([,c])=>c.checked)};
        for(const [k,label] of Object.entries(labels)){
          if(!Object.hasOwn(data,k)||!Object.hasOwn(actual,k))continue;
          const item=el("label","pk-check"),c=el("input"),words=el("span");
          c.type="checkbox";c.value=k;c.onchange=update;
          const now=value(k,actual),next=value(k,data);
          words.append(el("b","",tr(label)),el("small","",now===next?next:now+" → "+next));
          item.append(c,words);list.append(item);rows.push([k,c]);
        }
        if(entries?.size){
          list.append(el("h3","",tr("Fitxers del rellotge")));
          for(const [name,bytes] of entries){
            const item=el("label","pk-check"),c=el("input"),words=el("span");
            c.type="checkbox";c.value=name;c.onchange=update;
            words.append(el("b","",titles.get(name)),el("small","",name+" · "+Math.ceil(bytes.length/1024)+" KiB"));
            item.append(c,words);list.append(item);rows.push([name,c]);
          }
        }
        if(!rows.length)throw Error("Aquesta Mica no admet els ajustos del fitxer.");
        const all=button("Selecciona-ho tot",()=>{
          const enabled=rows.some(([,c])=>!c.checked);
          for(const [,c] of rows)c.checked=enabled;
          all.textContent=tr(enabled?"Desmarca-ho tot":"Selecciona-ho tot");update();
        },"pk-secondary");
        update();choices.append(el("h3","",tr("Què vols restaurar?")),el("p","",file.name),all,list,apply,button("Cancel·la",reset,"pk-secondary"));
        choices.hidden=false;choices.scrollIntoView({block:"start"});
      }catch(e){if(mine===generation)report(e.message,true)}
    };
    host.append(card,message,choices);
    return {reset};
  }
  return {fields,read,parse,serialize,panel,download,labels,limits,titles,refs,value};
})();
