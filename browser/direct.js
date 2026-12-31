// Static Mica Web. No loopback API, account or browser storage. A private
// watch link may be staged in RAM independently from the encrypted profile.
let stagedLink=null,stagedRevision=0;
function dropStagedLink(){
  ++stagedRevision;stagedLink=null;
  $("watchBridge").value="";
  feedback("watchBridgeStatus");
  show("forgetWatchBridge",false);
}
function prepareDirect(){
  const inside=$("embeddedControl")!==null;
  const liveSite=document.querySelector('meta[name="mica-site"]');
  const target=inside?location.pathname:liveSite?(hostedDesk?"install.html"+siteQuery:"index.html"):$("fwIncluded")?"https://borborborja.github.io/micaOS/":
    location.pathname.endsWith("/Pont/Mica-Web.html")?"../Installa-micaOS.html":"Installa-micaOS.html";
  const installer=$("installer");
  $("openUpdate").href=target+"#actualitza";
  installer.href=target;installer.removeAttribute("target");installer.textContent="Torna a l’instal·lador";
  if($("fwIncluded")){
    installer.target="_blank";installer.textContent="Instal·lador general ↗";
    $("openUpdate").textContent="Actualitzacions de la versió general ↗";
  }
  if(inside){
    installer.onclick=e=>{
      e.preventDefault();
      if(usb||serialPeer||btBusy()||studio?.busy||radio){notify("Desconnecta la Mica abans d’obrir l’instal·lador.");return}
      if((activeChanges()||prefsDirty||houseDirty||studio?.dirtyHome||notes.count()||agenda.dirty())&&
          !confirm("Si tornes a l’instal·lador, perdràs els canvis sense desar. Vols continuar?"))return;
      window.removeEventListener("beforeunload",preventLoss);
      history.replaceState(null,"","#install-panel");location.reload();
    };
  }
  $("watchBridge").onchange=async()=>{
    const file=$("watchBridge").files[0];
    dropStagedLink();
    if(!file)return;
    const generation=stagedRevision;
    try{
      const data=await readKey(file);
      if(generation!==stagedRevision)return;
      if(!privateIP(data.host)||!/^\d{1,3}(?:\.\d{1,3}){3}$/.test(data.host)||data.host.split(".").some(x=>Number(x)>255||String(Number(x))!==x))
        throw Error("Tria l’enllaç amb la IP privada del pont de la Mica.");
      stagedLink=data;
      feedback("watchBridgeStatus","Enllaç preparat · "+data.host+" · port "+data.port+". La clau no s’inclou al perfil.");
      show("forgetWatchBridge",true);
    }catch(e){if(generation===stagedRevision)feedback("watchBridgeStatus",e.message,true)}
  };
  $("forgetWatchBridge").onclick=dropStagedLink;
  show("offlineBridge",true);
  for(const id of ["advanced","discover","openHouse","bleAssist","paperAI","paperPrivacy"])show(id,false);
  show("localEntities",true);
  $("homeGuide").textContent="Envia Casa a la Mica per USB o Bluetooth. El rellotge utilitzarà les xarxes que hi hagis desat.";
  $("voiceGuide").textContent="Aquesta preferència passa al rellotge quan hi envies els ajustos.";
  $("wifiGuide").textContent="Prepara fins a cinc xarxes de 2,4 GHz. La llista d’aquest perfil es manté separada de les xarxes de mostra del simulador.";
  $("profileEncryption").textContent="Descarrega una còpia .micaweb amb els ajustos, les xarxes, Casa, les apps i les mascotes. El fitxer privat del pont es queda fora.";
  $("removeProfile").hidden=true;
  $("bleTime").textContent="Posa l’hora del navegador";
  $("readFileBLE").textContent="Obre la nota";
  $("export").textContent="Desa el perfil xifrat";$("export").classList.add("primary");
  document.title="Mica Web · Control del rellotge";
  document.body.classList.add("direct");
}
