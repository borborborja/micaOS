function updateOverview(){
  const h=currentHome();
  $("pkHouse").title=h?h.tiles.length+" entitats · "+h.tiles.filter(t=>cameraTile(t.id)).length+" càmeres":"Home Assistant i càmeres";
  refreshManager();
  const n=Array.from({length:8},(_,i)=>record(g,i)).filter(Boolean).length;
  $("helloPet").textContent=record(g,8)?settings().name+" · "+n+" apps":"Crea la teva mascota píxel";
}
function showTab(next,sub,physical=physicalStudio){
  if(usb||btBusy()||profileBusy&&next!=="start"||studio?.busy||houseBusy){
    notify("Acaba o cancel·la el canvi en curs abans de sortir.",true);return;
  }
  if(next==="agenda"&&g.state()&(4096|(1<<19))){notify("Desbloqueja la Mica per obrir l’agenda.");return}
  if(studio?.dirtyTasks && (next!=="studio"||physical!==physicalStudio) &&
     !confirm("Descarta les tasques que encara no has desat a la Mica?"))return;
  if(studio?.dirtyBackup && (next!=="studio"||physical!==physicalStudio) &&
     !confirm("Descarta els canvis de les còpies que encara no has desat a la Mica?"))return;
  if(studio?.dirtyWifi && (next!=="studio"||physical!==physicalStudio) &&
     !confirm("Descarta els canvis de Wi-Fi que encara no has desat a la Mica?"))return;
  if(next==="studio" && physical!==physicalStudio && studio?.dirtyHome &&
     !confirm("Descarta els canvis de l’inici i canvia de rellotge?"))return;
  if(!mayLeaveDevice(next,sub))return;
  if(["notes","paper"].includes(tab)&&!["notes","paper"].includes(next))clearCableNotes();
  feedback("watchNotice");
  if(tab==="ble"&&next!=="ble"){disableWrist();watchFiles.changedTab()}
  if(tab==="studio"&&next!=="studio")studio?.visible(false);
  if(tab==="paper"&&next!=="paper")paper.close();
  if(tab==="profile"&&next!=="profile"){wipePass();importing=""}
  if(next==="studio"&&g.shopPage()>=0)go(20);
  if(next==="home"&&g.shopPage()>=0&&g.webHomePage()<0)go(20);
  tab=next;
  for(const item of all("#pages>[data-page]"))item.hidden=item.dataset.page!==next;
  const connecting=["ble","transfer","access","pocket"].includes(next);
  $("transports").hidden=!connecting;
  for(const b of all("nav button,.profileButton,#transports button,#connectDevice")){
    if(b.dataset.tab===next||b.dataset.tab==="start"&&["agenda","paper"].includes(next)||b.id==="connectDevice"&&connecting)b.setAttribute("aria-current","page");
    else b.removeAttribute("aria-current");
  }
  managerPage(next,sub);
  if(tab==="studio")openStudio(sub,physical);
  if(tab==="home")displayHouse();
  if(tab==="profile")profileView();
  if(tab==="start")updateOverview();
  if(tab==="agenda")agenda.render();
  if(tab==="settings"&&!prefsDirty){loadSettings();feedback("settingsInfo")}
  if(tab==="transfer")transferOptions();
  if(tab==="ble"&&radio?.verified)transferOptions("bt-");
  if(tab==="voice"||tab==="transfer"||tab==="ble")refreshBridge();
  if(matchMedia("(max-width:880px)").matches&&next==="studio"&&sub==="arrange")
    $("studio").scrollIntoView({block:"start"});
  else window.scrollTo({top:0});
}
function suspend(){
  if(!g)return;
  if(tab==="ble")watchFiles.changedTab();
  notes.stop();audioImport.pause();disableWrist();if(call)endCall();
  cancelMedia();g.pointer(0,0,0);g.cancelButtons();
  if(profileKey&&activeChanges()&&!profileBusy&&!conflict)saveNow().catch(e=>notify(e.message,true));
}
const [guest,state,vaultInfo]=await Promise.all([
  createSimulator(program,localTime(0),true),
  direct?{running:false,saved:{},installer:true}:api("/state"),
  direct?{}:vault("status").catch(e=>({error:e.message}))
]);
revision=vaultInfo.revision||"";vaultDamaged=vaultInfo.damaged===true;
setupSettings();setupControls();setupVoice();notes.setup();paper.setup();audioImport.setup();agenda.setup();setupHome();setupProfiles();setupTransfer();
if(website)putSettings(guest,{...settings(guest),lang:siteLanguage==="es"?1:0});
installGuest(guest);showState(state);setupBluetooth();profileLabel();
if(vaultInfo.error)feedback("profileReport",vaultInfo.error,true);
if(direct)prepareDirect();
for(const button of all("[data-tab]"))button.onclick=()=>showTab(button.dataset.tab,button.dataset.sub);
setupManager();
website?.apply();
$("prepareNetworks").onclick=()=>{
  showTab("settings");
  if(tab!=="settings")return;
  $("wifiOptions").open=true;
  $("wifiOptions").scrollIntoView({block:"start"});
};
$("arrangeHome").onclick=()=>{
  if(wristDraft && !activeWatch())showTab("ble");
  else showTab("studio","arrange",!!activeWatch());
};
function initialPage(){
  const route={"#usb":"transfer","#bluetooth":"ble","#wifi-panel":"access","#update":"update","#backup":"backup","#catalogue":"catalogue"};
  if(location.hash==="#calendari"){showTab("agenda");go(48)}
  else if(location.hash==="#wifi"){showTab("settings");$("wifiOptions").open=true;go(49)}
  else if(location.hash==="#ordena")showTab("studio","arrange",false);
  else if(direct&&Object.hasOwn(route,location.hash))webAction(route[location.hash]);
  else showTab("start");
}
initialPage();
if(direct&&!$("embeddedControl"))window.addEventListener("hashchange",initialPage);
window.addEventListener("pagehide",()=>{suspend();disconnectBLE();disconnectCable();if(usb)closeUSB()});
window.addEventListener("pageshow",e=>{if(e.persisted)location.reload()});
window.addEventListener("blur",()=>{if(notes.recording())notes.stop();if(call?.mic)endCall()});
window.addEventListener("focus",()=>{if(!document.hidden&&!usb)refreshBridge()});
document.addEventListener("visibilitychange",()=>{
  if(document.hidden)suspend();
  else{g.webSync(localTime(settings().zone));clockAt=performance.now();prev=0;refreshBridge()}
});
function preventLoss(event){
  if(notes.dirty()||agenda.dirty()||usb||btBusy()||linkDirty||linkBusy||studio?.busy||studio?.dirtyHome||studio?.dirtyTasks||studio?.dirtyBackup||studio?.dirtyWifi||wristDraft||saveWork||activeChanges()||prefsDirty||houseBusy||houseDirty){
    event.preventDefault();event.returnValue=true;
  }
}
window.addEventListener("beforeunload",preventLoss);
setInterval(()=>{
  if(!document.hidden&&!voiceBusy&&!usb&&!call&&bridgeState.running)refreshBridge();
},14000);
requestAnimationFrame(renderLoop);
