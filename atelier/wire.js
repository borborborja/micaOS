// A transaction is bound to the current connection and a fresh nonce.
// All commands use the same responses on BLE and the local Wi-Fi panel.
const reasons={
  repofull:"Ja tens quatre repositoris externs a la Mica. Treu-ne un al rellotge.",
  repoexists:"Aquest repositori ja és a la Mica.",
  physical:"Les còpies automàtiques requereixen una Mica física amb la RC13.",
  phone:"Activa la destinació Android a Mica Pocket des del mòbil de destí.",
  netfull:"Ja tens cinc xarxes. Oblida’n una abans d’afegir-ne una altra.",
  profile:"S’ha interromput el desament del perfil. Revisa els ajustos i les connexions abans de repetir-lo.",
  wifi:"Configura primer el Wi-Fi de casa des de Mica Web o al panell del rellotge.",
  origin:"La xarxa o el servidor han canviat. Torna a introduir la clau i el certificat si cal.",
  storage:"No s’ha pogut desar. Comprova l’espai de la gravadora.",
  busy:"La Mica està ocupada. Espera que acabi la còpia, la gravació o la conversa i torna-ho a provar.",
  space:"Falta espai. Fes una còpia de les notes abans d’esborrar-ne cap.",
  crc:"El contingut ha arribat incomplet. Torna a enviar el fitxer.",
  format:"La Mica no reconeix aquest fitxer. Comprova el format i els textos.",
  version:"Ja tens aquesta versió o una de posterior.",
  same:"Aquesta mascota ja és al rellotge.",
  faces:"Ja tens quatre esferes. Retira’n una per fer lloc.",
  slots:"Tens vuit apps. Desinstal·la’n una per fer lloc.",
  ram:"Falta memòria temporal. Tanca les funcions que estiguis utilitzant.",
  active:"Primer surt d’aquesta app al rellotge.",
  declined:"Has cancel·lat el canvi al rellotge.",
  stale:"El contingut de la Mica ha canviat. Actualitza la llista.",
  timeout:"S’ha acabat el temps. Torna a provar-ho amb el rellotge desbloquejat."
};
// P remains the original companion. U and V are the two additional
// profiles. The numeric slots are never inferred from row order.
const petSlots=[8,14,15],petOps=["P","U","V"];
const watchPet=(profile=petProfile)=>device?.pets?.[profile]??null;
function inventory(lines) {
  const err=()=>new Error("No s’ha pogut verificar la llista d’apps. Torna a actualitzar-la.");
  const parts=lines.shift()?.split("|")||[];
  const slotsCount=parts.length===12&&parts[11]==="3"?3:1;
  if(parts.length!==(slotsCount===3?12:11) || parts.shift()!=="H" || parts.some(x=>!/^\d{1,9}$/.test(x)))throw err();
  const [mask,free,heap,minimum,psram,count,pet,demo,available,damage]=parts.map(Number);
  const items=[],faces=[],slots=new Set(),pets=Array(slotsCount).fill(null);
  if(mask>1023 || (mask&~415) || count>8 || pet>slotsCount || damage>(slotsCount===3?65535:16383) || available>1 || demo>1)throw err();
  for(const line of lines) {
    const f=line.split("|"),face=f[0]==="F",list=face?faces:items;
    const graphic=face||f.length===9;
    if((face ? f.length===9 && /^1[0-3]$/.test(f[1]) && /^[01]$/.test(f[8]) :
       f[0]==="A" && (f.length===8 || (f.length===9 && f[8]==="2")) && /^[0-7]$/.test(f[1])) &&
       /^[a-z][a-z0-9_]{0,11}$/.test(f[2]) && !(graphic&&["casa","pomodoro","tasques"].includes(f[2])) &&
       /^\d{1,5}$/.test(f[3]) && +f[3]>0 && +f[3]<=65535 && /^\d{1,5}$/.test(f[4]) && +f[4]>0 &&
       +f[4]<=(graphic?MicaDesign.maxBytes:["casa","tasques"].includes(f[2])?4096:2048) &&
       /^[a-f0-9]{8}$/.test(f[5]) && label(f[6],22) && /^[0-4]$/.test(f[7]) &&
       !list.some(a=>a.id===f[2]) && !slots.has(f[1]) && !(damage & (1<<Number(f[1])))) {
      slots.add(f[1]);
      list.push({slot:+f[1],id:f[2],revision:+f[3],size:+f[4],crc:f[5],title:f[6],tint:+f[7],graphic,active:face&&f[8]==="1"});
    } else if(f[0]==="P" && (slotsCount===3?f.length===6&&/^(8|14|15)$/.test(f[5]):f.length===5) && /^(57|73)$/.test(f[3]) &&
              /^[1-9]\d{0,5}$/.test(f[1]) && petSize(+f[1],+f[3]) && /^[a-f0-9]{8}$/.test(f[2]) && label(f[4],24)){
      const slot=slotsCount===3?+f[5]:8,index=petSlots.indexOf(slot);
      if(index<0||pets[index]||damage&(1<<slot))throw err();
      pets[index]={slot,size:+f[1],crc:f[2],frames:+f[3],title:f[4]};
    }else throw err();
  }
  if(items.length!==count || pets.filter(Boolean).length!==pet || faces.filter(f=>f.active).length>1)throw err();
  return {mask,free,heap,minimum,psram,items,faces,pets,custom:pets[0],demo:!!demo,ready:!!available,damage};
}
// K4 never transfers the private Casa profile. The content digest binds
// each downloaded dial to its current slot, including unused ones.
function readArrangement(lines){
  const f=lines[0]?.split("|")||[],[kind,version,face,pages,pin,ids,stamp]=f;
  const fail=()=>Error("La Mica no ha confirmat l’ordre de l’inici. Torna a actualitzar.");
  if(lines.length!==1 || f.length!==7 || kind!=="K" || version!=="4" ||
     !/^\d$/.test(face) || !MicaButtons.validPages(pages) || !/^[012]$/.test(pin) ||
     !/^(?:-|[a-f0-9]{8})(?:,(?:-|[a-f0-9]{8})){3}$/.test(ids) ||
     crc(enc.encode(f.slice(0,-1).join("|")))!==stamp)throw fail();
  let factory="0"+(pin==="2"?"H":"")+"123";
  ids.split(",").forEach((id,i)=>{if(id!=="-")factory+=String(4+i)});
  const order=pages||factory;
  if(!order.includes(face) || order.includes("H")!==(pin==="2") ||
     [...order].some(c=>/[4567]/.test(c)&&!factory.includes(c)))throw fail();
  return {face,pages,order,pin,ids,stamp};
}
function readKeys(lines,variant){
  if(variant==="4")return readArrangement(lines);
  const f=lines[0]?.split("|")||[],layout=variant==="3",gestures=layout||variant==="2";
  if(lines.length!==1 || f.length!==(layout?11:gestures?10:9) || f[0]!=="K" || f[1]!== (layout?"3":gestures?"2":"1") ||
     ![2,4,6].every(i=>/^(?:[0-9]|1[0-6])$/.test(f[i])) || !/^[0-9]$/.test(f[8]) || (layout&&!MicaButtons.validPages(f[10])) ||
     (gestures&&!/^[0-2]$/.test(f[9])))
    throw Error("El rellotge no ha confirmat les dreceres.");
  const prefs=MicaButtons.checked({shortcut:+f[2],doubleApp:f[3],triple:+f[4],tripleApp:f[5],hold:+f[6],holdApp:f[7],face:+f[8]});
  if(gestures)prefs.swipes=+f[9];
  if(layout)prefs.pages=f[10];
  return prefs;
}
// Never send a new command shape to a paired RC7. The web client has
// already verified the firmware. Pocket queries its version once per link.
let pairedVersion;
async function physicalPreferences(){
  if(!pairedVersion){
    pairedVersion=service.firmware;
    if(!pairedVersion){
      const info=await requestStudio("I"),fields=info[0]?.split("|")||[];
      if(info.length!==1 || fields.length!==8 || fields[0]!=="I" || fields[1]!=="1" ||
         !/^[a-z0-9.-]{1,23}$/.test(fields[2]))throw Error("La Mica no ha confirmat la versió.");
      pairedVersion=fields[2];
    }
  }
  const release=/^0\.9\.0-rc(\d+)$/.exec(pairedVersion);
  if(release && +release[1]<7)return null;
  const extended=(release && +release[1]>=8)||pairedVersion==="0.9.0"||/^[1-9]\d?\.\d{1,2}\.\d{1,2}(?:-rc\d+)?$/.test(pairedVersion);
  return requestStudio("K",extended?"2":"");
}
async function requestStudio(op,detail="",bytes=null) {
  const id=hex(crypto.getRandomValues(new Uint32Array(1))[0]||1);
  const ticket={op,id,cancel:false,inbox:[]};
  current=ticket;
  const verify=()=>{
    if(removed || !online || ticket.cancel || ticket!==current)throw Error("Operació cancel·lada.");
  };
  const sender=async data=>{verify();await service.send(data);verify()};
  try {
    if(bytes) {
      const digest=crc(bytes);
      const digits=petOps.includes(op)&&bytes.length>65535?6:4,chunk=162-digits;
      const header=enc.encode("@+"+id+op+hex(bytes.length,digits)+digest);
      report("Enviant "+(op==="R"?"el repositori":petOps.includes(op)?"la mascota":op==="F"?"l’esfera":op==="H"?"Casa":op==="W"?"les xarxes":op==="T"?"les tasques":op==="Y"?"els ajustos de còpia":op==="B"?"els ajustos":op==="L"?"l’inici":"l’app")+"…",false,0);
      if(service.wide)await sender(concat(header,bytes));
      else {
        await sender(header);
        // Pocket can feed a short ordered window directly to Android's
        // radio/USB worker. Other clients keep the one-frame handshake.
        const group=service.batch && [...petOps,"A","F"].includes(op)?16:1;
        for(let i=0;i<bytes.length;i+=chunk*group) {
          const n=Math.min(bytes.length,i+chunk*group),frames=[];
          for(let offset=i;offset<n;offset+=chunk){
            const part=bytes.subarray(offset,offset+chunk);
            frames.push(concat(enc.encode("@:"+id+hex(offset,digits)),part));
          }
          if(group===1)await sender(frames[0]);
          else{verify();await service.batch(frames);verify()}
          report("Enviant · "+Math.round(n*100/bytes.length)+" %",false,n/bytes.length);
        }
        await sender(enc.encode("@="+id));
      }
    } else {
      if(op!=="?" && op!=="D" && op!=="I" && op!=="K")report("Esperant la Mica…");
      await sender(enc.encode("@"+op+id+(op==="?"&&service.pets?.extended?"3":detail)));
    }
    const lines=[];
    let expiry=Date.now()+14000,review=false;
    while(true) {
      verify();
      if(Date.now()>expiry)throw Error("La Mica no respon. Desbloqueja-la i comprova que tingui el taller instal·lat.");
      if(!ticket.inbox.length && service.read) {
        const batch=await service.read();
        verify();
        for(const s of batch)if(s.startsWith("@"+id) && s.length<=143 && ticket.inbox.length<28)ticket.inbox.push(s);
      }
      while(ticket.inbox.length) {
        const row=ticket.inbox.shift().slice(9);
        if(row[0]==="!")throw Error(reasons[row.slice(1)]||"El rellotge ha rebutjat el canvi.");
        if(op==="Q"){
          if(row==="=")return MicaCopies.parse(lines);
          if(lines.length)throw Error("Estat de les còpies incorrecte.");
          lines.push(row);continue;
        }
        if(op==="J"||op==="T"){
          if(row==="?"&&!review){
            review=true;expiry=Date.now()+52000;
            const code=op==="J"?id:crc(bytes);
            report((op==="J"?"Permet compartir la llista":"Confirma la llista nova")+" al rellotge. Comprova el codi "+code+".");
            service.approval?.();continue;
          }
          if(row==="=")return MicaTasks.read(lines,crc);
          if(lines.length>=MicaTasks.limit+1)throw Error("Resposta de tasques massa gran.");
          lines.push(row);continue;
        }
        if(op==="N"||op==="W"){
          if(row==="?"&&!review){
            review=true;expiry=Date.now()+52000;
            const code=op==="N"?id:crc(bytes);
            report((op==="N"?"Permet veure els noms de xarxa":"Confirma els canvis")+" al rellotge. Comprova el codi "+code+".");
            service.approval?.();continue;
          }
          if(row==="=")return MicaWireless.read(lines);
          if(lines.length>=6)throw Error("Llista de xarxes incorrecta.");
          lines.push(row);continue;
        }
        if(op==="?" || op==="D" || op==="I" || op==="K") {
          if(row==="=")return op==="K"?readKeys(lines,detail):op==="I"?lines:op==="D"?readHome(lines):inventory(lines);
          if(lines.length>=(op==="?"?16:10))throw Error("Resposta inesperada.");
          lines.push(row);
        } else if(row==="?" && !review && op!=="M") {
          review=true;expiry=Date.now()+52000;
          const digest=op==="Y"?id:bytes?crc(bytes):detail.substring(1);
          report("Confirma el canvi al rellotge. Comprova el codi "+digest+".");
          service.approval?.();
        // The wrist may finish before the first HTTP poll. A matching
        // success still requires the separate inventory check below.
        } else if(row==="+")return true;
        else throw Error("No s’ha pogut confirmar el canvi.");
      }
      await delay(service.wait||35);
    }
  } catch(e) {
    if(online && !removed && current===ticket && (ticket.cancel || !e.message || !Object.values(reasons).includes(e.message))){
      try{await service.send(enc.encode("@X"+id))}catch(_){}
    }
    throw e;
  } finally {current=null}
}
function reflectsChange(op,detail,bytes) {
  if(!device?.ready)return false;
  if(petOps.includes(op)){
    const target=watchPet(petOps.indexOf(op));
    return target?.crc===crc(bytes) && target.size===bytes.length;
  }
  if(op==="A") {
    const app=parseApp(bytes);
    return device.items.some(x=>x.id===app.id && x.revision===app.revision && x.crc===app.crc);
  }
  if(op==="F" || op==="S"){
    const id=op==="F"?MicaDesign.info(bytes):null;
    return device.faces.some(x=>x.active && (id?x.id===id.id&&x.crc===id.crc:hex(x.slot,1)+x.crc===detail));
  }
  if(op==="M")return device.mask===parseInt(detail,16);
  if(op!=="-")return false;
  const slot=parseInt(detail[0],16);
  if(petSlots.includes(slot)){
    const i=petSlots.indexOf(slot);
    return i<device.pets.length && !(device.damage&(1<<slot)) && !watchPet(i);
  }
  return !(device.damage & (1<<slot)) && !(slot>=10?device.faces:device.items).some(x=>x.slot===slot);
}
async function transact(op,detail="",bytes=null,home=null) {
  if(busy || removed)return;
  if(!online){report("Connecta la Mica abans d’enviar-hi canvis.",true);return}
  if(petOps.includes(op)&&(!device?.ready||petOps.indexOf(op)>=device.pets.length)){
    report("Actualitza la Mica per assignar una mascota a aquest perfil.",true);return;
  }
  setBusy(true,op==="?");
  let final="",bad=false,changed=false;
  try {
    if(arrangeCheck)await arrangeCheck;
    if(op!=="?"){
      await requestStudio(op,detail,bytes);
      changed=true;
      final=op==="R"?"Repositori desat a la Mica. Obre Apps → Catàleg al rellotge.":op==="H"?(home.pin?"Casa desada. Llisca cap a l’esquerra des de l’esfera.":"Casa desada. Obre-la des del menú del rellotge."):
        op==="A"?(parseApp(bytes).id==="casa"?"Casa instal·lada. Toca Configura per vincular Home Assistant.":"App instal·lada. La tens al menú del rellotge."):
        op==="L"?"Inici sincronitzat i verificat.":
        op==="B"?"Dreceres de BOOT verificades al rellotge.":
        op==="F"?"Esfera instal·lada i activa. La pots canviar lliscant des de l’inici.":
        op==="S"?"Esfera activa al rellotge.":op==="-"&&petSlots.includes(parseInt(detail[0],16))?"Has recuperat la mascota original.":op==="-"&&parseInt(detail[0],16)>=10?"Esfera retirada.":
        petOps.includes(op)?"La nova mascota ja viu al rellotge · "+profileLabel(petOps.indexOf(op)):op==="M"?"Menú desat.":"App desinstal·lada i dades esborrades.";
    }
    device=await requestStudio("?");
    if(service.keys && !service.pets?.wired && device.ready)device.keys=await physicalPreferences();
    if(tab==="arrange" && device.ready)await readDeck(device);
    if(changed) {
      const matches=op==="R" || (op==="L"?matchesDeck(device?.layout,home):op==="B"?device?.keys&&Object.entries(JSON.parse(text.decode(bytes))).every(([k,v])=>v===device.keys[k]):
        op==="H"?device?.ready && device.items.some(x=>x.id==="casa") &&
          matchesHome(await requestStudio("D"),home):reflectsChange(op,detail,bytes));
      if(!matches) {
        bad=true;
        final="El rellotge ha respost, però la llista no coincideix. Actualitza-la abans de repetir el canvi.";
        return;
      }
      if(op==="L")acceptDeck(device.layout);
      if(op==="H")closeHome();
      if(op==="A")imported=null;
      const profile=op==="-"?petSlots.indexOf(parseInt(detail[0],16)):petOps.indexOf(op);
      if(profile>=0){
        try{
          await rememberPortrait(profile,op==="-"?null:bytes);
          await service.changedPet?.(watchPet(profile),profile);
        }catch{
          bad=true;final="Canvi verificat a la Mica. No s’ha pogut actualitzar la col·lecció del mòbil.";
        }
      }
      await service.changed?.(op);
    }
  } catch(e) {
    if(op==="L" && !changed && online && !removed && e.message===reasons.stale){
      try{device=await requestStudio("?");if(device.ready)await readDeck(device)}
      catch{device=null}
    }
    if(op==="?" || changed || !online){device=null;if(op==="H" && !removed)closeHome()}
    final=changed?"La Mica ha respost. Actualitza per confirmar com ha quedat la llista.":e.message||"Revisa la connexió.";
    bad=true;
  } finally {
    if(!removed){
      setBusy(false);repaint();report(final,bad);if(tab==="arrange")scheduleDeckCheck();
      if(tab==="backup"&&online&&active&&device&&op==="?"&&!bad&&!backupPanel.known)backupPanel.load();
    }
  }
}
function discard(item){transact("-",hex(item.slot,1)+item.crc)}
