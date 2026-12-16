(() => {
  const calls=new Map();
  let next=0,workshop;
  function native(action,args={},timeout=15000){
    return new Promise((resolve,reject)=>{
      const key=++next;
      const timer=setTimeout(()=>{calls.delete(key);reject(Error("Mica Pocket no respon."))},timeout);
      calls.set(key,{resolve,reject,timer});
      const packet=JSON.stringify({...args,key,action});
      if(window.webkit?.messageHandlers?.studio)window.webkit.messageHandlers.studio.postMessage(packet);
      else if(window.Pocket)window.Pocket.postMessage(packet);
      else {clearTimeout(timer);calls.delete(key);reject(Error("Obre el taller des de Mica Pocket."))}
    });
  }
  window.micaNative=packet=>{
    if(packet.type==="line"){workshop?.receive(packet.line);return}
    if(packet.type==="link"){workshop?.connect(packet.connected);return}
    const wait=calls.get(packet.key);
    if(!wait)return;
    calls.delete(packet.key);clearTimeout(wait.timer);
    if(packet.error)wait.reject(Error(packet.error));else wait.resolve(packet.value);
  };
  function boot(info){
    workshop=makeWorkshop(document.getElementById("root"),{
      online:!!info.connected,tab:info.tab||"pets",ai:!!info.ai,provider:info.provider,
      send:bytes=>native("send",{frame:btoa(String.fromCharCode(...bytes))}),
      library:(op,id,value)=>native("library",{op,id,value}),
      imagine:prompt=>native("imagine",{prompt},125000),
      exportPet:(name,content)=>native("export",{name,content},180000),
      approval:()=>window.scrollTo({top:0,behavior:"smooth"})
    });
  }
  native("ready").then(boot,()=>boot({}));
})();
