// Check the existing OTA envelope through Web Crypto. The watch independently
// verifies the signed header, payload, version, power and both wrist approvals.
const MicaUpgrade=(()=>{
  function invalid(){return Error("Paquet incorrecte. Tria una actualització signada per a la Waveshare 1.75C.")}
  function name({base,beta}){
    const v=Math.floor(base/1000),rc=base%1000;
    return [Math.floor(v/10000),Math.floor(v/100)%100,v%100].join(".")+
      (rc===999?"":"-rc"+rc)+(beta?" · beta "+beta:"");
  }
  function newer(pkg,installed){
    const from=installed.base,to=pkg.base;
    if(!from||from>=1000000000||!Number.isInteger(from)||from%1000===0)return false;
    return pkg.beta?installed.beta>0&&to===from&&pkg.beta>installed.beta:
      to>from&&(from%1000!==999||to%1000===999);
  }
  // The installed format uses ASN.1 DER. Web Crypto takes a fixed-width P1363 signature.
  function signature(der){
    if(der[0]!==48||der[1]!==der.length-2)throw invalid();
    const raw=new Uint8Array(64);let offset=2;
    for(let i=0;i<2;++i){
      if(der[offset++]!==2||offset>=der.length)throw invalid();
      const n=der[offset++];
      if(!n||n>33||offset+n>der.length||der[offset]>=128||
        (n>1&&der[offset]===0&&der[offset+1]<128)||(n===33&&der[offset]!==0))throw invalid();
      const data=der.subarray(offset+(n===33?1:0),offset+n);
      raw.set(data,i*32+32-data.length);
      offset+=n;
    }
    if(offset!==der.length)throw invalid();
    return raw;
  }
  async function check(file,keys){
    if(!file||file.size<388||file.size>0x480000+132||!crypto.subtle)throw invalid();
    const blob=new Uint8Array(await file.arrayBuffer());
    if(blob.length!==file.size)throw invalid();
    const header=blob.subarray(0,132),image=blob.subarray(132);
    const ascii=(at,n)=>String.fromCharCode(...header.subarray(at,at+n)),le=i=>MicaWire.get(header,i);
    const pocket=file.name.toLowerCase().endsWith(".micabeta");
    const beta=pocket?le(48):0,base=le(52),n=le(56);
    if(pocket?!beta||ascii(0,12)!=="MPKT-S3-175C":
      !file.name.toLowerCase().endsWith(".mica")||ascii(0,12)!=="MICA-S3-175C"||ascii(48,4)!=="SIG2")throw invalid();
    if(!base||base>=1000000000||base%1000===0||le(12)!==image.length||n<8||n>72||header.subarray(60+n).some(Boolean)||
       image[0]!==233||(image[3]&240)!==80||image[12]!==9||image[13]||image[23]!==1||MicaWire.get(image,32)!==0xabcd5432)throw invalid();
    const spki=keys[pocket?"pocket":"release"];
    if(!spki)throw Error("La versió de Mica Web no correspon a aquest canal d’actualització.");
    const key=await crypto.subtle.importKey("spki",Uint8Array.from(atob(spki),c=>c.charCodeAt(0)),
      {name:"ECDSA",namedCurve:"P-256"},false,["verify"]);
    if(!await crypto.subtle.verify({name:"ECDSA",hash:"SHA-256"},key,signature(header.subarray(60,60+n)),header.subarray(0,56)))
      throw Error("Signatura no vàlida. No s’ha enviat res al rellotge.");
    const sha=new Uint8Array(await crypto.subtle.digest("SHA-256",image));
    if(!sha.every((byte,i)=>header[16+i]===byte))throw Error("L’empremta del firmware no coincideix amb la signatura.");
    return {header,image,base,beta,code:Array.from(sha.subarray(0,4),n=>n.toString(16).padStart(2,"0")).join("")};
  }
  // Only for the update transaction. Normal Web profile operations continue
  // to require an exact image match. These are the SHA-256s of the signed
  // Pocket RC15.8 through .20 firmware images with OTA support.
  function previous(version,hash){
    return !!(UPDATE_KEYS.release||UPDATE_KEYS.pocket)&&version==="0.9.0-rc15"&&[
      "4c1d85fbdf5a8793064b294ff858aed928c094131eacbdbb0b20534c2c312faf",
      "20bedc44aad5878acb72c7c5e60b9b26420c06c1a9044ad37e198c0a47e6be76",
      "c2bce6226176f428a4a8e2e043df43a39d1b2d6fc9ff1c886386bc25b18e254b",
      "9e4999391fa9a5715d603bcc8ab458c1b26561272038af6d3dfcab3bc1a1d527",
      "33fbd2449606679caaaac87ce3e85e412889a7b4058b7a6d9b3de7151a382bb1",
      "f6e68c9df01788756d611b7b5716dd639d4da02f9cfd9563680a165730ff630d",
      "c6866ad3c4243eeb24e435c99491d055047f679b9958697e63b0b31371bb6084",
      "3a6079315fd4b570ec3fc44e53361d83c812d2d60797184b0e4f3a2b1580e09d",
      "5cce4ecf8a890e1e2c540ee5e12c3293df632d7212467998710961fc9418e41f",
      "14d64bb7b560b3591b5624aaa9daf921e5159891fb9578e7f583886ae208ba1a",
      "69abfa6091ce923b19d96aa1e6c533783e941834883e3057153bd6e5b6553db4",
      "4bc0bd03d0be3324709de5fb02a9479d6c3a19f68bb9d266d9d93f07101791ec",
      "3768e8470b6a1c8e978ef243fb27c7ae2e671bf1b103e3447f17d0d4e207a1ac"
    ].includes(hash);
  }
  return {name,newer,check,previous};
})();

