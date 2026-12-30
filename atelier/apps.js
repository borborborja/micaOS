const accents=["#8bebcc","#ffb36c","#adc8ff","#ff99ac","#cdb2ff"];
const systemApps=["Assistent","Gravadora","Avui","Rellotges","Temps","Bluetooth","Panell web","Òrbita","Música","Ajustos","Calendari"];
function parseApp(bytes) {
  if(MicaDesign.packed(bytes)){
    const info=MicaDesign.info(bytes);
    if(info.kind!=="app")throw Error("Tria una app. Les esferes s’instal·len des de Crea.");
    return info;
  }
  if(!bytes.length || bytes.length>2048 || bytes.includes(0))throw Error("La miniaplicació ha de ser un fitxer de text de fins a 2.048 bytes.");
  const bad=()=>new Error("No s’ha pogut llegir el paquet MICA1. Comprova les pantalles, els botons i els textos.");
  let raw;
  try{raw=text.decode(bytes)}catch(e){throw bad()}
  const lines=raw.replace(/\r\n/g,"\n").replace(/\n$/,"").split("\n");
  const [signature,id,version,tint,title,subtitle,...more]=lines.shift().split("|");
  if(signature!=="MICA1" || !id || !/^[a-z][a-z0-9_]{0,11}$/.test(id) || !/^\d{1,5}$/.test(version) ||
     +version<1 || +version>65535 || !/^[0-4]$/.test(tint) || !label(title,22) || !label(subtitle,30) ||
     more.length || /[{}]/.test(title+subtitle))throw bad();
  if(["casa","pomodoro","tasques"].includes(id) && !builtinApps.includes(raw))
    throw Error(title+" necessita el paquet original del catàleg.");
  let pages=0,buttons=0,icon,highest=0;
  const caption=(s,n)=>label(s,n)&&!/[{}]/.test(s.replace(/\{[abcs]\}/g,""));
  for(const line of lines){
    const row=line.split("|");
    if(row[0]==="S"){
      if(!(row.length===6||row.length===8) || (pages&&!buttons) || ++pages>8 ||
         !/^[a-f0-9]{16}$/i.test(row[1]) || /^0+$/.test(row[1]) || !caption(row[2],24) ||
         !caption(row[3],32) || !/^\d{1,4}$/.test(row[5]) ||
         !(+row[5]?/^[abc]$/.test(row[4]):row[4]==="-"))throw bad();
      if(row.length===8){
        if(!/^\d{1,4}$/.test(row[6])||+row[6]<1||+row[6]>3600||!/^[1-8]$/.test(row[7]))throw bad();
        highest=Math.max(highest,+row[7]);
      }
      buttons=0;if(!icon)icon=row[1];
    }else if(row[0]==="B" && pages && ++buttons<=3 && row.length===3 && label(row[1],18) && !/[{}]/.test(row[1])){
      const ops=row[2].split(" ");
      if(ops.length>12)throw bad();
      ops.forEach((op,i)=>{
        if(/^:[1-8]$/.test(op) && i===ops.length-1)highest=Math.max(highest,+op[1]);
        else if(!/^[abc](?:[=+*<>%/-](?:\d{1,4}|[abc])|\?\d{1,4})$/.test(op) || /^[abc][?%/]0+$/.test(op))throw bad();
      });
    }else throw bad();
  }
  if(!pages || !buttons || highest>pages)throw bad();
  return {id,title,subtitle,tint:+tint,revision:+version,bytes,size:bytes.length,icon,crc:crc(bytes)};
}
function tile(item) {
  const icon=el("canvas");
  icon.width=icon.height=8;
  icon.style.backgroundColor=accents[item.tint]||"#ffb6ac";
  icon.setAttribute("aria-hidden","true");
  const ctx=icon.getContext("2d");ctx.fillStyle="#13201f";
  const bitmap=item.icon||"003c42424a421000";
  for(let i=0;i<8;i++){
    const bits=parseInt(bitmap.slice(i*2,i*2+2),16);
    for(let j=0;j<8;j++)if(bits&(128>>j))ctx.fillRect(j,i,1,1);
  }
  return icon;
}
function row(name,subtitle,caption,art=null) {
  const card=el("div","row"),body=el("div","body"),actions=el("div","actions");
  if(art)card.append(art);
  body.append(el("b","",name));
  if(subtitle)body.append(el("small","",subtitle));
  if(caption)body.append(el("span","code",caption));
  card.append(body,actions);
  const add=(what,act,cls="",disabled=false)=>{
    const b=button(what,cls,act);
    b.disabled=disabled;b.setAttribute("aria-label",what+" · "+name);
    actions.append(b);
  };
  return {card,add};
}
function failedSlot(slot,where) {
  const item=row(slot>=10?"Esfera malmesa · "+(slot-9):slot===8?"Mascota malmesa":"App malmesa · "+(slot+1),"No s’ha pogut verificar el fitxer.","");
  item.add("Retira",()=>discard({slot,crc:"00000000"}),"danger");
  where.append(item.card);
}
function catalogRow(entry,custom=false) {
  const previous=device?.items.find(x=>x.id===entry.id);
  const upgrade=previous && previous.revision<entry.revision;
  const present=previous && !upgrade;
  const older=["pomodoro","tasques"].includes(entry.id)&&/^0\.9\.0-rc(?:\d|1[0-2])$/.test(pairedVersion);
  const full=!previous && device?.items.length>=8;
  const result=row(entry.title,entry.subtitle,"v"+entry.revision+" · "+format(entry.size)+(custom?" · "+entry.crc:""),tile(entry));
  result.add(older?"Cal RC13":present?"Instal·lada":upgrade?"Actualitza":full?"Sense lloc":"Instal·la",()=>transact("A","",entry.bytes),"",
    older || !!present || !!full || !device?.ready);
  if(custom)result.add("Descarta",()=>{imported=null;renderApps()},"link");
  return result.card;
}
function renderApps() {
  const list=$("installed"),browser=$("catalog"),count=device?.items.length||0;
  $("capacity").textContent=device?.ready?count+" / 8":"";
  list.replaceChildren();browser.replaceChildren();
  if(device)for(let i=0;i<8;i++)if(device.damage&(1<<i))failedSlot(i,list);
  if(!count && !list.children.length)
    list.append(el("p","empty",device?.ready?"Encara no hi ha miniaplicacions. Tria’n una al catàleg.":"Aquí veuràs les miniaplicacions instal·lades quan la Mica estigui connectada i disponible."));
  for(const item of device?.items||[]) {
    const source=programs.find(x=>x.crc===item.crc);
    const card=row(item.title,source?.subtitle||(item.graphic?"MICA2 · ":"")+item.id,"v"+item.revision+" · "+format(item.size),tile({...item,icon:source?.icon}));
    if(source?.id==="casa" && item.id==="casa")card.add("Configura",service.configureHome||configureHome);
    if(source?.id==="tasques" && item.id==="tasques")card.add("Gestiona",taskPanel.open);
    const code=source?.id==="tasques"?"T":source?.id==="pomodoro"?"P":"";
    if(code&&source.id===item.id)card.add("Giny a l’inici",()=>stageWidget(code));
    if(service.open)card.add("Obre",()=>service.open(item.slot));
    card.add("Desinstal·la",()=>discard(item),"danger");
    list.append(card.card);
  }
  if(!$("browse").hidden){
    for(const entry of programs)
      if(!device?.items.some(a=>a.id===entry.id && a.revision>=entry.revision))browser.append(catalogRow(entry));
    if(!browser.children.length)browser.append(el("p","tip","Tens totes les apps del catàleg."));
  }
  $("imported").hidden=!imported;
  $("imported").replaceChildren();
  if(imported)$("imported").append(catalogRow(imported,true));
  $("memory").hidden=!device;
  const metrics=$("metrics");
  metrics.replaceChildren();
  if(!device)return;
  for(const [title,bytes] of [
    ["Fitxers disponibles",device.free],["Contingut de les apps",device.items.reduce((sum,a)=>sum+a.size,0)],
    ["Mascotes",device.pets.filter(Boolean).reduce((sum,p)=>sum+p.size,0)],
    ...(!device.demo?[["RAM interna lliure",device.heap],["Mínim des de l’inici",device.minimum],["PSRAM lliure",device.psram]]:[])
  ]) {
    const line=el("div","info");
    line.append(el("span","",title),el("span","code",format(bytes,2)));metrics.append(line);
  }
  if(device.demo)metrics.append(el("p","tip","Espai simulat. A la placa també es mostra la memòria RAM lliure."));
}
const keyField=k=>$("key-"+k);
function renderMenu(){
  $("physicalKeys").hidden=!device?.keys;
  const gestures=Number.isInteger(device?.keys?.swipes);
  $("keyLayout").hidden=!gestures;
  if(gestures)keyField("swipes").selectedIndex=device.keys.swipes;
  const calendar=gestures&&!/^0\.9\.0-rc(?:\d|10)$/.test(pairedVersion);
  if(device?.keys)MicaButtons.show(keyField,device.keys,device.items,[],gestures,calendar);
  const target=$("switches");
  target.replaceChildren();
  const mask=device?.mask||0;
  systemApps.forEach((name,index)=>{
    if(index===10&&!calendar)return;
    const line=el("label","switch");
    line.append(el("span","",name));
    if((1<<index)&415) {
      const field=el("input");
      field.type="checkbox";field.disabled=!device?.ready;field.value=String(index);field.checked=!(mask&(1<<index));
      line.append(field);
    } else line.append(el("span","code","Sempre visible"));
    target.append(line);
  });
  $("applyMenu").disabled=$("restoreMenu").disabled=!device?.ready;
}
function setupApps(){
  $("keySave").onclick=()=>{
    if(!device?.keys)return;
    const values=MicaButtons.read(keyField);
    if(Number.isInteger(device.keys.swipes))values.swipes=keyField("swipes").selectedIndex;
    return transact("B","",enc.encode(JSON.stringify(values)));
  };
  $("fromDisk").onclick=()=>$("appFile").click();
  $("appFile").onchange=async e=>{
    const f=e.target.files[0];e.target.value="";
    if(!f || busy)return;
    try{
      imported=null;
      if(f.size>MicaDesign.maxSource)throw Error("El codi pot ocupar fins a 64 KiB.");
      const bytes=new Uint8Array(await f.arrayBuffer());
      if(text.decode(bytes).trimStart().startsWith("{")){
        if(!removed)importDesign(text.decode(bytes));
        return;
      }
      imported=parseApp(bytes);
      report("Revisa el nom i la versió. Només s’instal·larà quan ho confirmis al canell.");
    }catch(error){report(error.message,true)}
    if(!removed)renderApps();
  };
  $("applyMenu").onclick=()=>{
    let mask=0;
    for(const input of $("switches").querySelectorAll("input"))if(!input.checked)mask|=1<<Number(input.value);
    transact("M",hex(mask,3));
  };
  $("restoreMenu").onclick=()=>transact("M","000");
}
