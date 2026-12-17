// Private, bundled page only. Native callbacks carry a base64 JSON envelope,
// never executable fragments from a calendar, form or server.
(()=>{
  const pending=new Map();
  let serial=0;
  let handler=window.webkit?.messageHandlers?.calendar;
  function post(message){
    handler.postMessage(JSON.stringify(message));
  }
  function call(method,data={}){
    return new Promise((resolve,reject)=>{
      const id=++serial;
      const timer=setTimeout(()=>{pending.delete(id);reject(Error("S’ha esgotat el temps d’espera."))},45000);
      pending.set(id,result=>{
        clearTimeout(timer);
        if(result.error)reject(Error(result.error));else resolve(result.value);
      });
      post({id,method,data});
    });
  }
  function receive(packet){
    const fn=pending.get(packet.id);
    pending.delete(packet.id);fn?.(packet);
  };
  const host={
    mode:"pocket",request:req=>call("request",req),load:()=>call("load"),
    save:list=>call("save",{list}),read:()=>call("local"),
    confirm:name=>call("confirm",{name}),
    modified:withdraw=>post({method:"modified",data:{withdraw}}),
    sync:(clear,opts)=>call(clear?"clear":"sync",opts)
  };
  const app=MicaCalendar.mount(host);
  window.micaCalendarSnapshot=async id=>{
    try{post({method:"snapshot",id,data:await app.snapshot()})}
    catch{post({method:"snapshot",id,data:{rows:[],partial:true,unavailable:true}})}
  };
  let timer;
  window.micaCalendarPreview=()=>{
    clearInterval(timer);timer=setInterval(app.tick,60000);
    return app.preview();
  };
  window.micaCalendarStatus=(b64,error)=>app.status(new TextDecoder().decode(Uint8Array.from(atob(b64),c=>c.charCodeAt(0))),error);
  window.micaCalendarResult=b64=>receive(JSON.parse(new TextDecoder().decode(Uint8Array.from(atob(b64),c=>c.charCodeAt(0)))));
  window.micaCalendarConceal=()=>{clearInterval(timer);app.conceal()};
  const boot=()=>app.init().then(()=>post({method:"ready"}),()=>post({method:"failed"}));
  if(handler)boot();
  else window.addEventListener("message",e=>{
    if(handler||e.data!=="MicaCalendar"||e.ports.length!==1)return;
    handler=e.ports[0];
    handler.onmessage=event=>receive(JSON.parse(event.data));
    boot();
  });
})();
