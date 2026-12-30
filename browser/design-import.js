// A trial is a set of design files, never a backup of the user's Mac.
// Prepare an independent guest and review all replacements before switching.
// A different physical slot is fine when IDs and payloads still match.
async function importDesign(data){
  if(vaultDamaged||conflict||revision&&!profileKey)
    throw Error("Cancel·la la importació i obre o recupera el perfil del Mac abans d’afegir el disseny.");
  requireApplied();safeToReplace();
  const {design,files}=readDesign(data),invalid=invalidDesign;
  const current=profileData(),id=changeId,rev=g.webRevision();
  const overlays=new Map(),add=[],replace=[],keep=[];
  const describe=(bytes,slot)=>{
    if(slot<8)return parseApp(appBody(bytes));
    if(slot>=14)return {id:slot,title:"Mascota "+(slot-12)};
    if(slot<10)return {id:slot,title:slot===8?"Mascota":"Menú"};
    const face=MicaDesign.info(bytes);
    if(face.kind!=="face")throw invalid();
    return face;
  };
  const existing=Array.from({length:16},(_,slot)=>{
    const bytes=record(g,slot);
    return bytes&&describe(bytes.slice(),slot);
  });
  const seen=new Set(),moved=new Map();
  for(const [slot,bytes] of files.entries()){
    if(!bytes)continue;
    const packed=data.files[slot];
    if([8,14,15].includes(slot))mpxInfo(bytes);
    if(slot===9&&bytes.length!==2)throw invalid();
    const spec=describe(bytes,slot);
    const start=slot<8?0:slot<10||slot>=14?slot:10,end=slot<8?8:slot<10||slot>=14?slot+1:14;
    const name=start+"-"+spec.id;
    if(seen.has(name))throw invalid();
    seen.add(name);
    let at=existing.findIndex((other,i)=>i>=start&&i<end&&other?.id===spec.id);
    if(at<0)at=existing.findIndex((other,i)=>i>=start&&i<end&&!other);
    if(at<0)throw Error(slot<8?"Fes lloc a les apps del Taller abans d’importar.":"Fes lloc a les esferes del Taller abans d’importar.");
    moved.set(slot,at);
    const old=record(g,at);
    if(old&&(base64(appBody(old))===packed)){keep.push(spec.title);continue}
    (old?replace:add).push(spec.title);
    existing[at]=spec;overlays.set(at,bytes);
  }
  if(design.pages){
    design.pages=design.pages.replace(/[4-7]/g,digit=>{
      const slot=moved.get(+digit+6);
      if(slot===undefined)throw invalid();
      return String(slot-6);
    });
  }
  if(MicaButtons.customFace(design.face)){
    const target=moved.get(design.face+6);
    if(target===undefined)throw invalid();
    design.face=target-6;
  }
  const preferences={...current.preferences,...design};
  const {guest}=await validated({...current,preferences},overlays);
  requireApplied();safeToReplace();
  if(changeId!==id||g.webRevision()!==rev||JSON.stringify(settings())!==JSON.stringify(current.preferences))
    throw Error("La Mica ha canviat durant la revisió. Torna a provar-ho.");
  const summary=["Aplica el disseny de la prova a la teva Mica?",
    "Es canviaran el nom ("+design.name+"), l’idioma, l’aspecte, les pàgines d’inici i les dreceres.",
    add.length?"S’afegeix · "+add.join(", "):"",
    replace.length?"Se substitueix, incloses les dades locals · "+replace.join(", "):"",
    keep.length?"Es manté · "+keep.join(", "):"",
    "Es conserven la xarxa, Casa, l’agent, les alarmes i la resta d’apps.",
    notes.count()?"Les notes es mantenen només en aquesta pestanya.":"",
    profileKey?"El perfil obert es desarà amb la contrasenya habitual.":"S’aplicarà només a la sessió actual."];
  if(!confirm(summary.filter(Boolean).join("\n"))){feedback("profileReport","S’ha conservat la sessió actual.");return}
  clearTurn();tickets.clear();
  installGuest(guest,true);importing="";touchProfile();
  profileView();showTab("start");
  notify(profileKey?"Disseny aplicat al perfil.":"Disseny aplicat. Prem «Desa el perfil» per conservar-lo al Mac.");
}
