// A transaction is bound to the current connection and a fresh nonce.
// All commands use the same responses on BLE and the local Wi-Fi panel.
const reasons={
  profile:"S’ha interromput el desament del perfil. Revisa els ajustos i les connexions abans de repetir-lo.",
  wifi:"Configura primer el Wi-Fi de casa des de Mica Web o al panell del rellotge.",
  origin:"La xarxa o el servidor han canviat. Torna a introduir la clau i el certificat si cal.",
  storage:"No s’ha pogut desar. Comprova l’espai de la gravadora.",
  busy:"Atura la gravadora o la conversa i torna-ho a provar.",
  space:"Falta espai. Fes una còpia de les notes abans d’esborrar-ne cap.",
  crc:"El contingut ha arribat incomplet. Torna a enviar el fitxer.",
  format:"La Mica no reconeix aquest fitxer. Comprova el format i els textos.",
  version:"Ja tens aquesta versió o una de posterior.",
  same:"Aquesta mascota ja és al rellotge.",
  slots:"Tens vuit apps. Desinstal·la’n una per fer lloc.",
  ram:"Falta memòria temporal. Tanca les funcions que estiguis utilitzant.",
  active:"Primer surt d’aquesta app al rellotge.",
  declined:"Has cancel·lat el canvi al rellotge.",
  stale:"El contingut de la Mica ha canviat. Actualitza la llista.",
  timeout:"S’ha acabat el temps. Torna a provar-ho amb el rellotge desbloquejat."
};
function inventory(lines) {
  const err=()=>new Error("No s’ha pogut verificar la llista d’apps. Torna a actualitzar-la.");
  const parts=lines.shift()?.split("|")||[];
  if(parts.length!==11 || parts.shift()!=="H" || parts.some(x=>!/^\d{1,9}$/.test(x)))throw err();
  const [mask,free,heap,minimum,psram,count,pet,demo,available,damage]=parts.map(Number);
  const items=[],slots=new Set();let custom=null;
  if(mask>1023 || (mask&~415) || count>8 || pet>1 || damage>1023)throw err();
  for(const line of lines) {
    const f=line.split("|");
    if(f[0]==="A" && f.length===8 && /^[0-7]$/.test(f[1]) && /^[a-z][a-z0-9_]{0,11}$/.test(f[2]) &&
       /^\d{1,5}$/.test(f[3]) && +f[3]>0 && +f[3]<=65535 && /^\d{1,4}$/.test(f[4]) && +f[4]>0 && +f[4]<=(f[2]==="casa"?4096:2048) &&
       /^[a-f0-9]{8}$/.test(f[5]) && label(f[6],22) && /^[0-4]$/.test(f[7]) &&
       !items.some(a=>a.id===f[2]) && !slots.has(f[1])) {
      slots.add(f[1]);
      items.push({slot:+f[1],id:f[2],revision:+f[3],size:+f[4],crc:f[5],title:f[6],tint:+f[7]});
    } else if(f[0]==="P" && !custom && f.length===5 && /^(57|73)$/.test(f[3]) &&
              +f[1]===80+702*(+f[3]) && /^[a-f0-9]{8}$/.test(f[2]) && label(f[4],24))
      custom={slot:8,size:+f[1],crc:f[2],frames:+f[3],title:f[4]};
    else throw err();
  }
  if(items.length!==count || +!!custom!==pet)throw err();
  return {mask,free,heap,minimum,psram,items,custom,demo:!!demo,ready:!!available,damage};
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
      const header=enc.encode("@+"+id+op+hex(bytes.length,4)+digest);
      report("Enviant "+(op==="P"?"la mascota":op==="H"?"Casa":op==="B"?"els ajustos":"l’app")+"…",false,0);
      if(service.wide)await sender(concat(header,bytes));
      else {
        await sender(header);
        for(let i=0;i<bytes.length;i+=158) {
          const part=bytes.subarray(i,i+158);
          await sender(concat(enc.encode("@:"+id+hex(i,4)),part));
          const n=i+part.length;
          report("Enviant · "+Math.round(n*100/bytes.length)+" %",false,n/bytes.length);
        }
        await sender(enc.encode("@="+id));
      }
    } else {
      if(op!=="?" && op!=="D" && op!=="I")report("Esperant la Mica…");
      await sender(enc.encode("@"+op+id+detail));
    }
    const lines=[];
    let expiry=Date.now()+14000,review=false;
    while(true) {
      verify();
      if(Date.now()>expiry)throw Error("La Mica no respon. Desbloqueja-la i comprova que tingui el taller instal·lat.");
      if(!ticket.inbox.length && service.read) {
        const batch=await service.read();
        verify();
        for(const s of batch)if(s.startsWith("@"+id) && s.length<=143 && ticket.inbox.length<14)ticket.inbox.push(s);
      }
      while(ticket.inbox.length) {
        const row=ticket.inbox.shift().slice(9);
        if(row[0]==="!")throw Error(reasons[row.slice(1)]||"El rellotge ha rebutjat el canvi.");
        if(op==="?" || op==="D" || op==="I") {
          if(row==="=")return op==="I"?lines:op==="D"?readHome(lines):inventory(lines);
          if(lines.length>=10)throw Error("Resposta inesperada.");
          lines.push(row);
        } else if(row==="?" && !review && op!=="M") {
          review=true;expiry=Date.now()+52000;
          const digest=bytes?crc(bytes):detail.substring(1);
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
  if(op==="P")return device.custom?.crc===crc(bytes) && device.custom.size===bytes.length;
  if(op==="A") {
    const app=parseApp(bytes);
    return device.items.some(x=>x.id===app.id && x.revision===app.revision && x.crc===app.crc);
  }
  if(op==="M")return device.mask===parseInt(detail,16);
  if(op!=="-")return false;
  const slot=+detail[0];
  return !(device.damage & (1<<slot)) && (slot===8?!device.custom:!device.items.some(x=>x.slot===slot));
}
async function transact(op,detail="",bytes=null,home=null) {
  if(busy || removed)return;
  if(!online){report("Connecta la Mica abans d’enviar-hi canvis.",true);return}
  setBusy(true);
  let final="",bad=false,changed=false;
  try {
    if(op!=="?"){
      await requestStudio(op,detail,bytes);
      changed=true;
      final=op==="H"?(home.pin?"Casa desada. Llisca cap a l’esquerra des de l’esfera.":"Casa desada. Obre-la des del menú del rellotge."):
        op==="A"?(parseApp(bytes).id==="casa"?"Casa instal·lada. Toca Configura per vincular Home Assistant.":"App instal·lada. La tens al menú del rellotge."):
        op==="P"?"La nova mascota ja viu al rellotge.":op==="M"?"Menú desat.":
        detail[0]==="8"?"Has recuperat el personatge original.":"App desinstal·lada i dades esborrades.";
    }
    device=await requestStudio("?");
    if(changed) {
      const matches=op==="H"?device?.ready && device.items.some(x=>x.id==="casa") &&
          matchesHome(await requestStudio("D"),home):reflectsChange(op,detail,bytes);
      if(!matches) {
        bad=true;
        final="El rellotge ha respost, però la llista no coincideix. Actualitza-la abans de repetir el canvi.";
        return;
      }
      if(op==="H")closeHome();
      if(op==="A")imported=null;
      if(op==="P" || (op==="-" && detail[0]==="8"))await service.changedPet?.(device.custom);
      await service.changed?.(op);
    }
  } catch(e) {
    if(op==="?" || changed || !online){device=null;if(op==="H" && !removed)closeHome()}
    final=changed?"La Mica ha respost. Actualitza per confirmar com ha quedat la llista.":e.message||"Revisa la connexió.";
    bad=true;
  } finally {
    if(!removed){setBusy(false);repaint();report(final,bad)}
  }
}
function discard(item){transact("-",String(item.slot)+item.crc)}
