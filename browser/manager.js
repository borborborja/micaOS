// Dashboard for the standalone file, the installer and the loopback client.
// A real device and the simulator are always independent destinations.
const remoteRepos=direct&&!$("embeddedControl")&&["file:","https:"].includes(location.protocol);
const webRepositories=MicaRepositories.create(remoteRepos);
const dashboard=MicaDesk.mount(webAction);
const studioActions={catalogue:"store",workshop:"pets",arrange:"arrange",apps:"apps"};
const prefsAreas=["display","appearance","weather","alarm","buttons","wifi"];
let webReady=false,notebookIntent=false;
function webShop(physical){
  return {catalogue:webRepositories,web:{name:"Mica Web",offline:!remoteRepos,virtual:!physical,
    section(t){
      const key={store:"catalogue",designs:"workshop",pets:"workshop",keys:"buttons"}[t]||t;
      $("studioHeading").textContent=t==="backup"?"Còpies automàtiques":MicaDesk.sectionName[key]||"Taller";
    }
  }};
}
function fromWrist(){
  if(!radio?.verified)return showTab("ble");
  showTab("ble");
  if(tab!=="ble")return;
  $("watchFiles").open=true;
  $("watchFiles").scrollIntoView({block:"start"});
  $("listFiles").click();
}
function webAction(key){
  const wrist=!!radio?.verified;
  if(Object.hasOwn(studioActions,key)){
    if(key==="arrange"&&wristDraft&&!wrist)return showTab("ble");
    return showTab("studio",studioActions[key],wrist);
  }
  if(key==="wifi"&&wrist)return showTab("studio","wifi",true);
  if(prefsAreas.includes(key)){
    if(wrist)return showTab("watchPrefs",key);
    return showTab("settings",key);
  }
  showTab(key);
}
function refreshManager(){
  if(!webReady)return;
  const dev=radio?.verified&&!radio.upgradeOnly?radio:null;
  $("bleKeepBox").hidden=!dev;
  $("keepWeb").checked=!!dev?.keep;
  $("keepHint").textContent=dev?.keep?
    "Mica Web manté el Bluetooth mentre la pestanya està oberta. El sistema pot suspendre-la. Per tornar a Pocket, desconnecta la web.":
    "Desconnexió al cap de 10 minuts sense activitat. Aquesta opció només s’aplica a la connexió actual.";
  if(dev){
    const {version,battery,clock}=dev.info;
    dashboard.state("Bluetooth",dev.appearance.name,"Confirma els canvis al canell. La vista prèvia és virtual.",true);
    $("pkMeta").textContent="micaOS "+version+(battery>=0?" · "+battery+" %":"")+(clock==="1"?"":" · Hora pendent");
    dashboard.label("wifi",dev.info.wifi==="1"?"Xarxes conegudes · Gestiona la llista":"Afegeix la primera xarxa");
  }else{
    dashboard.state("Sense connexió","Connecta la Mica","Tria com vols connectar-la o prova els canvis al rellotge virtual.",false);
    const included=$("fwIncluded");
    $("pkMeta").textContent=included?.dataset.beta?"micaOS · beta "+included.dataset.beta+" inclosa":
      "micaOS "+$("version").textContent;
    dashboard.label("wifi","Prepara xarxes o obre el panell Wi-Fi");
  }
  $("webBuild").textContent=dev?"Mica · "+dev.info.version:"Mica Web · "+$("version").textContent;
  $("webBuildNote").textContent=dev?"Connexió Bluetooth verificada.":"Connecta la Mica per comprovar la versió del rellotge.";
  $("webNotes").textContent=dev?"Mostra les notes per Bluetooth":"Connecta per Bluetooth";
  $("webLogs").textContent=dev?"Desa l’informe del rellotge":"Connecta per Bluetooth";
  $("webHealth").replaceChildren();
  const add=(a,b)=>$("webHealth").append(node("dt",a),node("dd",b));
  add("Bluetooth",dev?"Connectat":navigator.bluetooth?"Sense connexió":"No disponible");
  add("USB",navigator.serial?"Admès":"No disponible");
  if(dev){
    add("micaOS",dev.info.version);
    if(dev.info.battery>=0)add("Bateria",dev.info.battery+" %");
    add("Hora",dev.info.clock==="1"?"Configurada":"Pendent");
    add("Wi-Fi",dev.info.wifi==="1"?"Configurada":"Sense xarxes");
    add("Pont",dev.info.ai==="1"?"Vinculat":"Sense vincular");
  }
  linkControls(dev);
  upgradeView.refresh();
}
function managerPage(next,sub){
  if(!webReady)return;
  const start=next==="start",connected=["ble","transfer","access","pocket"].includes(next);
  document.body.dataset.web=next;
  // Reuse the same transport buttons when the user leaves the dashboard.
  if(start)$("pkActions").append($("transports"));
  else $("pkBack").after($("transports"));
  if(start)$("pkBelow").prepend($("bleKeepBox"));
  else $("blePrefs").parentElement.before($("bleKeepBox"));
  show("transports",start||connected);
  show("pkBack",!start&&!["paper","agenda"].includes(next));
  dashboard.current(next==="paper"?"notes":next==="profile"||next==="watchPrefs"?"settings":
    ["agenda","voice","notes","settings"].includes(next)?next:"start");
  if(next!=="ble"&&next!=="notes")notebookIntent=false;
  if(next!=="diagnosis")feedback("webReport");
  if(next!=="update"&&next!=="ble")upgradeView.reset();
  if(next==="settings"){
    // Keep pending edits visible before applying the shared profile form.
    const filter=!prefsDirty&&prefsAreas.includes(sub)?sub:"";
    $("settingsHeading").textContent=MicaDesk.sectionName[filter]||"Ajustos";
    show("webSettingsLinks",!sub&&!prefsDirty);
    show("settingsPanel",sub==="wifi");
    show("showVirtualSettings",!!filter);
    $("settingsDevice").onclick=()=>showTab("watchPrefs",sub);
    for(const field of all("#preferences [data-area]")){
      field.hidden=!!filter&&field.dataset.area!==filter;
      if(field.tagName==="DETAILS"&&field.dataset.area===sub)field.open=true;
    }
  }
  refreshManager();
  manageTransfers(next,sub);
}
function setupManager(){
  const {button}=MicaDesk;
  $("webInstaller").href=$("openUpdate").href;
  if($("fwIncluded")){
    $("installerCard").querySelector("h3").textContent="Primera instal·lació per USB";
    $("installerCard").querySelector("p").textContent="Al mòbil, obre Mica Pocket → Rellotge → Actualització i formatatge → Actualitza per USB. Connecta la Mica amb un cable de dades i tria «Actualitza i conserva les dades».";
    $("webInstaller").textContent="Mica Pocket a F-Droid ↗";
    $("webInstaller").href="https://borborborja.github.io/fdroid/#cat.micaos.android";
    const link=document.createElement("a");
    link.href=$("webInstaller").href;link.rel="noopener noreferrer";link.target="_blank";
    link.textContent="Mica Pocket a F-Droid ↗";
    $("pocketInstall").replaceChildren("A Android, obre ",link," i actualitza la mateixa aplicació. Pocket inclou el firmware de la Mica.");
  }else if(direct&&location.protocol==="file:"&&!$("embeddedControl")){
    $("webInstallNote").textContent="L’enllaç necessita l’instal·lador local al costat de Mica Web. També pots obrir-lo des de la pàgina de micaOS.";
    show("webInstallNote",true);
  }
  $("webInstaller").onclick=e=>{
    if(!$("fwIncluded")&&(radio||usb)){e.preventDefault();notify("Desconnecta la Mica de Mica Web abans d’obrir l’instal·lador.",true)}
  };
  $("webNotes").onclick=()=>{notebookIntent=!radio?.verified;fromWrist()};
  $("keepWeb").onchange=()=>{
    if(!radio?.verified||radio.upgradeOnly)return;
    radio.keep=$("keepWeb").checked;nextIdle(radio);refreshManager();
  };
  $("webOpenAudio").onclick=()=>$("fileOpen").click();
  $("webScreen").onclick=()=>webAction("display");
  $("webBackupAuto").onclick=()=>{
    if(radio?.verified)showTab("studio","backup",true);
    else {
      showTab("transfer");if(tab!=="transfer")return;
      $("usbNetworks").open=true;$("usbBackup").scrollIntoView({block:"start"});
    }
  };
  for(const key of ["notifications","backup","update","diagnosis","lock"]){
    const link=dashboard.rows.get(key).cloneNode(true);
    link.removeAttribute("data-action");link.onclick=()=>webAction(key);
    $("webSettingsLinks").append(link);
  }
  $("webSettingsLinks").append(button("Perfil i preferències del navegador",()=>showTab("profile"),"pk-secondary"));
  $("tryApps").onclick=()=>webAction("catalogue");
  $("tryPets").onclick=()=>showTab("studio","pets",false);
  $("tryDesigns").onclick=()=>showTab("studio","designs",false);
  $("pkBelow").append(button("Mostra el rellotge virtual",()=>bringWatch(),"pk-secondary view-watch"));
  $("stage").prepend(button("Torna a la gestió",()=>$("toolbox").scrollIntoView({block:"start"}),"pk-back view-watch"));
  $("stage").querySelector(".stageLine").prepend(node("span","Rellotge virtual","previewTitle"));
  setupTransfers();
  upgradeView.setup();
  webReady=true;
}
