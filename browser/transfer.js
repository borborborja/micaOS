// Use the installer’s Web Serial console or the paired Bluetooth service.
// Inspect the exact running image before opening a Studio transaction or
// asking the local service for the separate, watch-scoped TLS credentials.
const usbFilters=[{usbVendorId:0x303a,usbProductId:0x1001}];
// Translate fixed prompts only. Names, file titles and SSIDs are literal
// values, even when they contain dollar signs, braces or a translated word.
function reviewText(template,...values){
  return webText(template).replace(/\{(\d+)\}/g,(_,n)=>values[n]);
}
const privateIP=host=>/^(?:10\.|192\.168\.|172\.(?:1[6-9]|2\d|3[01])\.)/.test(host);
function transferOption(prefix,id,title,info,checked=false,enabled=true){
  const row=node("label","","check"),box=document.createElement("input"),note=node("span","");
  box.id=prefix+"copy-"+id;box.type="checkbox";box.disabled=!enabled;box.checked=enabled&&checked;
  note.append(node("b",title),node("small",info));row.append(box,note);$(prefix+"selections").append(row);
  return box;
}
function localFaces(){
  const faces=[];
  for(let slot=10;slot<14;slot++){
    const raw=record(g,slot);
    if(raw)faces.push({...MicaDesign.info(raw.slice()),slot});
  }
  return faces;
}
function mappedDial(appearance,from,to){
  if(!MicaButtons.customFace(appearance.face))return appearance;
  const source=from.find(f=>f.slot===appearance.face+6);
  const target=source&&to.find(f=>f.id===source.id&&f.crc===source.crc);
  if(!target)throw Error("Instal·la la mateixa esfera als dos rellotges o copia el perfil amb l’esfera inclosa.");
  return {...appearance,face:target.slot-6};
}
const copyPets=[8,14,15],copyPetOps=["P","U","V"];
function copiedPetKey(i){return i?"pet"+(i+1):"pet";}
function transferOptions(prefix=""){
  if(usb)return;
  const usbOption=(...args)=>transferOption(prefix,...args);
  $(prefix+"selections").replaceChildren();
  const home=currentHome(),s=direct?stagedLink:bridgeState.saved;
  const lan=(direct?!!s:bridgeState.running)&&privateIP(s?.host);
  const local=settings(),faces=localFaces(),current=faces.find(f=>f.slot===local.face+6);
  const box=usbOption("settings",webText("Esfera, inici, botó BOOT, alarma i ajustos"),local.name+" · "+(current?.title||webText(MicaButtons.clockNames[local.face]))+
    (local.weather?" · "+webText("Inclou les coordenades del temps"):""),true);
  const networks=MicaWireless.profile(wifi);
  usbOption("wifi",networks.length>1?webText("Xarxes Wi-Fi")+" · "+networks.length:webText("Xarxa Wi-Fi")+(wifi.ssid?" · "+wifi.ssid:""),
    webText(networks.length?"Inclou les claus i posa aquestes xarxes al davant. Es conserven les altres.":"Prepara-les a Ajustos."),false,!!wifi.ssid);
  usbOption("bridge",webText("Enllaç amb el pont"),lan?s.host+":"+s.port+" · "+webText("Certificat i clau exclusiva per al rellotge."):
    webText(direct?"Tria mica-private.json a Veu.":"Inicia el pont a Veu amb la IP privada del Mac."),false,lan);
  for(let i=0;i<8;i++){
    const raw=record(g,i);
    if(!raw)continue;
    const app=parseApp(appBody(raw));
    usbOption("app"+i,app.title+" · v"+app.revision,"Miniapp · "+format(app.size),true);
    if(isTasks(raw)){
      const list=MicaTasks.load(raw);
      if(list.rows.length){
        const opt=usbOption("tasks",webText("Llista de tasques")+" · "+list.rows.length,
          webText("Combina les tasques sense sobreescriure canvis. Les dades d’accés a CalDAV es queden aquí."));
        opt.onchange=()=>{if(opt.checked)$(prefix+"copy-app"+i).checked=true};
        $(prefix+"copy-app"+i).onchange=e=>{if(!e.target.checked)opt.checked=false};
      }
    }
    if(isHome(raw)){
      const opt=usbOption("house",webText("Connexió de Casa")+" · "+home.url,
        reviewText("{0} entitats, permisos, giny i testimoni.",home.tiles.length)+(home.tls?"":" "+webText("El trànsit HTTP serà sense xifrar.")));
      opt.onchange=()=>{if(opt.checked)$(prefix+"copy-app"+i).checked=true};
      $(prefix+"copy-app"+i).onchange=e=>{if(!e.target.checked)opt.checked=false};
    }
  }
  for(const entry of faces){
    const select=usbOption("face"+entry.slot,entry.title+" · v"+entry.revision,
      webText(entry===current?"Esfera activa":"Esfera")+" · "+format(entry.size),true);
    if(entry===current)box.onchange=()=>{if(box.checked)select.checked=true};
  }
  copyPets.forEach((slot,i)=>{
    const pet=record(g,slot);
    if(pet)usbOption(copiedPetKey(i),webText("Mascota")+" · "+mpxInfo(pet).name,
      reviewText("Substitueix la mascota del perfil {0}. Els altres perfils es conserven.",i+1),true);
  });
  usbOption("menu",webText("Menú de micaOS"),webText("Visibilitat de les aplicacions del sistema."),!!record(g,9));
  if(prefix)return;
  const ok=!!navigator.serial&&!!BOARD_HASH;
  $("inspect").disabled=!ok;
  feedback("usbWarning",!navigator.serial?"Per passar el perfil utilitza Chrome o Edge en un ordinador.":
    !BOARD_HASH?"Falta generar la imatge del firmware d’aquesta edició.":"");
}
function freezeProfile(prefix=""){
  const selected=id=>!!$(prefix+"copy-"+id)?.checked;
  const opts={settings:selected("settings")?settings():null,wifi:selected("wifi")?{...wifi}:null,
    link:selected("bridge")?direct?{generation:stagedRevision,host:stagedLink?.host,port:stagedLink?.port}:
      {generation:bridgeState.generation,host:bridgeState.saved?.host,port:+bridgeState.saved?.port}:null,
    apps:[],faces:[],active:null,home:selected("house")?record(g,g.webHome())?.slice():null,
    pets:copyPets.map((slot,i)=>selected(copiedPetKey(i))?record(g,slot)?.slice():null),
    mask:selected("menu")?(record(g,9)?new DataView(record(g,9).slice().buffer).getUint16(0,true):0):null};
  if(opts.link&&(!opts.link.generation||!privateIP(opts.link.host)))throw Error("Inicia el pont amb la IP privada de la xarxa.");
  for(let i=0;i<8;i++){
    if(!selected("app"+i))continue;
    const raw=record(g,i);
    if(!raw)throw Error("La llista d’apps ha canviat. Torna a obrir la llista.");
    opts.apps.push(parseApp(appBody(raw).slice()));
    if(isTasks(raw)&&selected("tasks"))opts.tasks=MicaTasks.load(raw);
  }
  if(selected("tasks")&&!opts.tasks)throw Error("La llista de tasques ha canviat. Torna a revisar el perfil.");
  const faces=localFaces();
  opts.faces=faces.filter(f=>selected("face"+f.slot));
  if(opts.settings&&!opts.settings.pages)delete opts.settings.pages; // Keep existing custom layouts on a first connection.
  opts.pageFaces=faces.filter(f=>opts.settings?.pages?.includes(String(f.slot-6)));
  if(MicaButtons.customFace(opts.settings?.face)){
    opts.active=faces.find(f=>f.slot===opts.settings.face+6);
    if(!opts.active)throw Error("Tria una esfera disponible abans de copiar els ajustos.");
  }
  if(opts.home&&!opts.apps.some(x=>x.id==="casa"))throw Error("Inclou l’app Casa per passar la seva connexió.");
  return opts;
}
function boardError(line){
  if(line.startsWith("MICA ERR locked"))return Error("Desbloqueja la Mica i desactiva el Bluetooth, la veu i el panell Wi-Fi.");
  if(line.startsWith("MICA ERR busy"))return Error("Atura la gravadora i espera que acabi l’actualització.");
  if(line.startsWith("MICA ERR web"))return Error("La Mica no ha acceptat el paquet. Tanca les apps i torna a revisar la placa.");
  return Error("El rellotge ha rebutjat el canvi. Revisa la instal·lació i els ajustos.");
}
async function serialCommand(dev,command,accept,timeout=5000){
  if((dev!==usb&&dev!==serialPeer)||dev.closed)throw cancelled();
  if(dev.exchanging)throw Error("Hi ha una altra operació USB en curs.");
  dev.exchanging=true;
  if(dev===serialPeer)idleCable(dev);
  let timer;
  const expires=new Promise((_,fail)=>timer=setTimeout(()=>fail(Error("La Mica no respon. Comprova el cable i torna a revisar la placa.")),timeout));
  try{
    await Promise.race([dev.writer.write(enc.encode(command+"\n")),expires]);
    for(;;){
      if(dev.closed||(dev!==usb&&dev!==serialPeer))throw cancelled();
      while(dev.buffer.includes("\n")){
        const n=dev.buffer.indexOf("\n"),reply=dev.buffer.slice(0,n).trim();
        dev.buffer=dev.buffer.slice(n+1);
        if(reply.startsWith("MICA ERR"))throw Object.assign(boardError(reply),{board:true});
        if(accept(reply))return reply;
      }
      const {value,done}=await Promise.race([dev.reader.read(),expires]);
      if(done)throw Error("S’ha tancat el port USB.");
      dev.buffer+=dev.decoder.decode(value,{stream:true});
      if(dev.buffer.length>8192)throw Error("Resposta inesperada del port USB.");
    }
  }catch(e){
    // A timed-out read can still consume the next reply. Never reuse that
    // stream, and never retry a write on a replacement port.
    if(dev===serialPeer&&!e.board)disconnectCable(dev,"S’ha interromput la connexió USB. Torna a connectar la Mica.");
    throw e;
  }finally{clearTimeout(timer);dev.exchanging=false}
}
const exact=(d,q,a)=>serialCommand(d,q,line=>line===a);
async function usbStatus(dev){
  const status=await serialCommand(dev,"mica status",s=>/^MICA \S+ (ready|recovery) clock=/.test(s));
  const [,version,mode,...rest]=status.split(" ");
  if(rest.some(s=>!/^[a-z]+=-?\d{1,10}$/.test(s))||new Set(rest.map(s=>s.split("=")[0])).size!==rest.length)
    throw Error("Resposta USB incompleta. Revisa el cable.");
  const info=Object.fromEntries(rest.map(x=>x.split("=")));
  return {version,mode,info};
}
async function boardStatus(dev,verify=true,upgrade=false){
  const {version,mode,info}=await usbStatus(dev);
  const current=version===$("build").textContent;
  const migrating=verify&&upgrade&&version==="0.9.0-rc15";
  if(!(current||migrating)||mode!=="ready"||+info.flash!==33554432||!(+info.ram>=0x780000&&+info.ram<=8388608))
    throw Error("La placa o la versió no coincideixen. Instal·la el firmware d’aquest paquet.");
  if(info.lock!=="0"||!["0","1"].includes(info.radio))throw boardError("MICA ERR locked");
  if(info.ota!=="0"||info.rec!=="1")throw boardError("MICA ERR busy");
  if(info.nvs!=="1")throw Error("La memòria de configuració de la placa té una incidència.");
  if(verify){
    const reply=await serialCommand(dev,"mica image",s=>/^MICA IMAGE [0-9a-f]{64}$/.test(s),12000);
    const matches=current&&reply==="MICA IMAGE "+BOARD_HASH;
    if(!BOARD_HASH||!matches&&!(upgrade&&MicaUpgrade.previous(version,reply.slice(11))))
      throw Error("L’empremta del firmware no coincideix amb aquest paquet. No s’hi ha enviat cap clau.");
    if(!upgrade)await exact(dev,"mica w","MICA WEB 1");
  }
  if(!upgrade)updateCableInfo(dev,version,info);
  return info;
}
async function recoverUSB(setTime){
  safeToReplace(true);
  if(!navigator.serial)throw Error("Obre Mica Web a Chrome o Edge en un ordinador.");
  const dev=beginUSB();
  const advice=$("linkAdviceUSB");
  advice.replaceChildren();
  show("linkAdviceUSB",false);show("timeOnlyUSB",false);
  $("usbNetworks").inert=$("selections").disabled=$("inspect").disabled=true;
  micUI();
  feedback("linkReportUSB","Tria el port de la Mica engegada.");
  try{
    if(!dev.port)await usbSession(dev);
    if(setTime){
      // Recheck hardware, image, lock and recorder on this connection. The
      // virtual profile and any saved credentials never enter this payload.
      await boardStatus(dev);
      await configureBoard(dev,{});
      dev.completed.push("hora");
    }
    const {version,mode,info}=await usbStatus(dev);
    if(!/^\d[\w.-]{0,30}$/.test(version)||info.flash!=="33554432"||!(+info.ram>=0x780000&&+info.ram<=8388608)
      ||["clock","wifi","lock","nvs","ota"].some(k=>!["0","1"].includes(info[k]))||!info.radio||!info.rec)
      throw Error("No s’ha reconegut la Mica. Revisa el port USB.");
    if(setTime&&info.clock!=="1")throw Error("No s’ha pogut verificar l’hora.");
    const bluetooth=info.radio==="4",free=["0","1"].includes(info.radio);
    const why=mode!=="ready"||info.nvs!=="1"?"Revisa el sistema i la memòria del rellotge abans de fer canvis.":
      info.lock==="1"?"Desbloqueja la Mica i torna a revisar-la.":
      info.rec!=="1"||info.ota==="1"?"Espera que acabi la gravació o l’actualització.":
      bluetooth?"El Bluetooth està actiu. Obre Pocket → Rellotge i comprova si hi diu «Connectada». Si cal, toca Connecta per Bluetooth. Pocket sincronitza l’hora en connectar.":
      !free?"Tanca el panell Wi-Fi o l’app que està fent servir la ràdio i torna-hi.":
      !BOARD_HASH||version!==$("build").textContent?"Per enviar l’hora, obre Mica Web de la mateixa versió del rellotge.":"";
    feedback("linkReportUSB",setTime?"Hora sincronitzada i verificada.":"Mica "+version+" · Comprovació sense canvis");
    const line=s=>advice.append(node("p",s,"small"));
    line([info.clock==="1"?"Hora vàlida":"Falta posar l’hora",info.wifi==="1"?"Wi-Fi desada":"Cap Wi-Fi desada",
      bluetooth?"Bluetooth actiu":"Bluetooth inactiu"].join(" · "));
    if(why)line(why);
    else if(!setTime)line("Per posar l’hora d’aquest ordinador, torna a triar la Mica. Es conservaran el fus horari i els altres ajustos.");
    if(free)line("Per tornar a Pocket, obre Bluetooth al rellotge i toca Connecta per Bluetooth al mòbil.");
    if(info.wifi==="0")line("Sense mòbil, cal desar una xarxa de 2,4 GHz. Pots fer-ho a «Gestiona les xarxes Wi-Fi i les còpies per USB».");
    show("linkAdviceUSB",true);show("timeOnlyUSB",!why&&!setTime);
  }catch(e){
    const message=e.name==="NotFoundError"?"No s’ha triat cap placa.":e.name==="NetworkError"?
      "Tanca qualsevol altre programa que utilitzi el port USB i comprova el cable de dades.":e.message;
    feedback("linkReportUSB",(dev.completed.length?"Hora enviada. ":"")+message,true);
  }finally{await closeUSB(dev)}
}
function usbFrames(bytes){
  if(!bytes.length||bytes.length>172)throw Error("Paquet USB incorrecte.");
  const lines=[];
  for(let i=0;i<bytes.length;i+=36){
    const part=bytes.subarray(i,i+36);
    lines.push("mica w"+(i/36)+(i+part.length===bytes.length?"=":"+")+base64(part));
  }
  return lines.join("\n");
}
function usbService(dev){
  return {
    async send(bytes){
      if(dev.stop)throw cancelled();
      await exact(dev,usbFrames(bytes),"MICA WEB OK");
    },
    // Only group @: chunks with the same ticket. As in Pocket, the
    // watch advertises a safe window and must acknowledge every frame.
    async batch(frames){
      if(!frames.length||frames.length>16||frames.some(f=>f.length<15||f[0]!==64||f[1]!==58||
          !frames[0].subarray(2,10).every((n,i)=>f[i+2]===n)))throw Error("Bloc USB incorrecte.");
      if(!dev.window){
        const answer=await serialCommand(dev,"mica wv",s=>/^MICA WEB [14]$/.test(s));
        dev.window=answer==="MICA WEB 4"?4:1;
      }
      for(let i=0;i<frames.length;i+=dev.window){
        if(dev.stop)throw cancelled();
        const lines=frames.slice(i,i+dev.window).map(usbFrames);
        let received=0;
        try{
          await serialCommand(dev,lines.join("\n"),s=>s==="MICA WEB OK"&&++received===lines.length);
        }catch(e){
          if(dev===serialPeer)disconnectCable(dev,"Enviament USB incomplet. Revisa la Mica abans de repetir-lo.");
          throw e;
        }
      }
    },
    async read(){
      if(dev.stop)throw cancelled();
      const line=await serialCommand(dev,"mica w?",s=>s.startsWith("MICA WEB @")||s==="MICA WEB -");
      return line==="MICA WEB -"?[]:[line.substring(9)];
    },
    approval(){show("progress",false)},wait:20
  };
}
function usbStudio(dev){
  const service=usbService(dev);
  if(!dev.persistent)delete service.batch;
  return studioClient(service,(msg,bad,value)=>{
    feedback(dev.networks?"usbWifiFeedback":"usbReport",msg,bad);show("progress",value!=null&&!dev.networks);if(value!=null)$("progress").value=value;
  });
}
async function physical(dev){
  const status=dev.ble?await readDeviceInfo(dev):await boardStatus(dev);
  const catalog=await dev.client.request("?","3");
  if(!catalog.ready||catalog.demo)throw Error("El taller de la placa no està disponible.");
  if(catalog.damage)throw Error("Hi ha contingut malmès a la placa. Revisa’l al Taller abans de continuar.");
  const home=catalog.items.some(x=>x.id==="casa")?await dev.client.request("D"):null;
  return {status,catalog,home};
}
function mergeTasks(device,other){
  const rows=[...device.rows],zero=MicaTasks.zero;
  if(device.source!==zero&&other.source!==zero&&device.source!==other.source)
    throw Error("Les tasques estan vinculades a llistes de CalDAV diferents. No s’han barrejat.");
  for(const t of other.rows){
    const same=rows.find(k=>k.id===t.id);
    if(!same)rows.push(t);
    else if(["title","due","done","priority","base"].some(k=>same[k]!==t[k]))
      throw Error("Hi ha versions diferents d’una tasca. Revisa-les al Taller abans de copiar la llista.");
  }
  if(rows.length>MicaTasks.limit)throw Error("Les dues llistes juntes superen les 24 tasques. No s’ha modificat cap tasca.");
  return {...device,source:device.source===zero?other.source:device.source,rows};
}
function transferPlan(dev,board){
  const {status,catalog,home}=board,p=dev.profile;
  const summary=[webText("Sincronitza l’hora de l’ordinador.")],jobs=[],skipped=[];
  const radio=p.wifi||status.wifi==="1";
  if(!radio&&(p.link||p.home))throw Error("La placa necessita una xarxa Wi-Fi per a Casa o per al pont. Tria-la abans d’enviar.");
  if(p.settings){
    summary.push(reviewText(p.settings.daily?"Aplica els ajustos de {0} amb l’alarma activada.":"Aplica els ajustos de {0} amb l’alarma desactivada.",p.settings.name));
    for(const id of MicaButtons.ids.map(k=>p.settings[k]).filter(Boolean)){
      if(id!=="llanterna"&&id!=="calendari"&&![...p.apps,...catalog.items].some(app=>app.id===id))
        summary.push(reviewText("Faltarà instal·lar {0} per fer servir la seva drecera de BOOT.",id));
    }
  }
  if(p.wifi){
    const networks=MicaWireless.profile(p.wifi);
    if(networks.length>1 && dev.ble && /^0\.9\.0-rc(?:[0-9]|1[01])$/.test(status.version))throw Error("Actualitza la Mica a la RC12 per enviar més d’una xarxa.");
    for(const entry of networks)summary.push(reviewText(entry.secured?"Desa la xarxa {0} amb la contrasenya.":"Desa la xarxa {0} sense contrasenya.",entry.ssid));
    summary.push(reviewText("Preferida · {0}. Activa la Wi-Fi automàtica. Si ja n’hi ha cinc, oblida’n una abans d’afegir-ne una altra.",p.wifi.ssid));
  }
  if(p.link)summary.push(reviewText("Vincula el pont {0}.",p.link.host+":"+p.link.port));
  let free=catalog.free,slots=8-catalog.items.length;
  const add=(op,title,bytes,expected)=>{
    const overhead=op==="A"&&expected.kind==="app"?36:24;
    if(bytes&&free<bytes.length+4096+overhead)throw Error("Falta espai per a "+title+". No s’ha esborrat res.");
    if(bytes)free-=bytes.length+overhead;
    summary.push(title);jobs.push({op,bytes,expected});
  };
  if(p.wifi&&home&&!home.tls&&!p.home)
    summary.push(webText("Casa utilitza HTTP. Si canvies de xarxa, torna a configurar-la perquè quedi vinculada al nou Wi-Fi."));
  for(const entry of p.apps){
    const found=catalog.items.find(x=>x.id===entry.id);
    if(found&&found.revision>=entry.revision){
      if(found.revision===entry.revision&&found.crc!==entry.crc)throw Error("Hi ha una altra edició de "+entry.title+" amb la mateixa versió. Revisa-la al Taller.");
      skipped.push(entry.title);continue;
    }
    if(!found&&--slots<0)throw Error("No hi caben totes les apps. Selecciona’n menys o fes lloc al Taller.");
    add("A",reviewText(found?"Actualitza {0} · v{1}.":"Instal·la {0} · v{1}.",entry.title,entry.revision),entry.bytes,entry);
  }
  if((p.apps.some(x=>["pomodoro","tasques"].includes(x.id)) || /[PT]/.test(p.settings?.pages||"")) &&
      /^0\.9\.0-rc(?:\d|1[0-2])$/.test(status.version))throw Error("Actualitza micaOS a la RC13 per instal·lar Pomodoro o Tasques.");
  if(p.tasks){
    const read=catalog.items.some(x=>x.id==="tasques");
    add("T",reviewText("Combina {0} tasques.",p.tasks.rows.length)+" "+webText(read?"Confirma la lectura i el canvi al canell.":"No s’envien les claus de CalDAV."),null,{...p.tasks,read});
  }
  if(p.home){
    const want=parseHouse(p.home);
    if(matchesHome(home,want)&&want.tls)skipped.push(webText("Configuració de Casa"));
    else add("H",reviewText("Desa Casa · {0} · {1} entitats i testimoni.",want.url,want.tiles.length)+(want.tls?"":" "+webText("El trànsit HTTP serà sense xifrar.")),p.home,want);
  }
  (p.pets||[]).forEach((bytes,i)=>{
    if(!bytes)return;
    if(i>=catalog.pets.length)throw Error("Actualitza la Mica abans d’assignar més d’una mascota.");
    const pet=mpxInfo(bytes),old=catalog.pets[i],target=webText("Perfil")+" "+(i+1)+" · ";
    if(old?.crc===crc(bytes)&&old.size===bytes.length)skipped.push(target+pet.name);
    else add(copyPetOps[i],target+reviewText(old?"Adopta {0} en lloc de {1}.":"Adopta {0}.",pet.name,old?.title),bytes,pet);
  });
  let room=4-catalog.faces.length;
  for(const entry of p.faces){
    const found=catalog.faces.find(x=>x.id===entry.id);
    if(found&&found.revision>=entry.revision){
      if(found.revision===entry.revision&&found.crc!==entry.crc)throw Error("L’esfera "+entry.title+" és diferent. Augmenta la versió o revisa el disseny.");
      skipped.push(entry.title);continue;
    }
    if(!found&&--room<0)throw Error("No hi caben totes les esferes. Tria’n menys o retira’n alguna al Taller.");
    add("F",reviewText(found?"Actualitza l’esfera {0} · v{1}.":"Instal·la l’esfera {0} · v{1}.",entry.title,entry.revision),entry.bytes,entry);
  }
  if(p.settings?.pages){
    for(const [code,id] of [["P","pomodoro"],["T","tasques"]]){
      if(p.settings.pages.includes(code)&&![...p.apps,...catalog.items].some(x=>x.id===id))
        throw Error("Inclou "+(id==="pomodoro"?"Pomodoro":"Tasques")+" per copiar-ne el giny.");
    }
    for(const entry of p.pageFaces){
      if(!p.faces.includes(entry)&&!catalog.faces.some(x=>x.id===entry.id&&x.crc===entry.crc))
        throw Error("Inclou l’esfera "+entry.title+" per copiar la pantalla d’inici.");
    }
    summary.push(webText("Copia l’ordre de les esferes i els ginys.")+" "+webText(p.home?"Casa seguirà la configuració que envies.":"Casa conservarà la configuració de la placa."));
  }
  if(p.active){
    if(!p.faces.includes(p.active)&&!catalog.faces.some(x=>x.id===p.active.id&&x.crc===p.active.crc))
      throw Error("Inclou l’esfera "+p.active.title+" per aplicar els ajustos.");
    summary.push(reviewText("Activa l’esfera {0} a la plaça que ocupa al rellotge.",p.active.title));
  }else if(!p.settings&&jobs.some(job=>job.op==="F"))summary.push(webText("S’activarà l’última esfera instal·lada."));
  if(p.mask!=null&&p.mask!==catalog.mask)add("M",webText("Aplica el menú de les apps del sistema."),null,p.mask);
  if(skipped.length)summary.push(reviewText("Ja a la placa, es conserven · {0}.",skipped.join(", ")));
  const adopts=jobs.some(j=>copyPetOps.includes(j.op)||j.op==="F")||!!p.active||!!p.settings?.pages;
  const extra=dev.ble?(+(!!(p.wifi||p.link||p.settings&&!adopts))+(!!(adopts&&p.settings))):0;
  const approvals=jobs.filter(j=>j.op!=="M").length+extra+Number(jobs.some(j=>j.op==="T"&&j.expected.read));
  summary.push(approvals?reviewText("Confirmacions a l’esfera del rellotge · {0}.",approvals):webText("No hi ha cap canvi pendent de confirmació."));
  return {jobs,summary,remaining:free,identity:JSON.stringify([status.slot,status.wifi,status.ai,catalog.mask,catalog.items,catalog.faces,catalog.custom,home,summary])};
}
function stageTransfer(dev){
  const list=node("ul","");
  for(const line of dev.plan.summary)list.append(node("li",line));
  $("review").replaceChildren(node("b",webText("Waveshare 1.75C · Imatge verificada")),node("p","SHA-256 · "+BOARD_HASH.slice(0,16)+"…","mono"),list);
  show("review",true);show("transfer",true);$("transfer").disabled=false;
  $("transfer").scrollIntoView({block:"nearest"});
}
async function configureBoard(dev,settings){
  if(dev.stop)throw cancelled();
  if(dev.ble){
    if(Object.keys(settings).length){
      const bytes=enc.encode(JSON.stringify(settings));
      try{
        if(bytes.length>4096)throw Error("Els ajustos superen la capacitat del rellotge.");
        await dev.client.request("B","",bytes);
      }finally{bytes.fill(0)}
    }
    await sendClock(dev);
    return;
  }
  const encoded=base64(enc.encode(JSON.stringify({...settings,utc:Math.floor(Date.now()/1000)})));
  if(encoded.length>5464)throw Error("Els ajustos superen la capacitat del rellotge.");
  await exact(dev,"mica begin","MICA READY");
  for(let i=0;i<encoded.length;i+=48){
    if(dev.stop)throw cancelled();
    const part=encoded.slice(i,i+48);
    await exact(dev,"mica +"+part,"MICA CHUNK "+(i+part.length));
  }
  if(dev.stop)throw cancelled();
  await exact(dev,"mica end","MICA SAVED");
}
async function applyBoard(dev){
  const checked=transferPlan(dev,await physical(dev));
  if(checked.identity!==dev.plan.identity)throw Error("La placa ha canviat des de la revisió. Revisa-la de nou.");
  const p=dev.profile;
  const tasks=checked.jobs.find(j=>j.op==="T");
  if(tasks){
    const list=tasks.expected.read?await dev.client.request("J"):{version:"00000000",source:MicaTasks.zero,rows:[]};
    tasks.bytes=MicaTasks.encode(mergeTasks(list,tasks.expected));
    if(tasks.bytes.length+4096+36>checked.remaining)throw Error("Falta espai per a la llista de tasques.");
    if(dev.stop)throw cancelled();
  }
  const initial=p.wifi?.known?.length?{networks:MicaWireless.toHex({enabled:true,rows:MicaWireless.profile(p.wifi)},true)}:{...p.wifi};
  if(p.link){
    if(direct&&(!stagedLink||stagedRevision!==p.link.generation))throw Error("Torna a revisar el fitxer del pont.");
    const link=direct?stagedLink:await api("/link",{},{generation:p.link.generation});
    if(link.host!==p.link.host||link.port!==p.link.port||!link.token||!link.ca)
      throw Error("El pont ha canviat. Torna a revisar la placa.");
    initial.bridge=link;
  }
  const adopts=checked.jobs.some(j=>copyPetOps.includes(j.op)||j.op==="F")||!!p.active||!!p.settings?.pages;
  if(!adopts&&p.settings)Object.assign(initial,p.settings);
  feedback(dev.ble?"bleReport":"usbReport","Enviant l’hora i els ajustos seleccionats…");
  await configureBoard(dev,initial);dev.completed.push("hora i ajustos inicials");
  for(const job of checked.jobs){
    if(dev.stop)throw cancelled();
    const {op,bytes,expected}=job;
    const reply=await dev.client.request(op,op==="M"?hex(expected,3):"",bytes);
    if(op==="T"){
      if(MicaTasks.body(reply)!==text.decode(bytes.subarray(8)))throw Error("La llista de tasques no coincideix amb l’enviada.");
      dev.completed.push("tasques");continue;
    }
    if(op==="H"){
      if(!matchesHome(await dev.client.request("D"),expected))throw Error("Casa no coincideix amb el perfil.");
      dev.completed.push("Casa");continue;
    }
    const now=await dev.client.request("?","3"),profile=copyPetOps.indexOf(op),pet=now.pets[profile];
    if(op==="M"&&now.mask!==expected || profile>=0&&(pet?.crc!==crc(bytes)||pet.size!==bytes.length) ||
       op==="F"&&!now.faces.some(x=>x.active&&x.id===expected.id&&x.revision===expected.revision&&x.crc===expected.crc) ||
       op==="A"&&!now.items.some(x=>x.id===expected.id&&x.revision===expected.revision&&x.crc===expected.crc))
      throw Error("La lectura posterior no coincideix amb el canvi.");
    dev.completed.push(op==="M"?"menú":profile>=0?expected.name:expected.title);
  }
  // Slot order is private to each board. Resolve by ID after all installs
  // (a pet and each newly installed face can change the active appearance).
  let applied=p.settings;
  if(p.active||p.settings?.pages){
    const device=await dev.client.request("?");
    function dialFor(entry){
      const target=entry&&device.faces.find(f=>f.id===entry.id &&
        (f.crc===entry.crc || (p.faces.includes(entry)&&f.revision>entry.revision)));
      if(!target)throw Error("No s’ha pogut localitzar l’esfera al rellotge.");
      return target.slot-6;
    }
    applied={...p.settings};
    if(p.active)applied.face=dialFor(p.active);
    if(applied.pages){
      let order=applied.pages.replace(/[4-7]/g,d=>String(dialFor(p.pageFaces.find(f=>f.slot===+d+6))));
      const pin=device.items.some(app=>app.id==="casa")&&(await dev.client.request("D"))?.pin;
      if(!pin)order=order.replace("H","");
      else if(!order.includes("H"))order=order[0]+"H"+order.slice(1);
      applied.pages=order;
    }
  }
  if(adopts&&applied){await configureBoard(dev,applied);dev.completed.push("aparença")}
  const final=await physical(dev);
  if(dev.ble&&applied)await verifyAppearance(dev,applied);
  if(applied){
    const keys=await dev.client.request("K",applied.pages?"3":"");
    if(Object.keys(keys).some(k=>keys[k]!==applied[k]))throw Error("L’inici, les dreceres o l’esfera no coincideixen amb els ajustos enviats.");
    if(applied.pages)dev.completed.push("pantalla d’inici");
    dev.completed.push("botó BOOT");
  }
  if(final.status.clock!=="1"||(p.wifi&&final.status.wifi!=="1")||(p.link&&final.status.ai!=="1")||
     (p.home&&!matchesHome(final.home,parseHouse(p.home)))||
     transferPlan(dev,final).jobs.some(job=>job.op!=="H"&&job.op!=="T"))
    throw Error("No s’ha pogut verificar l’estat final. Torna a revisar la placa.");
}
async function releaseUSB(dev){
  if(dev.closed)return;
  dev.closed=true;clearTimeout(dev.expires);clearTimeout(dev.idle);dev.client?.cancel();
  if(dev.dropped)dev.port?.removeEventListener?.("disconnect",dev.dropped);
  if(dev.writer&&dev.abortable&&dev.stop){
    try{await Promise.race([dev.writer.write(enc.encode("mica w!\n")),delay(350)])}catch{}
  }
  try{await dev.reader?.cancel()}catch{}
  try{dev.reader?.releaseLock()}catch{}
  try{dev.writer?.releaseLock()}catch{}
  if(dev.opened)try{await dev.port.close()}catch{}
}
function beginUSB(profile={}){
  const dev=serialPeer||{decoder:new TextDecoder(),buffer:""};
  clearTimeout(dev.idle);
  usb=Object.assign(dev,{profile,completed:[],working:true,stop:false});
  return dev;
}
async function closeUSB(dev=usb){
  if(!dev||usb!==dev)return;
  clearTimeout(dev.expires);
  if(dev.networks){wifiUSB.reset();copiesUSB.reset();show("leaveWifiUSB",false)}
  if(dev!==serialPeer||dev.stop){
    if(dev===serialPeer)await disconnectCable(dev);
    else await releaseUSB(dev);
  }
  if(usb===dev)finishUSB(dev);
}
function finishUSB(dev){
  dev.profile?.home?.fill(0);dev.profile=null;
  dev.plan=null;dev.working=false;dev.completed=[];
  if(dev===serialPeer)idleCable(dev);
  usb=null;$("usbNetworks").inert=false;$("selections").disabled=false;$("inspect").disabled=!navigator.serial||!BOARD_HASH;
  show("progress",false);show("review",false);show("cancelUSB",false);show("transfer",false);show("inspect",true);
  $("cancelUSB").textContent=webText("Desconnecta");$("review").replaceChildren();
  micUI();refreshManager();
}
function transferFailure(dev,e){
  const message=e.name==="NotFoundError"?"No s’ha triat cap placa.":e.name==="AbortError"?"Enviament aturat.":
    e.name==="NetworkError"?"No es pot obrir el port. Tanca l’instal·lador i comprova el cable.":e.message;
  feedback(dev.networks?"usbWifiFeedback":"usbReport",message+(dev.completed.length?" Canvis confirmats · "+dev.completed.join(", ")+". Revisa la placa abans de continuar.":""),true);
}
async function usbSession(dev){
  dev.port=await navigator.serial.requestPort({filters:usbFilters});
  if(dev.closed||dev.stop||usb!==dev)throw cancelled();
  await dev.port.open({baudRate:115200,bufferSize:16384});
  if(dev.closed||dev.stop||usb!==dev){await dev.port.close();throw cancelled()}
  dev.opened=true;
  await dev.port.setSignals({dataTerminalReady:true,requestToSend:false});
  dev.reader=dev.port.readable.getReader();dev.writer=dev.port.writable.getWriter();
  dev.client=usbStudio(dev);
  await delay(260);
  if(dev.stop||dev.closed)throw cancelled();
}
const usbSettings={
  async request(op,bytes){
    let dev=usb;
    if(dev && (!dev.networks||dev.working||dev.closed))throw Error("Acaba la connexió USB en curs.");
    if(!dev){
      if(op!=="N"&&op!=="Q")throw Error("Torna a llegir la configuració de la Mica.");
      safeToReplace();
      if(!BOARD_HASH||!navigator.serial)throw Error("Utilitza la versió completa de Mica Web a Chrome o Edge.");
      dev=usb={networks:true,profile:{},decoder:new TextDecoder(),buffer:"",completed:[],working:true};
      micUI();$("selections").disabled=$("inspect").disabled=true;
    }
    clearTimeout(dev.expires);dev.working=true;
    feedback("usbWifiFeedback","Comprovant la placa…");
    try{
      if(!dev.port)await usbSession(dev);
      await boardStatus(dev);
      dev.abortable=true;show("leaveWifiUSB",true);
      const result=await dev.client.request(op,op==="N"?"2":"",bytes);
      feedback("usbWifiFeedback","");
      return result;
    }catch(e){
      if(dev===usb&&!dev.closed){
        transferFailure(dev,e);
        await closeUSB();
      }
      throw e;
    }finally{
      dev.working=false;
      if(dev===usb&&!dev.closed)dev.expires=setTimeout(()=>{
        if(usb!==dev||dev.working)return;
        closeUSB();feedback("usbWifiFeedback","S’ha tancat l’USB per inactivitat.");
      },300000);
    }
  }
};
const wifiUSB=MicaWireless.remote($("usbWifiBody"),usbSettings);
const copiesUSB=MicaCopies.panel($("usbBackup"),usbSettings);
$("leaveWifiUSB").onclick=()=>{
  if(usb?.networks){
    if(!usb.working&&(wifiUSB.dirty||copiesUSB.dirty)&&!confirm("Tanca l’USB i descarta els canvis de configuració que encara no has desat?")){
      $("usbNetworks").open=true;return;
    }
    usb.stop=true;usb.client?.cancel();
    if(!usb.working)closeUSB();
    feedback("usbWifiFeedback","S’ha demanat desconnectar.");
  }
};
$("usbNetworks").ontoggle=()=>{
  if(!$("usbNetworks").open && usb?.networks)$("leaveWifiUSB").click();
};
async function inspect(){
  if(radio)throw Error("Desconnecta primer el rellotge a Bluetooth.");
  safeToReplace(true);
  if(!BOARD_HASH||!navigator.serial)throw Error("Obre la versió completa a Chrome o Edge.");
  requireApplied();
  const dev=beginUSB(freezeProfile());
  micUI();refreshManager();$("selections").disabled=true;
  feedback("cableReport");
  try{
    $("usbNetworks").inert=true;
    if(!dev.port){
      feedback("usbReport","Selecciona la placa amb micaOS en marxa.");
      await usbSession(dev);
    }
    feedback("usbReport","Verificant micaOS i les apps de la placa…");
    const board=await physical(dev);
    dev.abortable=true;dev.plan=transferPlan(dev,board);
    $("cancelUSB").textContent=webText(dev===serialPeer?"Cancel·la la revisió":"Desconnecta");
    dev.working=false;show("inspect",false);show("cancelUSB",true);feedback("usbReport","Revisa els canvis. Encara no s’ha escrit cap dada.");
    stageTransfer(dev);
    dev.expires=setTimeout(()=>{
      if(usb===dev&&!dev.working){
        closeUSB(dev);
        feedback("usbReport",dev===serialPeer?"La revisió ha caducat. Torna a revisar els canvis.":"La revisió ha caducat. Torna a connectar la placa.");
      }
    },120000);
  }catch(e){transferFailure(dev,e);await closeUSB(dev)}
}
function setupTransfer(){
  operation("checkLinkUSB","linkReportUSB",()=>recoverUSB(false));
  operation("timeOnlyUSB","linkReportUSB",()=>recoverUSB(true));
  operation("inspect","usbReport",inspect);
  $("transfer").onclick=async()=>{
    const dev=usb;
    if(!dev?.plan||dev.working)return;
    clearTimeout(dev.expires);dev.working=true;
    $("transfer").disabled=true;$("cancelUSB").textContent=webText("Atura l’enviament");
    feedback("usbReport","Comprovant que la placa coincideix amb la revisió…");
    try{
      await applyBoard(dev);
      feedback("usbReport","Configuració rebuda. S’han verificat la imatge, l’estat del rellotge i els canvis del Taller. Comprova les connexions a l’esfera.");
    }catch(e){transferFailure(dev,e)}
    finally{await closeUSB(dev)}
  };
  $("cancelUSB").onclick=()=>{
    if(!usb)return;
    if(usb===serialPeer&&!usb.working){
      closeUSB(usb);
      feedback("usbReport","Revisió cancel·lada. La Mica continua connectada per USB.");
      return;
    }
    usb.stop=true;usb.client?.cancel();
    if(!usb.working){closeUSB();feedback("usbReport","Placa desconnectada sense canvis.")}
  };
}
