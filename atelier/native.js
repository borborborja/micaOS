(() => {
  const calls=new Map();
  let next=0,workshop,port;
  function native(action,args={},timeout=15000){
    return new Promise((resolve,reject)=>{
      const key=++next;
      const timer=setTimeout(()=>{calls.delete(key);reject(Error("Mica Pocket no respon."))},timeout);
      calls.set(key,{resolve,reject,timer});
      const packet=JSON.stringify({...args,key,action});
      if(window.webkit?.messageHandlers?.studio)window.webkit.messageHandlers.studio.postMessage(packet);
      else if(port)port.postMessage(packet);
      else {clearTimeout(timer);calls.delete(key);reject(Error("Obre el taller des de Mica Pocket."))}
    });
  }
  window.micaNative=packet=>{
    if(packet.type==="line"){workshop?.receive(packet.line);return}
    if(packet.type==="link"){workshop?.connect(packet.connected,packet.sameWatch===true,packet.pets);return}
    const wait=calls.get(packet.key);
    if(!wait)return;
    calls.delete(packet.key);clearTimeout(wait.timer);
    if(packet.error)wait.reject(Error(packet.error));else wait.resolve(packet.value);
  };
  async function boot(info){
    let preview;
    const renderer=/*POCKET_PREVIEW*/"";
    if(renderer&&["pets","designs","store","apps","arrange","menu"].includes(info.tab)){
      try{
        const bytes=Uint8Array.from(atob(renderer),s=>s.charCodeAt(0));
        preview=await createSimulator(bytes,Math.floor(Date.now()/1000));
      }catch{ /* Keep the source editor available on older WebViews. */ }
    }
    MicaTaskDAV.setDigest(value=>native("taskDigest",{value}));
    workshop=makeWorkshop(document.getElementById("root"),{
      preview,pets:info.pets,
      catalogue:info.catalogue?(op,params={})=>native("catalogue",{op,...params},30000):null,
      backup:true,backupKey:info.androidBackup?()=>native("backupKey"):null,
      keys:true,online:!!info.connected,tab:info.tab||"pets",ai:!!info.ai,provider:info.provider,
      send:bytes=>native("send",{frame:btoa(String.fromCharCode(...bytes))}),
      batch:info.batch?frames=>native("batch",{frames:frames.map(b=>btoa(String.fromCharCode(...b)))}):null,
      read:info.cable?()=>native("read"):null,
      taskRequest:request=>native("taskRequest",{request},30000),
      taskSources:()=>native("taskSources"),
      library:(op,id,value,profile=0)=>native("library",{op,id,value,profile}),
      imagine:prompt=>native("imagine",{prompt},125000),
      exportDesign:(name,content)=>native("design",{name,content},180000),
      exportPet:(name,content)=>native("export",{name,content},180000),
      pendingTasks:value=>native("pendingTasks",{value}).catch(()=>{}),
      pendingBackup:value=>native("pendingBackup",{value}).catch(()=>{}),
      pendingHome:value=>native("pendingHome",{value}).catch(()=>{}),
      changedPet:()=>window.webkit?.messageHandlers?.studio ? native("changed") : undefined,
      changed:op=>op==="L" && window.webkit?.messageHandlers?.studio ? native("changed") : undefined,
      approval:()=>window.scrollTo({top:0,behavior:"smooth"})
    });
  }
  const start=()=>native("ready").then(boot,()=>boot({}));
  if(window.webkit?.messageHandlers?.studio)start();
  else window.addEventListener("message",function init(event){
    if(port||event.data!=="MicaPocket"||event.ports?.length!==1)return;
    window.removeEventListener("message",init);
    port=event.ports[0];
    port.onmessage=e=>window.micaNative(JSON.parse(e.data));
    start();
  });
})();
