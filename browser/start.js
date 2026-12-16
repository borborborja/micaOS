function updateOverview(){
  const h=currentHome();
  $("helloHome").textContent=h?h.tiles.length+" entitats · "+h.tiles.filter(t=>cameraTile(t.id)).length+" càmeres":"Tria què vols veure i controlar";
  const n=Array.from({length:8},(_,i)=>record(g,i)).filter(Boolean).length;
  $("helloPet").textContent=record(g,8)?settings().name+" · "+n+" apps":"Crea la teva mascota píxel";
}
function showTab(next,sub,physical=physicalStudio){
  if(usb||btBusy()||profileBusy&&next!=="start"||studio?.busy||houseBusy){
    notify("Acaba o cancel·la el canvi en curs abans de sortir.",true);return;
  }
  if(tab==="ble"&&next!=="ble")disableWrist();
  if(tab==="studio"&&next!=="studio")studio?.visible(false);
  if(tab==="profile"&&next!=="profile"){wipePass();importing=""}
  if(next==="studio"&&g.shopPage()>=0)go(20);
  if(next==="home"&&g.shopPage()>=0&&g.webHomePage()<0)go(20);
  tab=next;
  for(const item of all("#pages>[data-page]"))item.hidden=item.dataset.page!==next;
  for(const b of all("nav button,.profileButton")){
    if(b.dataset.tab===next)b.setAttribute("aria-current","page");
    else b.removeAttribute("aria-current");
  }
  if(tab==="studio")openStudio(sub,physical);
  if(tab==="home")displayHouse();
  if(tab==="profile")profileView();
  if(tab==="start")updateOverview();
  if(tab==="settings"&&!prefsDirty){loadSettings();feedback("settingsInfo")}
  if(tab==="transfer")transferOptions();
  if(tab==="ble"&&radio?.verified)transferOptions("bt-");
  if(tab==="voice"||tab==="transfer"||tab==="ble")refreshBridge();
  if(matchMedia("(max-width:880px)").matches)$("work").scrollIntoView({block:"start"});
  else if(scrollY>60)window.scrollTo({top:0});
}
function suspend(){
  if(!g)return;
  disableWrist();if(call)endCall();
  cancelMedia();g.pointer(0,0,0);g.cancelButtons();
  if(profileKey&&activeChanges()&&!profileBusy&&!conflict)saveNow().catch(e=>notify(e.message,true));
}
const [guest,state,vaultInfo]=await Promise.all([
  createSimulator(program,localTime(0),true),api("/state"),vault("status").catch(e=>({error:e.message}))
]);
revision=vaultInfo.revision||"";vaultDamaged=vaultInfo.damaged===true;
setupSettings();setupControls();setupVoice();setupHome();setupProfiles();setupTransfer();
installGuest(guest);showState(state);setupBluetooth();profileLabel();
if(vaultInfo.error)feedback("profileReport",vaultInfo.error,true);
for(const button of all("[data-tab]"))button.onclick=()=>showTab(button.dataset.tab,button.dataset.sub);
showTab("start");
window.scrollTo({top:0});
window.addEventListener("pagehide",()=>{suspend();disconnectBLE();if(usb)closeUSB()});
window.addEventListener("pageshow",e=>{if(e.persisted)location.reload()});
window.addEventListener("blur",()=>{if(call?.mic)endCall()});
window.addEventListener("focus",()=>{if(!document.hidden&&!usb)refreshBridge()});
document.addEventListener("visibilitychange",()=>{
  if(document.hidden)suspend();
  else{g.webSync(localTime(settings().zone));clockAt=performance.now();prev=0;refreshBridge()}
});
window.addEventListener("beforeunload",event=>{
  if(usb||btBusy()||studio?.busy||saveWork||activeChanges()||prefsDirty||houseBusy||houseDirty){
    event.preventDefault();event.returnValue=true;
  }
});
setInterval(()=>{
  if(!document.hidden&&!voiceBusy&&!usb&&!call&&bridgeState.running)refreshBridge();
},14000);
requestAnimationFrame(renderLoop);
