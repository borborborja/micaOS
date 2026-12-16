// Public metadata is read only when opening Casa or verifying a save.
// Credentials never enter the catalogue, local collection or AI tools.
let previousHome=null;
const houseDemo=()=>!!device?.demo && !service.library;
const canChange=id=>/^(light|switch|fan|input_boolean)\./.test(id);
const cameraTile=id=>id.startsWith("camera.");
const entityID=id=>/^(light|switch|fan|input_boolean|sensor|binary_sensor|camera)\.[a-z0-9][a-z0-9_]*$/.test(id) &&
  id.length<=72 && !id.includes("__") && !id.endsWith("_");
function homeEndpoint(input) {
  const match=input.trim().toLowerCase().match(/^(https?):\/\/([a-z0-9.-]{1,80})(?::([1-9]\d{0,4}))?\/?$/);
  const bad=()=>new Error("Escriu l’adreça completa del servidor, amb https:// i sense cap ruta.");
  if(!match)throw bad();
  const [,scheme,host,rawPort]=match,tls=scheme==="https";
  const port=rawPort?Number(rawPort):tls?443:80;
  if(port>65535 || host.split(".").some(x=>!x || x.length>63 || x.startsWith("-") || x.endsWith("-")))throw bad();
  const octets=host.split(".");
  const ip=octets.length===4 && octets.every(x=>/^(0|[1-9]\d{0,2})$/.test(x) && +x<=255);
  if(!ip && /^[0-9.]+$/.test(host))throw bad();
  const [a,b]=octets.map(Number);
  if(!tls && !(ip && (a===10 || a===192 && b===168 || a===172 && b>=16 && b<=31)))
    throw Error("Per HTTP, fes servir la IP privada del servidor, com ara http://192.168.1.40:8123.");
  return {host,port,tls,url:scheme+"://"+host+((tls&&port===443||!tls&&port===80)?"":":"+port)};
}
function readHome(lines) {
  const bad=()=>new Error("No s’ha pogut verificar Casa. Desbloqueja la Mica i torna-hi.");
  const parts=lines.shift()?.split("|")||[];
  const [op,stamp,bytes,sec,pin,count,ca,port,host]=parts;
  if(parts.length!==9 || op!=="D" || !/^[a-f0-9]{8}$/.test(stamp) || !/^\d{1,4}$/.test(bytes) ||
     +bytes>4096 || ![pin,sec,ca].every(x=>/^[01]$/.test(x)) || !/^[0-6]$/.test(count) || +count!==lines.length)throw bad();
  if(!+count){
    if(+bytes || host || port!=="0" || stamp!=="00000000" || pin!=="0" || ca!=="0")throw bad();
    return null;
  }
  const endpoint=homeEndpoint((+sec?"https":"http")+"://"+host+":"+port);
  const tiles=[];
  for(const line of lines){
    const row=line.split("|"),[,id,name,writable]=row;
    if(row.length!==4 || row[0]!=="E" || !entityID(id) || !label(name,22) ||
        !/^[012]$/.test(writable) || writable==="1"&&!canChange(id) || writable==="2"&&!cameraTile(id) ||
        tiles.some(t=>t.id===id || t.name===name))throw bad();
    tiles.push({id,name,control:writable==="1",still:writable==="2"});
  }
  return {...endpoint,stamp,bytes:+bytes,custom:!!+ca,pin:!!+pin,tiles};
}
function credentials() {
  const raw=$("homeURL").value;
  let same=false;
  try {same=!!previousHome && homeEndpoint(raw).url===previousHome.url}catch(_){}
  const clear=/^\s*http:\/\//i.test(raw);
  $("homeCleartext").hidden=!clear;
  $("homeCertWrap").hidden=clear;
  $("homeKeepWrap").hidden=!same;
  if(!same)$("homeKeep").checked=false;
  $("homeAuth").hidden=same && $("homeKeep").checked;
  if($("homeAuth").hidden || clear)$("homeCA").value="";
  if($("homeAuth").hidden)$("homeToken").value="";
}
function enumerateTiles() {
  const rows=Array.from($("homeTiles").children);
  rows.forEach((card,i)=>{
    card.querySelector(".code").textContent=i===0?"01 · Primera":"0"+(i+1);
    card.querySelector(".earlier").hidden=i===0;
    card.querySelector(".danger").hidden=rows.length===1;
  });
  $("homeCount").textContent=rows.length+" / 6";
  $("homeAdd").disabled=rows.length>=6;
}
function homeTile(tile={}) {
  const parent=$("homeTiles");
  if(parent.children.length>=6)return;
  const row=el("div","card homeTile"),title=el("div","flex"),body=el("div","fields");
  const field=(name,cls,value,placeholder)=>{
    const label=el("label","",name),input=el("input",cls);
    input.value=value||"";input.autocomplete="off";input.placeholder=placeholder;
    input.autocapitalize="off";input.setAttribute("autocorrect","off");input.spellcheck=false;
    label.append(input);body.append(label);
    return input;
  };
  title.append(el("span","code"),
    button("Puja","link earlier",()=>{parent.insertBefore(row,row.previousElementSibling);enumerateTiles()}),
    button("Treu","link danger",()=>{row.remove();enumerateTiles()}));
  const id=field("ID de l’entitat","homeID",tile.id,"light.menjador");
  id.maxLength=72;
  field("Nom al rellotge","homeName",tile.name,"Menjador").maxLength=22;
  const wrap=el("label","switch","Permet encendre i apagar"),toggle=el("input","homeControl");
  toggle.type="checkbox";toggle.checked=!!tile.control;wrap.append(toggle);
  const snapshots=el("label","switch","Només captures cada 3 s"),still=el("input","homeStill");
  still.type="checkbox";still.checked=!!tile.still;snapshots.append(still);
  const hint=el("div","homeTarget","Només lectura");
  const update=()=>{
    const current=id.value.trim(),available=canChange(current),camera=cameraTile(current);
    if(!camera)still.checked=false;
    snapshots.hidden=!camera;
    hint.textContent=!camera?"Només lectura":still.checked?
      "Captures JPEG sense àudio. S’atura als 45 s.":
      "Vídeo MJPEG sense àudio. Si cal, es faran captures. S’atura als 45 s.";
    if(!available)toggle.checked=false;
    wrap.hidden=!available;hint.hidden=available;
  };
  id.oninput=()=>{toggle.checked=still.checked=false;update()};
  still.onchange=update;
  row.append(title,body,wrap,snapshots,hint);parent.append(row);
  update();enumerateTiles();
  return id;
}
function clearHomeSecrets() {
  $("homeToken").value=$("homeCA").value="";
  $("homeRisk").checked=false;
}
function closeHome() {
  previousHome=null;
  clearHomeSecrets();
  $("homeEditor").hidden=true;$("programList").hidden=false;
  $("homeURL").value="";
  $("homeTiles").replaceChildren();
  $("homeError").hidden=true;
  $("sync").disabled=busy||!online;
}
function showHome(profile) {
  closeHome();
  const demo=houseDemo();
  previousHome=profile;
  $("homeEditor").hidden=false;$("programList").hidden=true;
  $("sync").disabled=true;
  $("homeDemo").hidden=!demo;$("homeServer").hidden=$("homePrivacy").hidden=demo;
  $("homePin").checked=profile?profile.pin:demo;
  $("homeURL").value=profile?.url||(demo?"https://mica.invalid":"");
  $("homeKeep").checked=!!profile;
  $("homeIcon").replaceChildren(tile(programs.find(x=>x.id==="casa")));
  $("homeOrigin").textContent=demo?"Simulador · Connexió local":profile?profile.host+" · "+format(profile.bytes):"Connexió directa per Wi-Fi";
  for(const d of $("homeEditor").querySelectorAll("details"))d.open=false;
  const example=[
    {id:"light.menjador",name:"Menjador",control:true},
    {id:"sensor.cuina",name:"Cuina"},
    {id:"switch.taula",name:"Escriptori",control:true},
    {id:"camera.entrada",name:"Entrada"}
  ];
  if(demo && service.cameraFirst)example.unshift(example.pop());
  for(const entry of profile?.tiles||(demo?example:[{}]))homeTile(entry);
  credentials();service.reveal?.();
  $("homeEditor").scrollIntoView({block:"nearest"});
}
async function configureHome() {
  if(busy || !online || removed)return;
  setBusy(true);report("Consultant Casa…");
  try{
    const profile=await requestStudio("D");
    if(!removed && online && active && tab==="apps"){report("");showHome(profile)}
  }catch(e){report(e.message,true)}
  finally{setBusy(false)}
}
function collectHome() {
  const endpoint=homeEndpoint($("homeURL").value),demo=houseDemo();
  const pin=$("homePin").checked;
  if(!endpoint.tls && !$("homeRisk").checked)throw Error("Tria HTTPS o confirma que acceptes el risc d’HTTP.");
  const reuse=$("homeKeep").checked && previousHome?.url===endpoint.url;
  const token=reuse?"="+previousHome.stamp:demo?"eyJhbGciOi.IsolatedTestOnly.abcdefgh1234567890":$("homeToken").value.trim();
  if(!reuse && (!/^[\w-]+\.[\w-]+\.[\w-]+$/.test(token) || token.length<32 || token.length>768))
    throw Error("Enganxa el testimoni complet de Home Assistant. No hi afegeixis «Bearer».");
  let cert=reuse||!endpoint.tls||demo?"":$("homeCA").value.trim().replace(/\r\n/g,"\n");
  if(cert) {
    cert+="\n";
    if(!/^-----BEGIN CERTIFICATE-----\n[a-zA-Z0-9+/=\n]{120,}\n-----END CERTIFICATE-----\n$/.test(cert) ||
       cert.length>2450)throw Error("Revisa el certificat de la CA. Cal un únic certificat PEM de fins a 2.450 bytes.");
  }
  const tiles=[];
  for(const row of $("homeTiles").children) {
    const id=row.querySelector(".homeID").value.trim(),name=trimName(row.querySelector(".homeName").value);
    const control=canChange(id)&&row.querySelector(".homeControl").checked;
    const still=cameraTile(id)&&row.querySelector(".homeStill").checked;
    if(!entityID(id))throw Error("Revisa l’ID de l’entitat "+(tiles.length+1)+". Admet light, switch, fan, input_boolean, sensor, binary_sensor i camera.");
    if(!label(name,22) || /[{}]/.test(name))throw Error("Escriu un nom breu per a l’entitat "+(tiles.length+1)+". Tens fins a 22 bytes, els accents n’ocupen més d’un.");
    if(tiles.some(x=>x.id===id||x.name===name))throw Error("Tria un nom i un ID diferents per a cada entitat.");
    tiles.push({id,name,control,still});
  }
  if(!tiles.length || tiles.length>6)throw Error("Tria entre una i sis entitats.");
  const fields=["MHA1",+pin,+endpoint.tls,endpoint.host,endpoint.port,tiles.length,
    ...tiles.flatMap(t=>[t.id,t.name,t.still?2:+t.control]),token,""];
  const bytes=enc.encode(fields.join("\n")+cert);
  if(bytes.length>4096)throw Error("La configuració supera els 4.096 bytes. Redueix el nombre d’entitats.");
  const expected={...endpoint,pin,tiles,custom:reuse?previousHome.custom:!!cert,stamp:reuse?null:crc(bytes)};
  return {bytes,expected};
}
function matchesHome(got,want) {
  return got && want && (!want.stamp || got.stamp===want.stamp) &&
    got.url===want.url && got.pin===want.pin && got.custom===want.custom &&
    JSON.stringify(got.tiles)===JSON.stringify(want.tiles);
}
function setupCasa() {
  $("homeExit").onclick=()=>{closeHome();report("");service.reveal?.()};
  $("homeAdd").onclick=()=>homeTile()?.focus();
  $("homeKeep").onchange=credentials;
  $("homeURL").oninput=()=>{clearHomeSecrets();credentials()};
  $("homeSave").onclick=async()=>{
    if(busy || removed || !online)return;
    const error=$("homeError");error.hidden=true;
    try {
      const {bytes,expected}=collectHome();
      clearHomeSecrets();
      try{await transact("H","",bytes,expected)}
      finally{bytes.fill(0)}
    }catch(e){error.textContent=e.message;error.hidden=false;error.scrollIntoView({block:"nearest"})}
  };
}
