// Dashboard for the standalone file, the installer and the loopback client.
// A real device and the simulator are always independent destinations.
const remoteRepos=hostedDesk&&location.protocol!=="file:";
const webRepositories=MicaRepositories.create(remoteRepos);
const dashboard=MicaDesk.mount(webAction);
const studioActions={catalogue:"store",workshop:"pets",arrange:"arrange",apps:"apps"};
const prefsAreas=["display","appearance","weather","alarm","buttons","wifi"];
let webReady=false,notebookIntent=false;
function webShop(physical){
  return {catalogue:webRepositories,web:{name:"Mica Web",offline:!remoteRepos,virtual:!physical,
    section(t){
      $("wifiPriority").hidden=!physical||t!=="wifi";
      const key={store:"catalogue",designs:"workshop",pets:"workshop",keys:"buttons"}[t]||t;
      $("studioHeading").textContent=webText(t==="backup"?"Còpies automàtiques":MicaDesk.sectionName[key]||"Taller");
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
  const wrist=!!activeWatch();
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
  const dev=activeWatch(),serial=!!serialPeer,bt=!!dev?.ble;
  refreshCable();
  $("bleKeepBox").hidden=!dev;
  $("keepWeb").checked=!!dev?.keep;
  $("keepHint").textContent=webText(dev?.keep?
    "Mica Web manté la connexió mentre la pestanya està oberta. El sistema pot suspendre-la.":
    "Desconnexió al cap de 10 minuts sense activitat. Aquesta opció només s’aplica a la connexió actual.");
  if(dev){
    dashboard.state(modeOf(dev),dev.appearance.name,webText("Estàs gestionant el rellotge físic. Confirma els canvis al canell."),true);
    $("pkMeta").textContent=cableState(dev);
    dashboard.label("wifi",webText(dev.info.wifi==="1"?"Xarxes conegudes · Gestiona la llista":"Afegeix la primera xarxa"));
  }else{
    const help=hasSerial()&&hasBluetooth()?"Utilitza el cable USB o el Bluetooth. No necessites el mòbil.":
      hasSerial()?"Utilitza un cable USB de dades. Aquest navegador no ofereix Bluetooth.":
      hasBluetooth()?"Tria Bluetooth i comprova el PIN al canell. Per USB, obre Chrome o Edge en un ordinador.":
      "Obre el panell Wi-Fi del rellotge o utilitza Chrome o Edge en un ordinador.";
    dashboard.state(webText("Sense connexió"),webText("Connecta la Mica"),webText(help),false);
    const included=$("fwIncluded");
    $("pkMeta").textContent=included?.dataset.beta?"micaOS · beta "+included.dataset.beta+" inclosa":
      "micaOS "+$("version").textContent;
    dashboard.label("wifi",webText("Prepara xarxes o obre el panell Wi-Fi"));
  }
  $("transports").dataset.preferred=dev?(serial?"usb":"ble"):hasBluetooth()?"ble":hasSerial()?"usb":"wifi";
  $("bleLink").textContent=dev?modeOf(dev):webText("Connecta");
  $("connectDevice").title=dev?dev.appearance.name+" · "+modeOf(dev):webText("Connexions");
  const glyph=serial?"#i-usb":bt||hasBluetooth()?"#i-ble":hasSerial()?"#i-usb":"#i-wifi";
  for(const id of ["connectDevice","toWrist"])$(id).querySelector("use").setAttribute("href",glyph);
  $("linkTarget").textContent=dev?webText("Rellotge físic")+" · "+modeOf(dev):webText("Ajustos i contingut del rellotge virtual");
  $("endSession").hidden=!dev;
  $("endSession").disabled=!!usb||btBusy()||linkBusy||!!studio?.busy;
  $("endSession").textContent=dev?webText("Desconnecta")+" "+modeOf(dev):"";
  $("agendaLink").textContent=webText(bt?"Connectada per Bluetooth. En sincronitzar, comprova la llista de cites que s’enviaran.":
    "Prepara les cites aquí. Per passar-les al canell utilitza Bluetooth o importa un fitxer .ics al panell Wi-Fi.");
  $("webBuild").textContent=dev?"Mica · "+dev.info.version:"Mica Web · "+$("version").textContent;
  $("webBuildNote").textContent=dev?webText("Connexió verificada")+" · "+modeOf(dev):webText("Connecta la Mica per comprovar la versió del rellotge.");
  $("webNotes").textContent=webText(bt?"Mostra les notes per Bluetooth":"Connecta per Bluetooth");
  $("webNotes").hidden=serial||!hasBluetooth();
  $("cableNotes").hidden=bt||!hasSerial();
  $("webLogs").textContent=webText(serial?"Desa l’estat per USB":bt?"Desa l’informe del rellotge":"Connecta per Bluetooth");
  $("webLogs").hidden=!dev&&!hasBluetooth();
  $("webLogsCable").hidden=!!dev||!hasSerial();
  $("webLogs").disabled=$("webLogsCable").disabled=!!usb||btBusy()||linkBusy;
  $("webHealth").replaceChildren();
  const add=(a,b)=>$("webHealth").append(node("dt",webText(a)),node("dd",webText(b)));
  add("Bluetooth",bt?"Connectat":hasBluetooth()?"Sense connexió":"No disponible");
  add("USB",serial?"Connectat":hasSerial()?"Sense connexió":"No disponible");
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
  else if(next==="transfer")$("usbConnected").after($("bleKeepBox"));
  else $("blePrefs").parentElement.before($("bleKeepBox"));
  show("transports",start||connected);
  show("pkBack",!start&&!["paper","agenda"].includes(next));
  dashboard.current(next==="paper"?"notes":next==="profile"||next==="watchPrefs"?"settings":
    ["agenda","voice","notes","settings"].includes(next)?next:"start");
  if(next!=="ble"&&next!=="notes")notebookIntent=false;
  if(next!=="diagnosis")feedback("webReport");
  if(next!=="update"&&next!=="ble")upgradeView.reset();
  if(next==="settings"){
    $("settingsHeading").after($("webSettingsLinks"));
    // Keep pending edits visible before applying the shared profile form.
    const filter=!prefsDirty&&prefsAreas.includes(sub)?sub:"";
    $("settingsHeading").textContent=webText(MicaDesk.sectionName[filter]||"Ajustos");
    show("webSettingsLinks",!sub&&!prefsDirty);
    show("settingsPanel",sub==="wifi");
    show("showVirtualSettings",!!filter);
    $("settingsDevice").onclick=()=>showTab("watchPrefs",sub);
    for(const field of all("#preferences [data-area]")){
      field.hidden=!!filter&&field.dataset.area!==filter;
      if(field.tagName==="DETAILS"&&field.dataset.area===sub)field.open=true;
    }
  }else if(next==="watchPrefs"){
    $("physicalTitle").after($("webSettingsLinks"));
    show("webSettingsLinks",!sub);
  }
  refreshManager();
  manageTransfers(next,sub);
}
function setupManager(){
  const {button}=MicaDesk;
  $("webInstaller").href=$("installer").href;
  if(hostedDesk){
    const brand=document.querySelector("header .brand");
    const home=document.createElement("a");
    home.className="brand";home.href=siteQuery?siteLanguage+".html":"index.html";
    home.title="Torna a micaOS";
    const image=document.createElement("img");
    image.alt="";image.width=38;image.height=38;image.src="mica.svg";
    home.append(image,brand.querySelector("strong"));brand.replaceWith(home);
  }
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
    if(!$("fwIncluded")&&(radio||usb||serialPeer)){e.preventDefault();feedback("watchNotice","Desconnecta la Mica de Mica Web abans d’obrir l’instal·lador.",true)}
  };
  $("connectDevice").onclick=()=>showTab(serialPeer?"transfer":radio||hasBluetooth()?"ble":hasSerial()?"transfer":"access");
  $("pkNav").querySelector('[data-tab="settings"]').onclick=()=>showTab(activeWatch()?"watchPrefs":"settings");
  $("voicePets").onclick=()=>webAction("workshop");
  const assistant=MicaDesk.row("voice","pk-chat","","Assistent i veu","Configura les respostes i les mascotes",()=>webAction("voice"));
  assistant.removeAttribute("data-action");assistant.id="webAssistant";
  $("pkBelow").querySelector(".pk-group").append(assistant);
  const stop=button("Desconnecta",()=>serialPeer?leaveCable():$("disconnectBLE").click(),"pk-secondary");
  stop.id="endSession";$("pkHero").append(stop);
  const target=node("p","","small");target.id="linkTarget";
  $("pkSections").prepend(target);
  $("webNotes").onclick=()=>{notebookIntent=!radio?.verified;fromWrist()};
  $("keepWeb").onchange=()=>{
    const dev=activeWatch();
    if(!dev)return;
    dev.keep=$("keepWeb").checked;dev.ble?nextIdle(dev):idleCable(dev);refreshManager();
  };
  $("webOpenAudio").onclick=()=>{feedback("audioProblem");$("fileOpen").click()};
  $("webScreen").onclick=()=>webAction("display");
  $("webBackupAuto").onclick=()=>{
    if(activeWatch())showTab("studio","backup",true);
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
  const simulator=button("Ajustos del rellotge virtual",()=>showTab("settings"),"pk-secondary");
  simulator.id="virtualSettings";
  $("webSettingsLinks").append(simulator);
  $("tryApps").onclick=()=>webAction("catalogue");
  $("tryPets").onclick=()=>showTab("studio","pets",false);
  $("tryDesigns").onclick=()=>showTab("studio","designs",false);
  $("pkBelow").append(button("Mostra el rellotge virtual",()=>bringWatch(),"pk-secondary view-watch"));
  $("stage").prepend(button("Torna a la gestió",()=>$("toolbox").scrollIntoView({block:"start"}),"pk-back view-watch"));
  $("stage").querySelector(".stageLine").prepend(node("span","Rellotge virtual","previewTitle"));
  setupCable();setupCableNotes();
  setupTransfers();
  upgradeView.setup();
  webReady=true;
}
