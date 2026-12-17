// Runs in a closure shared with the MWEB1 writer. No network or storage APIs.
// Export the installed bodies only. Never copy a sample Casa session or the
// three MICA1 counters / MICA2 registers into a personal profile.
function portableDesign(){
  if(homePending())throw Error("A «Ordena l’inici», sincronitza els canvis o desfés-los abans de desar el perfil.");
  if(g.state()&(4096|(1<<19))||g.shopPage()===-2||!g.webFlush())throw Error("Desbloqueja la Mica i acaba els canvis pendents.");
  if(el("name").getAttribute("aria-invalid")==="true")throw Error("Corregeix el nom a Ajustos.");
  const source=settings(g);
  const design=Object.fromEntries(designKeys.map(k=>[k,source[k]]));
  const files=Array.from({length:14},(_,slot)=>{
    const data=record(g,slot);
    if(!data)return "";
    if(slot<8&&isHome(data))return base64(enc.encode(builtinCasa));
    return base64(data);
  });
  return {version:1,kind:"design",design,files};
}
const first=el("phrase"),second=el("repeat"),submit=el("export"),info=el("profileReport");
const input=el("archive"),read=el("import"),restore=el("restore"),cancel=el("cancelLoad");
const hint=el("saveInfo").textContent;
let selected=null,revision=0;
function forget(){first.value=second.value=""}
function visible(){return !el("profilePanel").hidden&&!el("profilePanel").closest("[hidden]")}
function choose(file){
  ++revision;selected=file;forget();info.hidden=true;input.value="";
  el("profileTitle").textContent=file?"Recupera el disseny.":"Desa el disseny.";
  el("saveInfo").textContent=file?"Introdueix la contrasenya de la còpia «"+file.name+"». Pots revisar el canvi abans d’aplicar-lo.":hint;
  for(const item of [submit,read,el("repeatRow"),el("keepPhrase")])item.hidden=!!file;
  restore.hidden=cancel.hidden=!file;
  restore.disabled=submit.disabled=read.disabled=false;
  if(file)first.focus();
}
submit.onclick=async()=>{
  if(selected||submit.disabled)return;
  const job=++revision;
  submit.disabled=read.disabled=true;
  info.hidden=false;info.classList.remove("bad");info.textContent="Xifrant al navegador…";
  try{
    if(!crypto.subtle)throw Error("Obre la pàgina descarregada en un navegador compatible amb Web Crypto.");
    if(first.value!==second.value)throw Error("Les dues contrasenyes han de coincidir.");
    const design=portableDesign();
    const salt=b64url(crypto.getRandomValues(new Uint8Array(16)));
    const key=await derive(first.value,salt);
    const file=await sealArchive(key,salt,design);
    if(job!==revision||!visible()||g.state()&(4096|(1<<19)))return;
    const link=document.createElement("a");
    const url=URL.createObjectURL(new Blob([file],{type:"application/octet-stream"}));
    link.href=url;link.download="Mica-disseny-"+new Date().toISOString().slice(0,10)+".micaweb";
    link.click();setTimeout(()=>URL.revokeObjectURL(url),20000);
    info.textContent="Còpia xifrada preparada. Prem «Importa una còpia» aquí o a Mica Web.app per recuperar-la.";
  }catch(e){if(job===revision){info.classList.add("bad");info.textContent=e.message}}
  finally{if(job===revision){forget();submit.disabled=read.disabled=false}}
};
read.onclick=()=>input.click();
input.onchange=()=>{if(input.files[0]&&visible())choose(input.files[0])};
cancel.onclick=()=>choose(null);
restore.onclick=async()=>{
  if(!selected||restore.disabled||!visible())return;
  const file=selected,job=++revision;
  const ready=()=>job===revision&&visible()&&!(g.state()&(4096|(1<<18)|(1<<19)|(1<<29)|(1<<30)))&&
    g.shopPage()!==-2&&!g.portalStage()&&!(g.pocketState()&1);
  restore.disabled=true;
  info.hidden=false;info.classList.remove("bad");info.textContent="Comprovant la còpia al navegador…";
  try{
    if(!crypto.subtle)throw Error("Obre la pàgina descarregada en un navegador compatible amb Web Crypto.");
    if(file.size>1600000)throw Error("La còpia és massa gran.");
    if(!ready())throw Error("Desbloqueja la Mica i acaba els canvis pendents.");
    const password=first.value;forget();
    const {data}=await decrypt(await file.text(),password);
    if(job!==revision)return;
    if(data?.kind!=="design")throw Error("Aquesta còpia conté un perfil complet. Obre-la des de Mica Web.app al Mac.");
    const {design,files}=readDesign(data);
    const epoch=Math.floor(Date.now()/1000)-new Date().getTimezoneOffset()*60;
    const candidate=await createSimulator(program,epoch);
    if(job!==revision)return;
    for(const [slot,bytes] of files.entries()){
      if(!bytes)continue;
      scratch(candidate).set(bytes);
      if(!candidate.webPackage(slot,bytes.length))throw invalidDesign();
    }
    if(!candidate.webMount())throw invalidDesign();
    putSettings(candidate,{...settings(candidate),...design},epoch);
    const {faces,apps}=MicaButtons.catalog(candidate,(p,n)=>cText(candidate,p,n));
    if(!ready())throw Error("La Mica ha canviat. Torna a provar-ho.");
    const summary=["Recupera el disseny de "+design.name+"?",
      "Apps · "+(apps.map(a=>a.title).join(", ")||"Cap"),
      "Esferes pròpies · "+(faces.filter(Boolean).join(", ")||"Cap"),
      "Es reiniciarà la prova. Es perdran els canvis i esborranys actuals. Els fitxers descarregats es conserven."];
    if(!confirm(summary.join("\n"))){info.textContent="Has conservat la prova actual.";return}
    onRestore(candidate,design);
  }catch(e){if(job===revision){info.classList.add("bad");info.textContent=e.message}}
  finally{if(job===revision){forget();restore.disabled=false}}
};
return ()=>choose(null);
