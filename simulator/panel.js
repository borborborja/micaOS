// The only panel "transport" in this file is the same offline WASM instance.
// The guest and parent have no network access. No real files or secrets are needed.
function panelDemo(g,el,go,canvas){
  const studio=studioTransport(g,true);
  const guest=el("ap"),iframe=el("preview"),b=el("proceed"),step=el("step");
  const standard=canvas.getAttribute("aria-label");
  const source=new TextDecoder().decode(Uint8Array.from(atob(el("demoPanel").textContent),c=>c.charCodeAt(0)));
  el("demoPanel").remove();
  const dec=new TextDecoder(),enc=new TextEncoder();
  const keys="pixel color face lang zone idle dark shortcut volume alarm daily aod economy dnd weather lat lon brightness speech triple hold swipes lightTone lightLevel alarmSound".split(" ");
  let stage=0,loaded=false,lastPin="",attempts=0,loggedIn=false,pending=false;
  function string(ptr,length){
    const value=new Uint8Array(g.memory.buffer,ptr,length);
    const n=value.indexOf(0);
    return dec.decode(n<0?value:value.slice(0,n));
  }
  function put(ptr,length,text){
    const data=enc.encode(text);
    if(data.length>=length)throw Error("El text és massa llarg.");
    const value=new Uint8Array(g.memory.buffer,ptr,length);
    value.fill(0);value.set(data);
  }
  const offset=new Date().getTimezoneOffset()*60;
  function state(){
    const base=g.getSettings();
    const settings=new Int32Array(g.memory.buffer,base,keys.length);
    const data=Object.fromEntries(keys.map((k,i)=>[k,settings[i]]));
    MicaButtons.ids.forEach((k,i)=>data[k]=string(g.keyApp(i),13));
    Object.assign(data,MicaButtons.catalog(g,string));
    const library=new Uint32Array(g.memory.buffer,g.clips(),g.clipCount()*4);
    const clips=[];
    for(let i=0;i<library.length;i+=4){
      clips.push({id:library[i],seconds:library[i+1]/24000,utc:library[i+2]+offset,kind:library[i+3]&255});
    }
    el("name").value=string(g.nickname(),25);
    el("name").setAttribute("aria-invalid","false");el("badname").hidden=true;
    return Object.assign(data,{name:el("name").value,city:string(g.cityName(),33),sample:true,ssid:string(g.wifiSSID(0),33),
      wireless:{revision:g.wifiVersion(),enabled:!!g.wifiEnabled(),last:0,status:0,labels:true,
        rows:Array.from({length:g.wifiCount()},(_,i)=>({ssid:string(g.wifiSSID(i),33),secured:!!g.wifiSecure(i),trust:g.wifiTrust(i)}))},
      version:string(g.buildNumber(),24),paired:false,clips,free:7370,session:"offline-sample",battery:76});
  }
  function apply(data){
    const base=g.getSettings();
    MicaButtons.checked(data);
    MicaButtons.ids.forEach((k,i)=>put(g.keyApp(i),13,data[k]));
    put(g.nickname(),25,data.name);put(g.cityName(),33,data.city);
    const fields=new Int32Array(g.memory.buffer,base,keys.length);
    for(const [i,name] of keys.entries()){
      if(!Number.isInteger(data[name]))throw Error("Revisa els camps.");
      fields[i]=data[name];
    }
    if("ssid" in data && enc.encode(data.ssid).length>32)throw Error("El nom de la xarxa és massa llarg.");
    const tz=["Europe/Madrid","UTC","Europe/London","America/New_York","America/Los_Angeles",
              "Asia/Tokyo","Australia/Sydney","America/Chicago"][data.zone];
    const parts=Object.fromEntries(new Intl.DateTimeFormat("en-GB",{timeZone:tz,year:"numeric",month:"2-digit",
         day:"2-digit",hour:"2-digit",minute:"2-digit",second:"2-digit",hourCycle:"h23"}).formatToParts(new Date()).map(x=>[x.type,+x.value]));
    const now=Date.UTC(parts.year,parts.month-1,parts.day,parts.hour,parts.minute,parts.second)/1000;
    if(!g.applySettings(now))throw Error("Revisa el nom i els valors.");
    el("swipes").selectedIndex=g.swipes();
    if(data.networks){
      if(!/^(?:[0-9a-f]{2}){9,499}$/.test(data.networks))throw Error("La llista de xarxes no és vàlida.");
      const raw=Uint8Array.from(data.networks.match(/../g),n=>parseInt(n,16));
      new Uint8Array(g.memory.buffer,g.netBuffer(),raw.length).set(raw);
      raw.fill(0);
      if(!g.netApply(raw.length))throw Error("Torna a llegir les xarxes de la Mica.");
    }
    el("name").value=data.name;el("badname").hidden=true;el("name").setAttribute("aria-invalid","false");
    el("feedback").textContent="Canvis aplicats a la mostra";
  }
  function sound(ext){
    // Identical 600 ms arpeggio for every simulated clip. No microphone.
    if(ext==="ogg")return new Response(Uint8Array.from(atob("CHIME_DATA"),c=>c.charCodeAt(0)),{headers:{"Content-Type":"audio/ogg"}});
    if(ext==="txt")return new Response("200\n400\n",{headers:{"Content-Type":"text/plain"}});
    const bytes=new Uint8Array(44+14400*2),v=new DataView(bytes.buffer);
    for(const [i,name] of [[0,"RIFF"],[8,"WAVEfmt "],[36,"data"]])bytes.set(enc.encode(name),i);
    for(const [i,val] of [[4,bytes.length-8],[16,16],[24,24000],[28,48000],[40,bytes.length-44]])v.setUint32(i,val,true);
    for(const [i,val] of [[20,1],[22,1],[32,2],[34,16]])v.setUint16(i,val,true);
    for(let i=0;i<14400;i++)v.setInt16(44+2*i,4915*Math.sin(2*Math.PI*i/24000*[523.251,659.255,783.991][Math.floor(i/4800)])*
      Math.sin(Math.PI*(i%4800)/4800)**2,true);
    return new Response(bytes,{headers:{"Content-Type":"audio/wav"}});
  }
  const fail=(msg,code=403)=>new Response(msg,{status:code});
  window.panelSample=async(path,{headers,body})=>{
    if(path==="/session" && loaded && [2,3,4].includes(g.portalStage()))return new Response("offline-sample");
    if(!loaded || ![2,3].includes(g.portalStage()))return fail("Comprova la pantalla del rellotge.");
    if(headers["X-Mica-PIN"]!==string(g.pin(),7)){
      if(++attempts>=5){
        g.portalControl(5);
        return fail("Panell tancat. Toca «Obre» a la Mica per obtenir un PIN nou.");
      }
      return fail(attempts===4?"PIN incorrecte. Queda un intent. Toca el QR de la Mica per veure el PIN del panell.":
        "PIN incorrecte. Queden "+(5-attempts)+" intents.");
    }
    attempts=0;g.portalControl(4);
    if(path==="/state"){
      loggedIn=true;
      return new Response(JSON.stringify(state()));
    }
    if(path==="/networks")return new Response(JSON.stringify([{ssid:"Casa de mostra",signal:-50,password:true},{ssid:"Taller de mostra",signal:-69,password:true}]));
    if(path==="/close"){g.portalControl(1);return new Response("OK")}
    if(path==="/studio"){
      try{
        if(body!==undefined){studio.post(new Uint8Array(body));return new Response("OK")}
        return new Response(studio.read().join("\n"));
      }catch(e){return fail(e.message,409)}
    }
    if(path==="/settings"){apply(JSON.parse(body));return new Response("OK")}
    if(path==="/update"){
      pending=true;
      g.portalControl(3);
      return new Response("ca71f302b48e06d1");
    }
    const match=path.match(/^\/note\/(\d+)(\/delete|\.ogg|\.wav|\.txt)$/);
    if(!match || !state().clips.some(c=>c.id===Number(match[1])))return fail("No hi ha aquesta nota.",404);
    if(match[2]==="/delete")return g.removeClip(Number(match[1]))?new Response("OK"):fail("La gravadora està ocupada.");
    return sound(match[2].slice(1));
  };
  b.onclick=()=>{
    if(stage===2)g.portalControl(2);
    else if(stage===1 || stage===5)g.panelButton();
  };
  el("quit").onclick=()=>go(20);
  function close(){
    g.shopCancel(true);
    loaded=loggedIn=pending=false;lastPin="";attempts=0;iframe.removeAttribute("srcdoc");
    el("mockBrowser").hidden=true;
    el("feedback").textContent="";
  }
  return function refresh(){
    const n=g.portalStage();
    if(!n && stage===0)return;
    const c=string(g.pin(),7);
    const pinLimit=n===5 && attempts>=5;
    if(!n || n===5 || lastPin!==c){if(loaded)close();lastPin=c}
    if(n===stage && (n!==3 || (el("step").dataset.entered==="yes")===loggedIn))return;
    stage=n;
    guest.hidden=!n;
    // Pocket has already set the new PIN label and hidden the action menu
    // when the user returns directly from the QR panel to Bluetooth.
    if(!n && !el("pocket").hidden)return;
    canvas.setAttribute("aria-label",n===3?"Panell web. PIN de mostra "+c+".":standard);
    document.querySelector(".actions").hidden=!!n;
    if(!n)return;
    el("page").textContent="Panell web";
    guest.dataset.step=String(n);
    b.hidden=n===3 || n===4 || (loaded && n===2);
    step.dataset.entered=loggedIn?"yes":"no";
    if(n===1){
      step.textContent="El Bluetooth està actiu. Toca «Activa la Wi-Fi» al rellotge per desconnectar el telèfon de mostra i obrir la xarxa temporal.";
      b.textContent="Activa la Wi-Fi de mostra";
    }else if(n===2){
      step.textContent=loaded?"Ja estàs a la xarxa de mostra. Toca el QR del rellotge per veure el PIN.":
        "A la placa, el primer QR et connecta al Wi-Fi de la Mica. Aquí no es crea cap xarxa. Toca el QR per simular la connexió.";
      b.textContent="Connecta a micaOS-DEMO →";
    }else if(n===3){
      step.textContent=loggedIn?"Prova els ajustos i prem «Desa els ajustos». Els canvis només duren fins que recarreguis el simulador.":
        "A la placa, el segon QR obre el panell. Aquí ja el tens obert. Escriu el PIN de sis xifres que mostra el rellotge.";
      if(!loaded){
        loaded=true;iframe.srcdoc=source;el("mockBrowser").hidden=false;
      }
      if(pending){
        pending=false;
        const message=g.portalControl(0)===2?"Instal·lació simulada. No s’ha modificat cap dispositiu.":"Actualització cancel·lada.";
        iframe.contentDocument.getElementById("digest").textContent=message;
        el("feedback").textContent=message;
      }
    }else if(n===4){
      step.textContent="Compara les dues empremtes i accepta o cancel·la al rellotge. La prova no instal·la res.";
    }else{
      step.textContent=pinLimit?"Cinc intents fallits. Toca «Obre» al rellotge per obtenir un PIN nou.":
        "La xarxa temporal s’ha tancat. Toca «Obre» per iniciar una altra sessió.";
      b.textContent="Torna a obrir el panell";
    }
  };
}