const upgradeView=(()=>{
  let selected=null,request=0,reading=false,sending=null,cancel=false,confirmed=false,download=null;
  const installedHere=()=>!!selected&&activeWatch()?.info?.version===MicaUpgrade.name(selected)&&
    selected.header.subarray(16,48).every((b,i)=>b===parseInt(BOARD_HASH.slice(2*i,2*i+2),16));
  function refresh(){
    const same=installedHere();
    $("fwFile").disabled=linkBusy||reading||btBusy();
    $("fwUse").disabled=$("fwSave").disabled=$("fwFile").disabled;
    $("fwBLE").disabled=same||!!usb||!!serialPeer||!hasBluetooth()||linkBusy||btBusy()||reading;
    $("fwUSB").disabled=same||!!radio||!!usb||!hasSerial()||linkBusy||reading;
    $("fwBLE").textContent=webText(radio?.verified?selected?"Envia per Bluetooth":"Comprova per Bluetooth":"Connecta per Bluetooth");
    $("fwUSB").textContent=webText(selected?"Envia per USB":"Comprova per USB");
    if(selected)feedback("fwReview",webText("Signatura vàlida")+" · "+MicaUpgrade.name(selected)+" · SHA-256 "+selected.code+
      (same?" · "+webText("La Mica ja té aquesta versió."):""));
    $("fwBLE").hidden=!!serialPeer;$("fwUSB").hidden=!!radio?.verified;
    $("fwUSB").classList.toggle("pk-primary",!!serialPeer||!hasBluetooth());
    $("fwUSB").classList.toggle("pk-secondary",!serialPeer&&hasBluetooth());
    show("fwCancel",!!sending&&!cancel&&!confirmed);
  }
  function reset(){
    if(sending)return;
    download?.abort();download=null;
    ++request;reading=false;selected=null;$("fwFile").value="";
    feedback("fwReview");feedback("fwTransfer");
  }
  function message(value,bad=false){
    feedback("fwTransfer",value,bad);
  }
  async function send(cable){
    const pkg=selected;
    cancel=confirmed=false;
    try{
      if(!cable&&!radio?.verified){
        message("Tria la Mica i comprova el PIN al rellotge.");
        await connectBLE(true);
        if(!radio?.verified||tab!=="update"||pkg!==selected)throw Error("S’ha cancel·lat la connexió. No s’ha enviat res.");
      }
      const result=await withLink(cable,null,async(wire,dev)=>{
        message("Comprovant la versió i la bateria…");
        const installed=await wire.version();
        const current=MicaUpgrade.name(installed);
        $("webBuild").textContent="Mica · "+current;
        if(!pkg)return "Instal·lada · "+current+". Tria un paquet per comprovar si és més recent.";
        if(!MicaUpgrade.newer(pkg,installed))throw Error("Ja tens una versió igual o posterior, o el paquet és d’un altre canal.");
        if(!installed.charged)throw Error("Carrega la Mica fins al 35 % o connecta-la al carregador.");
        if(!confirm("Vols actualitzar la Mica de "+current+" a "+MicaUpgrade.name(pkg)+"? Mantén aquesta pàgina oberta i el rellotge a prop."))return "Sense canvis.";
        sending=dev;refresh();
        await wire.update(pkg.header,pkg.image,pkg.code);
        return "Actualització confirmada. Espera que la Mica es reiniciï i comprova la versió al canell.";
      },value=>{
        if(cancel)return;
        if(value.includes("Reinicia")){confirmed=true;refresh()}
        message(value);
      },true);
      message(result);
    }catch(e){
      if(confirmed)message("La connexió s’ha tancat al final de l’actualització. Revisa la versió al canell.",true);
      else message(!cable?describeBLE(e):e.name==="NotFoundError"?"No s’ha triat la Mica.":e.message,true);
    }finally{
      if(radio?.upgradeOnly)disconnectBLE(radio);
      sending=null;cancel=confirmed=false;refresh();
    }
  }
  function setup(){
    show("bleUpdate",!!UPDATE_KEYS.release||!!UPDATE_KEYS.pocket);
    if(UPDATE_KEYS.pocket){
      $("fwFile").accept=".mica,.micabeta";
      $("fileKinds").textContent="Tria un fitxer .mica o .micabeta signat per a la Waveshare 1.75C. Comprova l’empremta i confirma al rellotge abans d’enviar i de reiniciar.";
    }
    async function prepare(file,save=false,remote=false){
      const ticket=++request;
      download?.abort();download=null;
      selected=null;feedback("fwTransfer");feedback("fwReview");
      if(!file&&!remote){reading=false;refresh();return}
      reading=true;refresh();
      try{
        if(remote){
          feedback("fwReview","Baixant el paquet oficial i comprovant la signatura…");
          download=new AbortController();
          try{
            const bytes=await MicaRepositories.fetchBytes("latest.mica",0x480000+132,download,60000);
            if(ticket!==request)return;
            file=new File([bytes],"latest.mica",{type:"application/octet-stream"});
          }catch{throw Error("No s’ha pogut baixar l’actualització. Revisa la connexió o tria un fitxer .mica.")}
        }
        const verified=await MicaUpgrade.check(file,UPDATE_KEYS);
        if(ticket!==request)return;
        selected=verified;
        if(save)MicaSettingsCopy.download(file,file.name);
      }catch(e){if(ticket===request)feedback("fwReview",e.message,true)}
      finally{if(ticket===request){reading=false;download=null;refresh()}}
    }
    $("fwFile").onchange=()=>prepare($("fwFile").files[0]);
    const included=$("fwIncluded");
    if(included&&(included.dataset.beta?UPDATE_KEYS.pocket:UPDATE_KEYS.release)){
      show("fwBundle",true);
      $("fwUse").textContent=included.dataset.beta?"Tria la beta "+included.dataset.beta+" inclosa":
        "Tria micaOS "+$("version").textContent+" inclòs";
      const use=save=>{
        $("fwFile").value="";
        try{
          const bytes=Uint8Array.from(atob(included.textContent),c=>c.charCodeAt(0));
          prepare(new File([bytes],included.dataset.name,{type:"application/octet-stream"}),save);
        }catch{message("No s’ha pogut llegir el paquet inclòs.",true)}
      };
      $("fwUse").onclick=()=>use(false);
      $("fwSave").onclick=()=>use(true);
    }else if(hostedDesk&&location.protocol!=="file:"&&UPDATE_KEYS.release){
      show("fwBundle",true);
      $("fwBundle").querySelector("p").textContent="Comprova la versió oficial sense instal·lar-la. Per enviar-la, tria la connexió i confirma l’actualització al canell.";
      $("fwUse").textContent="Cerca l’actualització oficial";
      const use=save=>{$("fwFile").value="";prepare(null,save,true)};
      $("fwUse").onclick=()=>use(false);
      $("fwSave").onclick=()=>use(true);
    }
    $("fwBLE").onclick=()=>send(false);
    $("fwUSB").onclick=()=>send(true);
    $("fwCancel").onclick=()=>{if(sending&&!confirmed){cancel=true;refresh();message("Aturant l’enviament…")}};
    refresh();
  }
  return {setup,reset,refresh,cancelled:dev=>dev===sending&&cancel,
    lost(dev){if(dev===sending&&!confirmed)message("S’ha interromput l’actualització. Comprova el rellotge.",true)}};
})();
