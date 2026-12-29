// The AP owns one session and one watch. Dashboard links filter the same
// settings form so navigating never sends a partial edit or drops a password.
const panelRepo=MicaRepositories.create(false);
const desk=MicaDesk.mount(key=>panelTab(key));
const cards={appearance:"appearanceCard",display:"displayCard",buttons:"buttonsCard",alarm:"clockCard",
  weather:"weatherCard",wifi:"wifiCard",voice:"voiceCard"};
const workshopFor={catalogue:"store",workshop:"pets",arrange:"arrange",apps:"apps",menu:"menu"};
let formDirty=false,route="start";
const lockLabel=()=>!info.screenPin?"Sense PIN ni patró":info.lockMinutes===0?"Bloqueig immediat":
  info.lockMinutes?"Bloqueig després de "+info.lockMinutes+" min":"Bloqueig activat";
function buildName(){return info.version+(info.beta?" · beta "+info.beta:"")}
function studioSection(which){
  const area={store:"catalogue",designs:"workshop",pets:"workshop",wifi:"wifi",menu:"arrange",backup:"backup"}[which]||which;
  $("apHeading").textContent=which==="backup"?"Còpies automàtiques":MicaDesk.sectionName[area]||"Taller";
}
function panelTab(name,which){
  if(info && (active||studio?.busy))return;
  if(Object.hasOwn(workshopFor,name)){which=workshopFor[name];name="studio"}
  const target=name==="settings"||Object.hasOwn(cards,name)?"profile":
    name==="update"?"updatePage":name==="diagnosis"?"system":name;
  if(!$(target)?.hasAttribute("data-ap"))return;
  if(info&&target!=="studio"&&(studio?.dirtyBackup||studio?.dirtyTasks)&&
      !confirm("Descarta els canvis que encara no has desat al rellotge?"))return;
  route=name;
  for(const area of document.querySelectorAll("[data-ap]"))area.hidden=area.id!==target;
  $("apTitle").hidden=target==="start";
  $("apHeading").textContent=MicaDesk.sectionName[name]||"";
  desk.current(name==="alarm"||name==="agenda"?"agenda":name==="voice"?"voice":name==="notes"?"notes":
    name==="settings"||name==="system"?"settings":"start");
  if(target==="profile"){
    const all=name==="settings";
    form.classList.toggle("single",!all&&$(cards[name]).querySelector("h2")?.textContent===$("apHeading").textContent);
    $("allSettings").hidden=!all;
    for(const [key,id] of Object.entries(cards))$(id).hidden=!all&&key!==name;
  }
  if(target!=="notes")audio.pause();
  if(target==="studio")enterWorkshop(which);else studio?.visible(false);
  if(target==="system"&&info)systemHealth();
  if(target!=="backup")panelCopy.reset();
  show("");
  window.scrollTo(0,0);
  if(info&&target!=="start")$("apHeading").focus({preventScroll:true});
}
function screenTip(){
  const economy=field("economy").checked,ambient=field("aod").checked;
  $("idleHelp").textContent=economy?"Amb l’estalvi de bateria, la pantalla queda apagada.":
    ambient?"En repòs, l’hora continua visible amb poca brillantor.":"En repòs, la pantalla queda completament apagada.";
  $("orderNote").textContent=[
    "La Mica obre el Wi-Fi quan el necessita. Estalvia bateria.",
    "Primer provarà el mòbil vinculat. Si no el troba, buscarà una xarxa coneguda i tornarà al Bluetooth quan el recuperi.",
    "Provarà primer les xarxes desades. El Bluetooth es pot mantenir per a les notificacions."
  ][field("order").selectedIndex]||"";
  $("orderNote").hidden=$("orderLine").hidden;
}
function markForm(){formDirty=true;$("saveHint").hidden=false;screenTip()}
function savedForm(){formDirty=false;$("saveHint").hidden=true;screenTip()}
function syncBoard(){
  const build=buildName(),enabled=!!info.screenPin;
  $("device").textContent=info.name;
  $("build").textContent="Punt d’accés";
  desk.state(info.sample?"Mostra local":"Wi-Fi local",info.name,"Els canvis es desen al rellotge. La xarxa es tanca després de cinc minuts sense activitat.",!info.sample);
  $("pkMeta").textContent="micaOS "+build;
  desk.label("update","Instal·lada "+build+" · Fitxer .mica");
  desk.label("display",info.economy?"Pantalla apagada · Estalvi":info.aod?"Hora atenuada en repòs":"Pantalla apagada en repòs");
  desk.label("lock",lockLabel());
  desk.label("appearance",info.name+" · "+(["English","Castellano","Català","Italiano"][info.lang]||"Esfera i color"));
  if(info.wireless)desk.label("wifi",info.wireless.rows.length+" de 5 xarxes · "+(["Quan calgui","Bluetooth primer","Wi-Fi primer"][info.order]||"Configura-les"));
  desk.label("alarm",info.daily?"Alarma diària · "+String(Math.floor(info.alarm/60)).padStart(2,"0")+":"+String(info.alarm%60).padStart(2,"0"):"Zona horària i alarma diària");
  $("lockState").textContent=enabled?"Bloqueig activat":"Sense PIN ni patró";
  $("lockTime").textContent=enabled?lockLabel():"Tria el mètode directament al canell.";
  $("updateVersion").textContent="Versió actual · "+build;
  $("apBetaPackage").hidden=!info.beta;
  $("package").accept=info.beta?".mica,.micabeta":".mica";
  $("nodeState").textContent=info.node?"Node OpenClaw vinculat.":"";
  $("raiseLine").hidden=!("raise" in info);
  $("coverLine").hidden=!("cover" in info);
  $("raiseNote").textContent=info.sensor===false?"No s’ha detectat el sensor de moviment.":"";
  $("orderLine").hidden=!("order" in info);
  $("apFiles").hidden=$("copyZIP").hidden=!info.archive||!!info.sample;
  apAgenda.refresh();
}
function clearBoard(){
  desk.state("Wi-Fi local","El teu rellotge","",false);
  for(const id of ["pkMeta","lockState","lockTime","raiseNote","orderNote","nodeState","updateVersion"])$(id).textContent="";
  for(const k of ["appearance","update","display","lock","wifi","alarm"])desk.label(k,"");
  formDirty=false;panelCopy.reset();apAgenda.reset();clearBackup();
  // Do not keep names from the previous watch in the drop-down lists.
  MicaButtons.show(field,{face:0,shortcut:0,triple:0,hold:0},[],[]);
}
function reportState(){
  run($("saveReport"),async()=>{
    let log;
    if(info.diagnosis){
      const bytes=new Uint8Array(await (await api("/diagnostics")).arrayBuffer());
      if(!info)return;
      log=MicaReport.parse(bytes);
    }
    download(MicaReport.report("hotspot",info,log),"Mica-estat.json");
    show(log?"Informe preparat · "+log.events.length+" esdeveniments.":"Informe d’estat preparat.");
  });
}
let archiveJob=null;
function clearBackup(){
  archiveJob=null;
  $("apStopCopy").hidden=$("apBackupProgress").hidden=true;
  $("apBackupProgress").textContent="";
}
$("apStopCopy").onclick=()=>{
  if(archiveJob)archiveJob.stop=true;
  $("apStopCopy").hidden=true;
  $("apBackupProgress").textContent="Aturant la transferència…";
};
async function useArchive(task){
  if(!info?.archive||info.sample)throw Error("La còpia amb fitxers necessita el punt d’accés d’una Mica actualitzada.");
  if(!await sameSession())throw Error("La sessió ha caducat.");
  const token=archiveJob={session:info.session,stop:false};
  const report=$("apBackupProgress");
  report.hidden=$("apStopCopy").hidden=false;
  $("apFiles").scrollIntoView({block:"start"});
  const client=MicaWire.session("panel",async bytes=>{
    if(archiveJob!==token||info?.session!==token.session)throw Error("S’ha tancat la sessió.");
    return new Uint8Array(await (await api("/backup",bytes)).arrayBuffer());
  },s=>{if(archiveJob===token&&!token.stop)report.textContent=s},()=>archiveJob!==token||token.stop);
  try{return await task(client)}
  finally{
    await client.close();
    if(archiveJob===token)clearBackup();
  }
}
const panelCopy=MicaSettingsCopy.panel($("panelCopy"),{
  state:()=>info,download,
  archive:MicaArchive,
  async collect(){
    let files;
    await run($("copyZIP"),async()=>{
      const {entries}=await useArchive(client=>client.collect(true));
      files=entries;
    },true);
    return files;
  },
  description:"Desa els ajustos actuals de la Mica en un JSON compatible amb Pocket. Els canvis pendents no s’hi inclouen.",
  confirm:"Vols aplicar els ajustos seleccionats a aquesta Mica? Es conservaran els altres valors.",
  action:"Restaura a la Mica",success:"Configuració recuperada i comprovada.",
  async restore(data,files){
    if(formDirty||known.dirty)throw Error("Desa els canvis pendents a Ajustos abans de restaurar.");
    await run($("copyRestore"),async()=>{
      if(files.size)await useArchive(client=>client.restore({},files));
      if(Object.keys(data).length)await api("/settings",JSON.stringify(data));
      const fresh=await (await api("/state")).json();
      if(!info||fresh.session!==info.session)throw Error("La sessió ha canviat.");
      info=fresh;load();
      if(!Object.entries(data).every(([k,v])=>info[k]===v))throw Error("Revisa els valors al rellotge. No s’han pogut comprovar tots els canvis.");
    },true);
  }
});
$("pkBack").onclick=()=>panelTab("start");
$("saveReport").onclick=reportState;
$("pkActions").append(MicaDesk.button("Configura la Mica",()=>panelTab("settings")));
for(const b of document.querySelectorAll("[data-link]"))b.onclick=()=>panelTab(b.dataset.link);
for(const key of ["notifications","diagnosis","backup","update","lock"]){
  const copy=desk.rows.get(key).cloneNode(true);
  copy.onclick=()=>panelTab(key);
  copy.removeAttribute("data-action");
  if(key==="diagnosis")copy.dataset.tab="system";
  $("settingsLinks").append(copy);
}
form.addEventListener("input",markForm);
form.addEventListener("change",markForm);
form.addEventListener("invalid",e=>{
  if(e.target.closest("article")?.hidden)panelTab("settings");
},true);
