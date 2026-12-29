// Diagnostic v1. Decode a read-only watch snapshot from the local portal
// or a page over Bluetooth. Neither source can contribute free-form strings.
const MicaReport=(()=>{
  const names=["","Registre activat","Reinici","Marca de l’error","Ràdio","Sincronització","Bloqueig","Wi-Fi",
    "Emmagatzematge","Pantalla","Bluetooth","Connexió","Seguretat","Subscripció GATT","Desconnexió","Petició de PIN",
    "Temps esgotat verificant l’enllaç","Vinculació","Error Bluetooth","Permís","Assistent obert","Pulsació de veu",
    "Ruta de veu","Veu bloquejada","Durada (ms)","Micròfon","Error de micròfon","Mostres","Pic esquerre","Pic dret",
    "Pic mono","Paquets BLE","Final BLE","Resposta BLE","Node OpenClaw","Veu del node","Ruta del node","Torn del node",
    "Pont","Gravadora","Rellotge","Catàleg","Transferència","Ajustos","Bateria","Resposta de l’assistent","Prioritat",
    "Lectures buides","Gest","Estat de la veu","Disponibilitat","Zona del toc","Estat de pantalla","Nivell de veu"];
  const values={4:["Apagada","Sincronització","Portal","Veu","Mòbil","Proximitat","Inici","Cerca","Prova","Còpia","Actualització","Catàleg"],
    10:["Apagat","Arrencant","Visible","Connectat","Ocupat","Error"],22:["Cap","Pocket · Bluetooth","Mica Pont · Wi-Fi","OpenClaw · Wi-Fi"],
    35:["Inactiva","Gravant","Dictant","Pensant","Sintetitzant","Reproduint","Error de micròfon","Sense veu","Sense transcripció","Resposta de text","Interrompuda"],
    46:["Manual","Bluetooth","Wi-Fi"]};
  function parse(bytes){
    const view=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
    const u32=i=>view.getUint32(i,true);
    if(bytes.length<60||bytes[0]!==37||bytes[1]!==1||!(bytes[18]&1)||bytes[19]>192||bytes.length!==60+9*bytes[19])
      throw Error("No s’ha pogut llegir el registre. Activa Diagnòstic al rellotge.");
    const events=[];
    for(let i=60;i<bytes.length;i+=9){
      const id=bytes[i+4],value=view.getInt32(i+5,true);
      events.push({at:u32(i),id,event:names[id]||"Esdeveniment",value,detail:values[id]?.[value]});
    }
    return {uptime:u32(10),first:u32(14),status:Array.from(bytes.subarray(20,60)),events};
  }
  function report(link,info,log){
    const out={format:"mica-diagnostic",version:1,time:new Date().toISOString(),link,watch:{},log};
    for(const k of ["battery","beta","clockOK","screenPin","storageOK","flashBytes","psramBytes","freePsram","brightness",
      "idle","dark","volume","speech","dnd","aod","raise","sensor","order","paired","node","economy","lockMinutes","free"]){
      if(["boolean","number"].includes(typeof info[k]))out.watch[k]=info[k];
    }
    if(typeof info.version==="string"&&/^[0-9a-z.-]{1,48}$/i.test(info.version))out.watch.version=info.version;
    if(info.wireless)out.watch.networks=info.wireless.rows.length;
    if(info.clips)out.watch.notes=info.clips.length;
    return new Blob([JSON.stringify(out,null,2)],{type:"application/json"});
  }
  return {parse,report};
})();
