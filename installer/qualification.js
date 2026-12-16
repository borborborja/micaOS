// Read-only hardware acceptance. Never include a raw serial log, radio
// addresses, notes or other device identifiers in the downloadable report.
const fields = new Set(("clock wifi ai lock battery notes heap psram frames ota nvs flash ram minheap dma te touch " +
  "taps pmu usb mv mic spk imu moves rec error seconds slot uptime reset radio").split(" "));
const probes = {touch:"tàctil", pmu:"alimentació", mic:"ES7210", spk:"ES8311", imu:"moviment", nvs:"preferències"};
const manual = ["screen","move","sound","buttons","charge"];
const $ = id=>document.getElementById(id);
let run,stop=false;

function parse(raw,problem) {
  const invalid=()=>problem("La resposta de diagnòstic és incompleta. Comprova la versió de micaOS.");
  if(raw.length>=512 || !/^MICA [0-9][\w.-]{0,30} (ready|recovery)( [a-z]+=-?\d{1,10})+$/.test(raw))throw invalid();
  const [,version,state,...pairs]=raw.split(" ");
  const seen=new Set(), sample={version,state};
  for(const part of pairs){
    const [key,digits]=part.split("=");
    if(seen.has(key))throw invalid();
    seen.add(key);
    if(fields.has(key))sample[key]=Number(digits);
  }
  if(![...fields].every(k=>seen.has(k)))throw invalid();
  return sample;
}

function inspect(samples,expected,actual,version) {
  const start=samples[0],last=samples.at(-1),errors=[];
  if(actual!==expected || last.version!==version)errors.push("La imatge activa no coincideix amb aquest instal·lador.");
  if(samples.some(s=>s.state!=="ready"))errors.push("El sistema es troba en recuperació.");
  if(samples.some(s=>![0,1].includes(s.slot) || s.slot!==start.slot || s.version!==start.version))
    errors.push("Ha canviat la versió o la ranura d’arrencada.");
  if(samples.some(s=>s.flash!==33554432 || s.ram<0x780000 || s.ram>8388608))
    errors.push("Capacitat de flaix o PSRAM inesperada.");
  for(const [key,name] of Object.entries(probes))
    if(samples.some(s=>s[key]!==1))errors.push("Revisa el component de "+name+".");
  if(last.ota)errors.push("L’actualització encara està pendent de confirmar.");
  if(last.rec!==1 || last.error)errors.push("La gravadora ha d’estar en repòs i sense errors.");
  if(samples.some((s,i)=>i && (s.uptime<samples[i-1].uptime || s.frames<samples[i-1].frames)))
    errors.push("S’ha detectat un reinici durant la prova.");
  if(last.frames<=start.frames || last.te<=start.te)errors.push("No avancen la interfície i els polsos del panell. Mantén la pantalla activa.");
  if(last.taps<=start.taps)errors.push("No s’ha detectat cap toc durant la prova.");
  if(last.moves<=start.moves)errors.push("No s’ha detectat cap moviment durant la prova.");
  return errors;
}

function show(text,state="") {
  $("testStatus").textContent=text;
  $("testStatus").dataset.state=state;
}

function result() {
  const failed=run.detected.slice();
  const observed=Object.fromEntries(manual.map(key=>[key,$("observations").elements.namedItem(key).checked]));
  const pending=manual.filter(key=>!observed[key]);
  for(const key of pending)failed.push("Prova manual pendent o incorrecta · "+key);
  const passed=failed.length===0;
  if(run.detected.length)show("Cal revisar la placa. Pots desar l’informe amb les incidències.","error");
  else if(pending.length)show("La imatge i els sensors han passat la prova USB. Comprovacions manuals pendents · "+pending.length);
  else show("Prova USB i cinc comprovacions manuals superades. Pots desar l’informe.","done");
  const {start,end,samples,imageDigest,expectedImage,firmwareSha256}=run;
  return {start,end,kind:"manual",version:samples.at(-1).version,samples,observed,
    imageDigest,expectedImage,firmwareSha256,issues:failed,passed};
}

$("observations").onchange=()=>{if(run)result()};
$("exportTest").onclick=()=>{
  if(!run)return;
  const file=JSON.stringify(result(),null,2)+"\n";
  const url=URL.createObjectURL(new Blob([file],{type:"application/json"}));
  const link=document.createElement("a");
  link.href=url;
  link.download="micaOS-placa-"+run.start.replace(/[T:.]/g,"-")+".json";
  link.click();
  setTimeout(()=>URL.revokeObjectURL(url),20000);
};
$("stopTest").onclick=()=>{stop=true;show("Aturant la lectura…")};

export function clearTest(){
  run=null;stop=false;
  $("testResult").hidden=true;
  $("observing").hidden=true;
  $("stopTest").hidden=true;
  $("testProgress").value=0;
  $("liveCounts").textContent="";
  for(const field of $("observations").elements)field.checked=false;
}

export async function collect(initial,command,manifest,problem){
  const first=parse(initial,problem);
  if(first.lock || first.rec!==1 || first.ota || first.radio>1)
    throw problem("Desbloqueja la Mica i deixa la gravadora en repòs. Espera que s’acabi l’actualització i atura les connexions.");
  show("Verificant la imatge activa de la placa…");
  const response=await command("mica image",s=>/^MICA IMAGE [0-9a-f]{64}$/.test(s),12000);
  const imageDigest=response.slice(11);
  const duration=Number($("duration").value)===20?20:60;
  const start=new Date().toISOString();
  const samples=[first];
  const clock=performance.now();
  const progress=$("testProgress");
  progress.max=duration;
  $("observing").hidden=$("stopTest").hidden=false;
  function refresh(s,seconds){
    progress.value=seconds;
    const counters=[["frames","fotogrames"],["te","polsos"],["taps","tocs"],["moves","moviments"]];
    $("liveCounts").textContent=counters.map(([k,label])=>Math.max(0,s[k]-first[k])+" "+label).join(" · ");
    show("Toca l’esfera i mou la placa. Queden "+Math.max(0,duration-seconds)+" s.");
  }
  refresh(first,0);
  let sample=initial;
  try{
    while(!stop){
      await new Promise(resolve=>setTimeout(resolve,1000));
      if(stop)break;
      sample=await command("mica status",s=>/^MICA \S+ (ready|recovery) clock=/.test(s));
      if(stop)break;
      const parsed=parse(sample,problem);
      samples.push(parsed);
      const seconds=Math.floor((performance.now()-clock)/1000);
      refresh(parsed,seconds);
      if(seconds>=duration)break;
    }
  }finally{$("stopTest").hidden=true}
  if(stop){$("observing").hidden=true;show("Prova aturada. No s’ha modificat la placa.");return null}
  const detected=inspect(samples,manifest.parts[3].sha256,imageDigest,manifest.version);
  run={start,end:new Date().toISOString(),samples,imageDigest,expectedImage:manifest.parts[3].sha256,
    firmwareSha256:manifest.parts[3].sha256,detected};
  $("testIssues").replaceChildren(...detected.map(issue=>{
    const item=document.createElement("li");item.textContent=issue;return item;
  }));
  return sample;
}

export function finishTest(){
  $("stopTest").hidden=true;
  if(!run){$("observing").hidden=true;return}
  $("testResult").hidden=false;
  result();
}
