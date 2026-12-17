// The mounted Studio record is the single source of truth for Casa. Only
// this module and an explicitly selected device transfer read its credentials.
let choices=[],discovered=[],previousHost="",homeEdit=false,homeClient=null,lookup=null;
let tickets=new Map(),houseDirty=false;
function homeConfigured(guest=g){return isHome(record(guest,guest.webHome()))}
function parseHouse(bytes){
  if(!isHome(bytes))return null;
  const lines=text.decode(bytes).split("\n"),count=+lines[5];
  const endpoint=homeEndpoint((+lines[2]?"https":"http")+"://"+lines[3]+":"+lines[4]);
  const tiles=[];
  let i=6;
  for(let n=0;n<count;n++,i+=3)tiles.push({id:lines[i],name:lines[i+1],control:lines[i+2]==="1",still:lines[i+2]==="2"});
  const token=lines[i++],cert=lines.slice(i).join("\n");
  return {...endpoint,pin:lines[1]==="1",tiles,custom:!!cert,stamp:crc(bytes),auth:{url:endpoint.url,token,cert,allowHttp:!endpoint.tls}};
}
function currentHome(){return parseHouse(record(g,g.webHome()))}
function clearEditor(){
  lookup?.abort();lookup=null;
  $("haKey").value=$("haCA").value=$("filter").value=$("haUrl").value="";
  $("onlyCameras").checked=$("unsafe").checked=false;
  discovered=[];choices=[];previousHost="";homeEdit=houseDirty=false;
  $("entities").replaceChildren();$("matches").replaceChildren();show("finder",false);
  feedback("discoverInfo");
}
function displayHouse(edit=false){
  const home=currentHome();
  if(homeEdit&&!edit&&$("houseSetup").hidden===false)return;
  clearEditor();homeEdit=edit||!home;
  show("houseSummary",!homeEdit);show("houseSetup",homeEdit);show("houseCancel",homeEdit);
  if(home){
    $("houseHost").textContent=home.url;
    $("houseNames").textContent=home.tiles.map(t=>t.name).join(" · ")+(home.pin?"  /  Giny a l’inici":"");
  }
  if(!homeEdit)return;
  previousHost=home?.url||"";$("haUrl").value=previousHost;
  $("haCA").value=home?.auth.cert||"";$("pinned").checked=home?.pin??true;
  $("unsafe").checked=false;
  show("unsafeRow",!!home&&!home.tls);show("reuseText",!!home);
  $("saveHouse").textContent=g.webHome()<0?"Instal·la i configura Casa":"Desa Casa";
  choices=home?.tiles||[];renderChoices();
}
function homeAuth(){
  const target=homeEndpoint($("haUrl").value);
  if(!target.tls&&!$("unsafe").checked)throw Error("Tria HTTPS o revisa el risc d’utilitzar HTTP en aquesta xarxa.");
  const reuse=previousHost===target.url&&currentHome()?.url===target.url;
  const token=$("haKey").value.trim()||(reuse?currentHome().auth.token:"");
  if(!/^[\w-]+\.[\w-]+\.[\w-]+$/.test(token)||token.length<32||token.length>768)
    throw Error("Enganxa el testimoni complet de Home Assistant, sense «Bearer».");
  let cert=target.tls?$("haCA").value.trim().replace(/\r\n/g,"\n"):"";
  if(cert){
    cert+="\n";
    if(!/^-----BEGIN CERTIFICATE-----\n[a-zA-Z0-9+/=\n]{120,}\n-----END CERTIFICATE-----\n$/.test(cert)||cert.length>2450)
      throw Error("Cal un certificat CA en format PEM de fins a 2.450 bytes.");
  }
  return {url:target.url,token,cert,allowHttp:!target.tls};
}
function housePackage(){
  const auth=homeAuth(),endpoint=homeEndpoint(auth.url),pin=$("pinned").checked,tiles=[];
  if(choices.length<1||choices.length>6)throw Error("Tria entre una i sis entitats.");
  for(const t of choices){
    const id=t.id.trim(),name=trimName(t.name);
    if(!entityID(id))throw Error("Revisa l’ID de l’entitat "+(tiles.length+1)+".");
    if(!label(name,22)||/[{}]/.test(name))throw Error("Revisa el nom de l’entitat "+(tiles.length+1)+". Admet fins a 22 bytes de text.");
    if(tiles.some(x=>x.id===id||x.name===name))throw Error("Cal un nom i un ID diferents per a cada entitat.");
    tiles.push({id,name,control:canChange(id)&&!!t.control,still:cameraTile(id)&&!!t.still});
  }
  const bytes=enc.encode(["MHA1",+pin,+endpoint.tls,endpoint.host,endpoint.port,tiles.length,
    ...tiles.flatMap(t=>[t.id,t.name,t.still?2:+t.control]),auth.token,""].join("\n")+auth.cert);
  if(bytes.length>4096)throw Error("Casa supera els 4.096 bytes. Redueix el nombre d’entitats.");
  return {bytes,expected:{...endpoint,pin,tiles,custom:!!auth.cert,stamp:crc(bytes)}};
}
function addChoice(value){
  if(choices.length>=6)return;
  let name="";
  for(const c of (value?.name||"").normalize("NFC"))if(glyphs.test(c)&&!/[{}|]/.test(c))name+=c;
  name=clip(name.trim(),22).trim();
  if(value&&!name)name=clip(value.id.split(".")[1].replace(/_/g," "),22).trim();
  if(name&&choices.some(x=>x.name===name))name=clip(name,19).trim()+" "+(choices.length+1);
  houseDirty=true;
  choices.push({id:value?.id||"",name,control:false,still:false});
  renderChoices();renderMatches();
  const last=$("entities").lastChild;
  if(!value)last.querySelector("input").focus();
}
function renderMatches(){
  const dst=$("matches");dst.replaceChildren();
  const q=$("filter").value.toLowerCase().trim(),only=$("onlyCameras").checked;
  const results=discovered.filter(x=>(!only||cameraTile(x.id))&&(x.name+" "+x.id).toLowerCase().includes(q));
  for(const item of results.slice(0,70)){
    const selected=choices.some(t=>t.id===item.id);
    const add=uiButton("","",()=>addChoice(item)),title=node("span",item.name);
    title.append(node("small",item.id));add.append(title,node("b",selected?"✓":"+"));
    add.disabled=selected||choices.length>=6;dst.append(add);
  }
  if(!results.length)dst.append(node("p","Cap coincidència."));
  else if(results.length>70)dst.append(node("p","Es mostren 70 resultats. Acota la cerca."));
}
function renderChoices(){
  const dst=$("entities");dst.replaceChildren();
  $("count").textContent="· "+choices.length+" / 6";$("addEntity").disabled=choices.length===6;
  for(const [i,tile] of choices.entries()){
    const row=node("div","","entity"),bar=node("div","","row");
    const reOrder=d=>{houseDirty=true;choices.splice(i,1);choices.splice(i+d,0,tile);renderChoices()};
    const up=uiButton("↑","",()=>reOrder(-1)),down=uiButton("↓","",()=>reOrder(1));
    up.disabled=i===0;down.disabled=i===choices.length-1;
    up.setAttribute("aria-label","Puja l’entitat");down.setAttribute("aria-label","Baixa l’entitat");
    bar.append(node("b","Entitat "+(i+1)),up,down,uiButton("Treu","danger",()=>{
      houseDirty=true;choices.splice(i,1);renderChoices();renderMatches();
    }));
    row.append(bar);
    const field=(k,title,max)=>{
      const label=node("label",title),input=document.createElement("input");
      input.autocomplete="off";input.spellcheck=false;input.maxLength=max;input.value=tile[k];
      input.dataset.field=k;input.oninput=()=>{
        tile[k]=input.value;
        if(k==="id"){tile.control=tile.still=false;sync();renderMatches()}
      };
      label.append(input);row.append(label);
    };
    field("id","ID de l’entitat",72);field("name","Nom a l’esfera",22);
    const option=node("label","","check"),box=document.createElement("input");box.type="checkbox";
    const caption=node("span","");option.append(box,caption);row.append(option);
    function sync(){
      const camera=cameraTile(tile.id),key=camera?"still":"control";
      option.hidden=!camera&&!canChange(tile.id);box.checked=tile[key];
      caption.textContent=camera?"Utilitza només captures JPEG":"Permet encendre i apagar amb confirmació";
      box.onchange=()=>{tile[key]=box.checked};
    }
    sync();dst.append(row);
  }
}
async function discover(){
  const auth=homeAuth(),ctl=new AbortController();lookup=ctl;
  feedback("discoverInfo","Consultant els noms de les entitats…");
  try{
    const found=await api("/web/home",{op:"discover",auth},{signal:ctl.signal});
    if(ctl!==lookup)return;
    discovered=found.entities;
    const count=discovered.filter(t=>cameraTile(t.id)).length;
    feedback("discoverInfo",discovered.length+" entitats compatibles · "+count+" càmeres");
    show("finder",!!discovered.length);renderMatches();
    if(discovered.length)$("filter").focus();
  }catch(e){if(!ctl.signal.aborted)throw e}
  finally{if(ctl===lookup)lookup=null}
}
async function configureHouse(){
  if(call||notes.busy()||usb||studio?.busy||houseBusy)throw Error("Acaba primer el torn o la transferència en curs.");
  const {bytes,expected}=housePackage();
  cancelMedia();go(20);g.webAwake();houseBusy=true;micUI();
  $("houseSetup").disabled=true;show("abortHouse",true);
  const report=msg=>feedback("homeReport",msg);
  const service={...source,wait:50,approval(){
    g.webAwake();bringWatch();
    notify("Revisa el servidor i les entitats a l’esfera. Confirma el canvi per continuar.",false,0);
  }};
  const client=homeClient=studioClient(service,report);
  try{
    for(let i=0;i<80&&g.shopPage()!==-1;i++)await delay(24);
    if(g.shopPage()!==-1)throw Error("Torna a l’esfera abans d’editar Casa.");
    if(g.webHome()<0){
      await client.request("A","",enc.encode(builtinApps[0]));
      if(g.webHome()<0)throw Error("No s’ha pogut instal·lar Casa.");
      report("Casa instal·lada. Ara confirma la connexió.");await delay(700);
    }
    await client.request("H","",bytes);
    if(!matchesHome(await client.request("D"),expected))throw Error("No s’ha pogut verificar Casa.");
    clearEditor();tickets.clear();touchProfile();displayHouse();updateOverview();
    report("Casa desada. Obre l’entitat a l’esfera per consultar-la.");
    // Studio can acknowledge a tap before the next animation frame. Render
    // the accepted state so go() sees the current approval overlay.
    if(g.shopPage()===-2)draw();
    go(11+g.webHome());
  }finally{
    bytes.fill(0);homeClient=null;houseBusy=false;$("houseSetup").disabled=false;
    show("abortHouse",false);notify("");micUI();
  }
}
function setupHome(){
  $("houseSetup").addEventListener("input",e=>{
    if(!["filter","onlyCameras","unsafe"].includes(e.target.id))houseDirty=true;
  });
  const forgetSearch=()=>{
    lookup?.abort();lookup=null;discovered=[];$("matches").replaceChildren();show("finder",false);
    feedback("discoverInfo");feedback("homeReport");
  };
  $("haUrl").oninput=()=>{
    forgetSearch();previousHost="";$("haKey").value=$("haCA").value="";
    $("unsafe").checked=false;show("unsafeRow",/^\s*http:\/\//i.test($("haUrl").value));show("reuseText",false);
    for(const choice of choices)choice.control=false;
    renderChoices();
  };
  $("haCA").oninput=()=>{
    forgetSearch();previousHost="";show("reuseText",false);
  };
  $("haKey").oninput=forgetSearch;
  $("filter").oninput=$("onlyCameras").onchange=renderMatches;
  $("addEntity").onclick=()=>addChoice();
  $("editHouse").onclick=()=>{cancelMedia();go(20);displayHouse(true);feedback("homeReport")};
  $("houseCancel").onclick=()=>{clearEditor();displayHouse();feedback("homeReport")};
  $("openHouse").onclick=()=>{if(g.webHome()>=0&&g.webHomePage()<0)go(11+g.webHome());bringWatch()};
  operation("discover","discoverInfo",discover);
  operation("saveHouse","homeReport",configureHouse);
  $("abortHouse").onclick=()=>homeClient?.cancel();
}
function cancelMedia(reset=true){
  if(g&&reset)g.webCancelHome();
  const job=media;
  if(!job)return;
  media=null;job.controller.abort();job.open?.abort();
  if(job.id)finishRemote(job.id);
  if(job.camera)scratch().fill(0);
  micUI();
}
function isLive(job){return job===media&&!document.hidden&&g.webHomeId()===job.seq&&job.guest===g}
function assertLive(job){if(!isLive(job))throw cancelled()}
async function readTile(job,home,index,change=false,target=false){
  const tile=home.tiles[index];
  if(!tile||cameraTile(tile.id))return;
  const args={auth:home.auth,entity:tile.id,op:change?"change":"read",control:tile.control};
  if(change){
    if(!tile.control)throw Error("L’entitat és de lectura.");
    Object.assign(args,{confirm:true,ticket:tickets.get(tile.id)||"",on:target});
  }
  tickets.delete(tile.id);
  let result;
  try{
    assertLive(job);
    result=await api("/web/home",args,{signal:job.controller.signal});
  }catch(e){
    assertLive(job);result={issue:e.issue||(change?15:4),text:"",unit:"",power:-1};
    if(!job.failure)job.failure=e.message;
  }
  assertLive(job);
  if(result.ticket)tickets.set(tile.id,result.ticket);
  const buf=g.webBuffer();
  putText(g,buf,38,result.text);putText(g,buf+38,14,result.unit);
  if(!g.webValue(job.seq,index,result.issue,result.power))throw cancelled();
  if(!result.issue)job.success=true;
  else if(!job.errorCode)job.errorCode=result.issue;
}
async function homeSession(job){
  try{
    const house=currentHome(),task=job.task;
    if(!house)throw problem("Configura Casa abans d’obrir-la.",11);
    if(!house.tls&&!confirm("La Mica enviarà el testimoni per HTTP sense xifrar a "+house.url+". Ets a la xarxa privada adequada i autoritzes aquesta connexió?"))
      throw problem("Connexió HTTP cancel·lada.",16);
    if(job.camera)await playCamera(job,house,task-100);
    else if(task===1){
      tickets.clear();
      await Promise.all(house.tiles.map((_,i)=>readTile(job,house,i)));
    }else{
      await readTile(job,house,task%10,true,task>=20);
    }
    assertLive(job);
    if(job.failure){
      notify(job.failure,true);
      feedback("homeReport",job.failure,true);
    }else feedback("homeReport",job.camera?"Càmera tancada.":task===1?"Lectura actualitzada.":"Canvi verificat a Home Assistant.");
    g.webDone(job.seq,job.success?0:job.errorCode||0);
  }catch(e){
    if(isLive(job)){
      g.webDone(job.seq,e.issue||4);
      feedback("homeReport",e.message,true);notify(e.message,true);
    }
  }finally{
    if(media===job)cancelMedia(false);
  }
}
function homeTick(){
  const id=g.webHomeId(),task=g.webHomeTask();
  if(media&&media.seq!==id)cancelMedia(false);
  if(!id||!task||media||document.hidden)return;
  if(call||notes.busy()||usb||btBusy()||houseBusy){g.webDone(id,16);return}
  media={seq:id,task,guest:g,controller:new AbortController(),camera:task>=100};
  micUI();homeSession(media);
}
const videoErrors={4:"La càmera no respon.",5:"No es pot verificar el certificat de la càmera.",
  6:"Home Assistant ha denegat l’accés a la càmera.",7:"Càmera desconeguda.",
  8:"La càmera no està disponible.",9:"La càmera demana una redirecció.",
  10:"La imatge o el flux superen el límit de la Mica.",12:"Error de Home Assistant en obrir la càmera.",
  17:"No ha arribat cap imatge.",18:"La imatge no és un JPEG compatible amb la Mica."};
function cameraError(code){return problem(videoErrors[code]||"No s’ha pogut obrir la càmera.",code)}
async function paintJPEG(job){
  assertLive(job);
  if(!job.still&&job.last&&performance.now()-job.last<118)return;
  const dim=g.webDimensions(),w=dim>>>16,h=dim&65535;
  if(!w||!h||w>480||h>480||w*h>480*270)throw cameraError(10);
  const bytes=new Uint8Array(g.memory.buffer,g.webJPEG(),g.webBytes());
  const frame=new Blob([bytes],{type:"image/jpeg"});
  const img=await createImageBitmap(frame,{imageOrientation:"none",resizeWidth:w,resizeHeight:h,resizeQuality:"low"})
    .catch(()=>{throw cameraError(18)});
  try{
    assertLive(job);
    const ptr=g.webPlane(job.seq);if(!ptr)return;
    const target=job.canvas;
    if(target.width!==w||target.height!==h){target.width=w;target.height=h}
    const context=target.getContext("2d",{alpha:false,willReadFrequently:true});
    context.drawImage(img,0,0,w,h);
    const rgb=context.getImageData(0,0,w,h).data;
    const plane=new Uint16Array(g.memory.buffer,ptr,w*h);
    for(let i=0,k=0;i<plane.length;i++,k+=4){
      const pixel=((rgb[k]&248)<<8)|((rgb[k+1]&252)<<3)|(rgb[k+2]>>>3);
      plane[i]=((pixel&255)<<8)|(pixel>>>8);
    }
    if(!g.webSubmit(job.seq,job.still))return;
    if(!job.last)feedback("homeReport",job.still?"Captures JPEG cada 3 segons.":"Càmera connectada per MJPEG.");
    job.last=performance.now();job.frames++;job.success=true;
  }finally{img.close()}
}
async function cameraBytes(job,bytes){
  while(bytes.length){
    assertLive(job);
    scratch().set(bytes);
    const n=g.webFeed(job.seq,bytes.length);
    if(n===0)break;
    if(n===-16)throw cancelled();
    if(n<0)throw cameraError(-n);
    await paintJPEG(job);
    if(job.still)break;
    bytes=bytes.subarray(n);
  }
}
async function cameraRequest(job,house,tile){
  const id=job.id=randomID(),ctl=job.open=new AbortController();
  const started=performance.now(),before=job.frames;
  let done=false,expired=0;
  const timer=setInterval(()=>{
    const now=performance.now();
    if(!isLive(job)||now>=job.deadline||now-Math.max(job.last,started)>=7500){
      expired=now>=job.deadline?16:17;
      ctl.abort();
    }
  },150);
  try{
    await packets("/web/camera",{auth:house.auth,id,entity:tile.id,still:job.still},{signal:ctl.signal},async(k,b)=>{
      assertLive(job);
      if(k==="V")await cameraBytes(job,b);
      else if(k==="E")throw cameraError(Number(text.decode(b)));
      else if(k==="D"){done=true;return false}
      else throw cameraError(18);
    });
    if(!done||job.frames===before)throw cameraError(17);
  }catch(e){if(expired)throw cameraError(expired);throw e}
  finally{
    clearInterval(timer);job.open=null;job.id="";
    if(!done)await finishRemote(id);
  }
}
async function playCamera(job,house,index){
  const tile=house.tiles[index];
  if(!tile||!cameraTile(tile.id))throw cameraError(7);
  job.last=job.frames=0;job.deadline=performance.now()+45000;
  job.canvas=document.createElement("canvas");job.still=tile.still;
  micUI();feedback("homeReport","Obrint "+tile.name+"…");
  try{
    if(!job.still){
      try{
        await cameraRequest(job,house,tile);
        if(performance.now()+250>=job.deadline)return;
      }catch(e){
        if(!isLive(job)||e.issue===16)return;
        if(![7,10,17,18].includes(e.issue))throw e;
      }
      assertLive(job);
      job.still=true;g.webStill(job.seq);micUI();
      feedback("homeReport","El directe s’ha aturat. Provant captures JPEG…");
    }
    while(isLive(job)&&performance.now()<job.deadline){
      const next=performance.now()+3000;
      g.webStill(job.seq);
      try{await cameraRequest(job,house,tile)}catch(e){if(e.issue===16)return;throw e}
      feedback("homeReport","Captures JPEG cada 3 segons.");
      while(isLive(job)&&performance.now()<Math.min(job.deadline,next))await delay(100);
    }
  }finally{job.canvas.width=job.canvas.height=0}
}
