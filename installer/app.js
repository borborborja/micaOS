import { ESPLoader, Transport } from "esptool-js";
import { createMD5 } from "hash-wasm";
import { flashFrame } from "./flash-frame.mjs";
import { clearTest, collect, finishTest } from "./qualification.js";
import MicaButtons from "../sdk/buttons.js";

const $ = id => document.getElementById(id);
import { releases, digest, bytes } from "./updates.js";
const bundle=JSON.parse($("payload").textContent);
const { manifest: embedded, files } = bundle;
let versions, installedChoice=false;
const progress = $("progress");
const filters = [{ usbVendorId: 0x303a, usbProductId: 0x1001 }];
const encoder = new TextEncoder();
const manifestUrl = new URL("./manifest.json", location.href);
const maxFlash = 32 * 1024 * 1024;
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));
let manifest, busy = false, localLink = null, recovery = null;

function navigate() {
  const route = ["#actualitza", "#config", "#help"].includes(location.hash) ? location.hash : "#install-panel";
  for (const section of document.querySelectorAll("main>section")) section.hidden = "#" + section.id !== route;
  for (const a of document.querySelectorAll("nav a")) {
    if (a.hash === route) a.setAttribute("aria-current", "page");
    else a.removeAttribute("aria-current");
  }
  window.scrollTo(0, 0);
}
for (const b of document.querySelectorAll(".manage")) {
  b.onclick=()=>{
    if(busy)return;
    const editing=$("ssid").value||$("password").value||$("bridge").files?.length||localLink;
    if(editing&&!confirm("Obre Mica Web? Es descartaran les dades que encara no hagis enviat des d’aquest formulari."))return;
    if(!embedded){location.href="Mica-Web.html";return}
    history.replaceState(null,"","#gestiona");
    location.reload();
  };
}
addEventListener("hashchange", navigate);
navigate();
addEventListener("beforeunload", event => {
  if (busy) { event.preventDefault(); event.returnValue = ""; }
});
const screens = document.querySelectorAll(".glass img");
const switches = document.querySelectorAll(".switch button");
switches.forEach((b, index) => b.addEventListener("click", () => {
  switches.forEach((el, i) => el.setAttribute("aria-pressed", String(i === index)));
  screens.forEach((el, i) => el.hidden = i !== index);
}));
$("volume").oninput = () => $("volumeLabel").textContent = $("volume").value + "%";
$("weather").onchange = () => {
  $("coords").hidden = !$("weather").checked;
  for (const id of ["lat","lon","city"]) $(id).disabled = $("coords").hidden;
};
$("weather").onchange();
// USB setup may precede the first inventory. Leave each gesture and the
// current (possibly custom) face untouched until explicitly selected.
MicaButtons.keys.forEach((key,i)=>{
  const box=document.createElement("div"),name=document.createElement("label");
  name.textContent=["Dos clics","Tres clics","Pulsació llarga · 0,95 s"][i];
  const select=document.createElement("select");
  select.id=key;
  select.append(new Option("Conserva la drecera",""),...MicaButtons.names.map((n,j)=>new Option(n,String(j))),new Option("Llanterna","app.llanterna"),new Option("Obre una app…","16"));
  name.append(select);
  const target=document.createElement("label"),id=document.createElement("input");
  target.textContent="Identificador de l’app";target.hidden=true;
  id.id=MicaButtons.ids[i];id.maxLength=12;id.spellcheck=false;id.autocapitalize="off";
  target.append(id);box.append(name,target);$("gestureFields").append(box);
  select.onchange=()=>{target.hidden=select.value!=="16"};
});
function report(message, state = "", target = "status") {
  $(target).dataset.state = state;
  $(target).textContent = message;
}
function setBusy(on) {
  busy = on;
  for (const b of document.querySelectorAll(".manage")) b.disabled=on;
  for(const k of ["chooseUpdate","refreshUpdate","keepUpdate"])$(k).disabled=on || !versions;
  $("downloadUpdate").disabled=on || !installedChoice;
  const unavailable=on || !navigator.serial || !manifest || !window.isSecureContext || !crypto.subtle;
  $("install").disabled=unavailable || !installedChoice;
  for (const k of ["backup", "save", "check", "qualify", "duration", "time", "music", "pair", "image", "showReset", "resetWord", "removeData"]) $(k).disabled = unavailable;
  for(const k of ["qualify","showReset"])$(k).disabled=unavailable || !installedChoice;
  $("overwrite").disabled = unavailable || !recovery;
  $("restore").disabled = unavailable || !recovery || !$("overwrite").checked;
  updateErase();
}
function problem(message) { const e = new Error(message); e.local = true; return e; }
function explain(error) {
  if (error?.name === "NotFoundError") return "No s’ha seleccionat cap port. Connecta la placa i torna-hi.";
  if (error?.name === "SecurityError") return "Cal permetre l’accés al port sèrie en aquest navegador.";
  if (error?.local) return error.message;
  return "S’ha interromput la comunicació. Tanca els monitors sèrie, comprova el cable i consulta Ajuda.";
}
async function getFile(url) {
  const response = await fetch(url, { cache: "no-cache", credentials: "omit", redirect: "error", referrerPolicy: "no-referrer" });
  if (!response.ok) throw problem("Falta un fitxer del paquet. Torna’l a descarregar.");
  return response;
}
function readManifest(data) {
  const expected = [
    ["bootloader.bin", 0x0, 0x8000],
    ["partitions.bin", 0x8000, 0x9000],
    ["boot_app0.bin", 0xe000, 0x10000],
    ["firmware.bin", 0x10000, 0x490000],
    ["music.bin", 0x910000, 0x1010000],
  ];
  if (data.name !== "micaOS" || data.model !== "ESP32-S3-Touch-AMOLED-1.75C" ||
      !data.version || data.parts?.length !== expected.length) {
    throw problem("El paquet no correspon a micaOS per a la Waveshare 1.75C.");
  }
  for (const [index, [path, offset, limit]] of expected.entries()) {
    const part = data.parts[index];
    if (part.path !== path || part.offset !== offset || !Number.isInteger(part.size) || part.size <= 0 ||
        part.size > limit - offset || !/^[a-f0-9]{64}$/.test(part.sha256)) {
      throw problem("El paquet de firmware té un format incorrecte.");
    }
  }
  return data;
}
async function loadPart(part) {
  const encoded = (files || bundle.boot)[part.path];
  const data = part.path==="firmware.bin" ? await versions.image() : encoded ? bytes(encoded) :
    new Uint8Array(await (await getFile(new URL(part.path, manifestUrl))).arrayBuffer());
  if (data.length !== part.size || (await digest(data)) !== part.sha256) throw problem("El fitxer " + part.path + " està malmès.");
  return { data, address: part.offset };
}
async function loadRecovery() {
  const file=$("image").files[0];
  const info=(text,flag="")=>report(text,flag,"restoreInfo");
  recovery=null;
  $("overwrite").checked=false;
  setBusy(true);
  try {
    if (!file) return info("Tria la còpia privada que has desat.");
    const expected=/^Waveshare-175C-([a-f0-9]{64})(?: \(\d+\))?\.bin$/.exec(file.name);
    if (!expected || file.size!==maxFlash) throw problem("Cal la còpia de 32 MiB amb el nom original.");
    info("Comprovant l’empremta de la còpia…");
    const bytes=new Uint8Array(await file.arrayBuffer());
    if (await digest(bytes)!==expected[1]) throw problem("L’empremta de la còpia no coincideix. S’ha aturat la restauració.");
    if (bytes[0]!==0xe9 || bytes[12]!==9 || bytes[13]!==0) throw problem("No hi ha un carregador ESP32-S3 compatible en aquesta còpia.");
    recovery=bytes;
    info("Còpia comprovada · SHA-256 "+expected[1]+". Comprova que prové d’aquesta mateixa placa.","done");
  } catch(e) { info(e.local?e.message:"No s’ha pogut llegir el fitxer.","error"); }
  finally { setBusy(false); }
}

async function backup(loader, md5) {
  report("Llegint els 32 MiB de la placa. Pot trigar uns minuts.");
  const reference = await loader.flashMd5sum(0, maxFlash);
  const bytes = new Uint8Array(maxFlash);
  const chunk = 256 * 1024;
  loader.transport.readingBackup = true;
  try {
    for (let offset = 0; offset < maxFlash; offset += chunk) {
      const part = await loader.readFlash(offset, chunk);
      if (part.length !== chunk) throw problem("Lectura incompleta. No s’ha modificat la placa.");
      bytes.set(part, offset);
      progress.value = 100 * (offset + chunk) / maxFlash;
      // esptool-js 0.7.1 readFlash() returns before consuming this last frame.
      // Check it before asking for the next chunk.
      const trailer=await loader.transport.read(4500);
      if (trailer?.length!==16 || md5.init().update(part).digest()!==loader.toHex(trailer))
        throw problem("Còpia incorrecta. S’ha interromput la lectura d’un bloc.");
    }
  } finally {
    loader.transport.readingBackup = false;
  }
  if (md5.init().update(bytes).digest() !== reference) throw problem("Còpia incorrecta. No s’ha modificat la placa.");
  const hash = await digest(bytes);
  const a = document.createElement("a");
  a.href = URL.createObjectURL(new Blob([bytes], { type: "application/octet-stream" }));
  a.download = "Waveshare-175C-" + hash + ".bin";
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 60000);
  report("Còpia de 32 MiB verificada. Comprova la descàrrega i guarda-la en privat. SHA-256 " + hash, "done");
}
// Always release the Web Serial stream lock if a cable is unplugged mid-write.
class UsbTransport extends Transport {
  read(timeout) {
    return this.readingBackup ? flashFrame(this, timeout) : super.read(timeout);
  }
  async write(data) {
    if (!this.device.writable) throw problem("El port USB està tancat.");
    const writer = this.device.writable.getWriter();
    try { await writer.write(this.slipWriter(data)); }
    finally { writer.releaseLock(); }
  }
}
function canErase() {
  return !busy && manifest && !$("showReset").disabled && !$("recoveryPanel").hidden &&
    $("resetWord").value==="ESBORRA-MICA" && $("removeData").checked;
}
function updateErase() { $("erase").disabled=!canErase(); }
function forgetReset() {
  $("removeData").checked=false;
  $("resetWord").value="";
  updateErase();
}
$("showReset").onclick=()=>{
  const hiding=!$("recoveryPanel").hidden;
  $("recoveryPanel").hidden=hiding;
  $("showReset").setAttribute("aria-expanded",String(!hiding));
  forgetReset();
};
$("removeData").onchange=updateErase;
$("resetWord").oninput=updateErase;
$("erase").onclick=()=>{if(canErase())flash(false,false,true);};
async function assertInstalled(loader,md5) {
  const {data:table}=await loadPart(manifest.parts[1]);
  const {data:image}=await loadPart(manifest.parts[3]);
  const expected=md5.init().update(image).digest();
  if (await loader.flashMd5sum(0x8000,table.length)!==md5.init().update(table).digest() ||
     (await loader.flashMd5sum(0x10000,image.length)!==expected && await loader.flashMd5sum(0x490000,image.length)!==expected))
    throw problem("Cal tenir instal·lada aquesta versió de micaOS. No s’ha esborrat res.");
}
async function eraseUserData(loader,md5) {
  // Clear audio and crash records before removing the screen gate. Never
  // touch the bootloader, application, OTA selection or music partition.
  let done=0;
  for (const [start,limit] of [[0x1010000,maxFlash],[0x9000,0xe000]]) {
    for(let addr=start;addr<limit;addr+=1048576){
      const size=Math.min(limit-addr,1048576);
      const data=new Uint8Array(8), view=new DataView(data.buffer);
      view.setUint32(0,addr,true);view.setUint32(4,size,true);
      await loader.checkCommand("erase region",loader.ESP_ERASE_REGION,data,0,0,60000);
      if(await loader.flashMd5sum(addr,size)!==md5.init().update(new Uint8Array(size).fill(255)).digest())
        throw problem("No s’ha pogut verificar l’esborrament.");
      done+=size;
      progress.value=100*done/(0xff0000+0x5000);
      report("Esborrant les dades locals · "+Math.floor(progress.value)+"%","","eraseInfo");
    }
  }
}
async function flash(readOnly, restore=false, erase=false) {
  if (erase && !canErase())return;
  if (!readOnly && !restore && !installedChoice)return;
  if (busy || !manifest || (restore && (!recovery || !$("overwrite").checked))) return;
  setBusy(true);
  progress.hidden = $("next").hidden = true;
  report("Selecciona el port USB de la Waveshare.");
  let transport, wrote = false, verified = false, copied = false;
  try {
    const port = await navigator.serial.requestPort({ filters });
    report("Verificant les empremtes del firmware…");
    const parts = manifest.parts.filter(part => part.path !== "music.bin" || $("music").checked);
    const fileArray = readOnly || erase ? [] : restore ?
      Array.from({length:32},(_,i)=>({address:i*1048576,data:recovery.subarray(i*1048576,(i+1)*1048576)}))
      : await Promise.all(parts.map(loadPart));
    const md5 = await createMD5();
    report("Identificant el xip i la memòria…");
    transport = new UsbTransport(port, false);
    const loader = new ESPLoader({ transport, baudrate: 460800 });
    await loader.main();
    if (loader.chip.CHIP_NAME !== "ESP32-S3" || loader.secureDownloadMode || await loader.detectFlashSize() !== "32MB") {
      throw problem("La placa ha de ser la Waveshare 1.75C amb ESP32-S3 i 32 MB de memòria flaix.");
    }
    const security = await loader.getSecurityInfo();
    if (security.parsedFlags.SECURE_BOOT_EN || security.flashCryptCnt || loader.IS_STUB !== true)
      throw problem("Aquesta placa protegida requereix el seu instal·lador signat. S’ha aturat sense escriure.");
    // Set SPI capacity explicitly. Above 16 MiB the ESP32-S3 needs the
    // flasher stub and the 32 MiB value, even when keeping image headers.
    const params=new Uint8Array(24);
    const view=new DataView(params.buffer);
    [0,maxFlash,65536,4096,256,65535].forEach((value,i)=>view.setUint32(i*4,value,true));
    await loader.checkCommand("set SPI params",0x0b,params);
    progress.value = 0;
    progress.hidden = false;
    if (erase) {
      report("Comprovant la instal·lació…","","eraseInfo");
      await assertInstalled(loader,md5);
      wrote=true;
      await eraseUserData(loader,md5);
      verified=true;
      await loader.after("hard_reset");
      report("Dades locals esborrades i verificades. Torna a configurar el rellotge.","done");
      return;
    } else if (readOnly) {
      await backup(loader, md5);
      copied = true;
    } else {
      const total = fileArray.reduce((sum, item) => sum + item.data.length, 0);
      report(restore?"Restaurant els 32 MiB. No desconnectis la placa.":"Escrivint micaOS. Mantén connectada la placa fins al final.");
      wrote = true;
      await loader.writeFlash({
        flashSize: "keep", flashMode: "keep", flashFreq: "keep", eraseAll: false, compress: true, fileArray,
        calculateMD5Hash: bytes => md5.init().update(bytes).digest(),
        reportProgress(index, written, size) {
          const previous = fileArray.slice(0, index).reduce((sum, item) => sum + item.data.length, 0);
          progress.value = 100 * (previous + fileArray[index].data.length * written / size) / total;
        },
      });
      if (restore && await loader.flashMd5sum(0,maxFlash)!==md5.init().update(recovery).digest()) {
        throw problem("La memòria no coincideix amb la còpia.");
      }
      verified = true;
      progress.value = 100;
      report(restore?"Còpia restaurada i verificada. Reiniciant…":"Firmware instal·lat i verificat. Reiniciant…", "done");
    }
    await loader.after("hard_reset");
    if (verified) report(restore?"Còpia de 32 MiB restaurada i verificada.":"Firmware instal·lat i verificat. Quan vegis l’esfera, configura la Mica.", "done");
  } catch (error) {
    if (erase) {
      report(verified ? "Dades locals esborrades. Torna a engegar amb PWR." :
        wrote ? "Esborrament incomplet. Mantén el cable connectat i repeteix l’operació." : explain(error),verified?"done":"error");
    } else if (verified) report((restore?"Còpia restaurada i verificada.":"Firmware instal·lat i verificat.")+" Apaga del tot i torna a engegar amb PWR.", "done");
    else if (!copied) {
      progress.hidden = true;
      report(wrote ? "Escriptura incompleta. Entra en mode BOOT i repeteix "+(restore?"la restauració.":"la instal·lació.") : explain(error), "error");
    }
  } finally {
    if (transport?.device?.readable) await transport.disconnect().catch(() => {});
    $("next").hidden = !verified || restore;
    if (erase) {
      report($("status").textContent,verified?"done":"error","eraseInfo");
      forgetReset();
    }
    if (restore) {
      $("overwrite").checked=false;
      if (verified) { $("image").value=""; recovery=null;report("Restauració completada.","done","restoreInfo"); }
    }
    setBusy(false);
  }
}
$("install").onclick = () => flash(false);
$("backup").onclick = () => flash(true);
$("image").onchange=loadRecovery;
$("overwrite").onchange=()=>{ $("restore").disabled=busy||!recovery||!$("overwrite").checked; };
$("restore").onclick=()=>flash(false,true);

function field(id, limit, required = false) {
  const value = $(id).value;
  if ((required && !value.trim()) || encoder.encode(value).length > limit || /[\u0000-\u001f]/.test(value)) {
    $(id).closest("details")?.setAttribute("open", "");
    $(id).focus();
    throw problem("Revisa el camp seleccionat. El límit és de " + limit + " bytes UTF-8.");
  }
  return value;
}
function settings(pairOnly=false) {
  const data = pairOnly ? {} : {
    name: field("name", 24, true).trim(), lang: Number($("lang").value), zone: $("zone").selectedIndex,
    color: $("color").selectedIndex, pixel: $("pixel").selectedIndex, speech: $("speech").selectedIndex, volume: Number($("volume").value),
  };
  if (!pairOnly && !/^[ -~ÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·]+$/u.test(data.name)) {
    $("name").focus();
    throw problem("El nom conté algun caràcter que la pantalla no pot mostrar.");
  }
  if ($("ssid").value || $("password").value) {
    data.ssid = field("ssid", 32, true);
    data.password = field("password", 64);
  }
  if (pairOnly) return data.ssid ? {ssid:data.ssid, password:data.password} : {};
  if ($("dial").selectedIndex<4)data.face=$("dial").selectedIndex;
  else if($("dial").selectedIndex>4)data.face=Number($("dial").value);
  if ($("swipes").value!=="")data.swipes=Number($("swipes").value);
  MicaButtons.keys.forEach((key,i)=>{
    const choice=$(key).value,id=MicaButtons.ids[i];
    if(!choice)return;
    if(choice==="app.llanterna"){data[key]=16;data[id]="llanterna";return;}
    data[key]=Number(choice);
    data[id]=choice==="16"?$(id).value.trim():"";
    if(choice==="16"&&!MicaButtons.valid(data[id])){
      $("usbButtons").open=true;$(id).focus();
      throw problem("Escriu l’identificador de l’app amb una lletra inicial, minúscules, números o guions baixos. Màxim de 12 caràcters.");
    }
  });
  if ($("weather").checked) {
    data.city = field("city", 32, true);
    for (const id of ["lat", "lon"]) {
      if (!Number.isFinite($(id).valueAsNumber) || !$(id).validity.valid) throw problem("Indica la latitud i la longitud del municipi.");
      data[id] = Math.round($(id).valueAsNumber * 10000);
    }
    data.weather = 1;
  }
  return data;
}
async function readKey(file) {
  try {
    if (file.size > 4096) throw Error();
    const { host, port, token, ca } = JSON.parse(await file.text());
    if (typeof host !== "string" || !/^[a-zA-Z0-9._-]{1,95}$/.test(host) ||
        typeof token !== "string" || !/^[A-Za-z0-9_-]{24,63}$/.test(token) ||
        !Number.isInteger(port) || port < 1 || port > 65535 ||
        typeof ca !== "string" || !ca.startsWith("-----BEGIN CERTIFICATE-----") ||
        !ca.trimEnd().endsWith("-----END CERTIFICATE-----") || encoder.encode(ca).length >= 1400) throw Error();
    return { host, port, token, ca };
  } catch { throw problem("Fitxer d’enllaç incorrecte. Exporta’l de nou des del pont."); }
}
function diagnostics(line) {
  const [, version, state, ...pairs] = line.split(" ");
  const info = Object.fromEntries(pairs.map(item => item.split("=")));
  const yes = k => info[k] === "1" ? "Sí" : "No";
  const values = {
    "Versió": version, "Sistema": state === "ready" ? "En marxa" : "Recuperació",
    "Rellotge sincronitzat": yes("clock"), "Wi-Fi desat": yes("wifi"), "Pont enllaçat": yes("ai"),
    "Bloqueig": yes("lock"), "Bateria": Number(info.battery) >= 0 ? info.battery + "%" : "Sense lectura",
    "Notes": info.notes, "NVS operativa": yes("nvs"), "Validació OTA pendent": yes("ota"),
    "Fotogrames": info.frames, "PSRAM lliure": Math.floor(Number(info.psram) / 1024) + " KiB",
  };
  if (info.flash) {
    const mib = n => (Number(n) / 1048576).toLocaleString("ca", { maximumFractionDigits: 2 }) + " MiB";
    const stateNames = ["Carregant", "A punt", "Iniciant", "Gravant", "Desant", "Reproduint",
      "Suprimint", "Exportant", "No disponible", "Inicialitzant"];
    const errors = ["", "Àudio en ús", "Micròfon", "Emmagatzematge", "Sense espai",
      "Reproducció", "Interrupció", "Falta memòria"];
    Object.assign(values, {
      "Flaix / PSRAM": mib(info.flash) + " / " + mib(info.ram),
      "Partició activa": ["A", "B"][info.slot] || "Desconeguda",
      "Memòria interna lliure": Math.floor(Number(info.heap) / 1024) + " KiB",
      "Mínim des de l’inici": Math.floor(Number(info.minheap) / 1024) + " KiB",
      "Polsos de pantalla": info.te,
      "Tàctil CST9217": yes("touch") + " · " + info.taps + " tocs",
      "Moviment QMI8658": yes("imu") + " · " + info.moves + " deteccions",
      "Alimentació AXP2101": yes("pmu") + (Number(info.mv) ? " · " + info.mv + " mV" : ""),
      "Xip dels micròfons": yes("mic"),
      "Xip de l’altaveu": yes("spk"),
      "Gravadora": (stateNames[info.rec] || "Desconegut") + (errors[info.error] ? " · " + errors[info.error] : ""),
      "Veu disponible": "≈ " + Math.floor(Number(info.seconds) / 60) + " min",
    });
  }
  const dl = $("diagnostics");dl.replaceChildren();
  for (const [name, value] of Object.entries(values)) {
    const key = document.createElement("dt"), val = document.createElement("dd");
    key.textContent = name; val.textContent = value; dl.append(key, val);
  }
  dl.hidden = false;
}
async function configure(action) {
  if (busy) return;
  const guided = action === "qualify";
  const target = guided ? "testStatus" : action === "check" ? "device" : "saved";
  setBusy(true);
  if (guided) {clearTest(); report("", "", "device");}
  if (guided || action === "check") $("diagnostics").hidden = true;
  report("Selecciona la placa amb micaOS en marxa.", "", target);
  let port, reader, writer;
  try {
    const includeLink = action==="save" || action==="pair";
    const data = includeLink ? settings(action==="pair") : {};
    const file = includeLink && $("bridge").files[0];
    if (action==="pair" && !file && !localLink) throw problem("Obre l’enllaç del pont de veu o selecciona el fitxer JSON privat.");
    if (includeLink && !file && localLink) data.bridge=localLink;
    port = await navigator.serial.requestPort({ filters });
    if (file) data.bridge = await readKey(file);
    await port.open({ baudRate: 115200, bufferSize: 16384 });
    await port.setSignals({ dataTerminalReady: true, requestToSend: false });
    reader = port.readable.getReader(); writer = port.writable.getWriter();
    const decoder = new TextDecoder();
    let pending = "";
    async function command(line, accept, timeout = 4800) {
      let timer;
      const wait = new Promise((_, reject) => {
        timer = setTimeout(() => reject(problem("La placa no respon. Comprova que mostra l’esfera i torna-ho a provar.")), timeout);
      });
      try {
        await Promise.race([writer.write(encoder.encode(line + "\n")), wait]);
        for (;;) {
          while (pending.includes("\n")) {
            const end = pending.indexOf("\n");
            const response = pending.slice(0, end).trim();
            pending = pending.slice(end + 1);
            if (response==="MICA ERR busy") throw problem("Espera que s’acabi l’actualització i atura la gravadora.");
            if (response==="MICA ERR image") throw problem("No s’ha pogut validar la imatge activa del rellotge.");
            if (response.startsWith("MICA ERR locked")) throw problem("Desbloqueja la Mica i tanca el Bluetooth, la veu i el panell web.");
            if (response.startsWith("MICA ERR")) throw problem("La Mica ha rebutjat la configuració. Revisa els camps i la memòria.");
            if (accept(response)) return response;
          }
          const { value, done } = await Promise.race([reader.read(), wait]);
          if (done) throw problem("S’ha tancat el port USB.");
          pending += decoder.decode(value, { stream: true });
          if (pending.length > 8192) throw problem("Resposta inesperada del port USB.");
        }
      } finally { clearTimeout(timer); }
    }
    report("Comprovant la connexió amb micaOS…", "", target);
    await delay(260);
    const status = await command("mica status", s => /^MICA \S+ (ready|recovery) clock=/.test(s));
    if (guided) {
      const latest=await collect(status,command,manifest,problem);
      if(latest)diagnostics(latest);
    } else if (action === "check") {
      diagnostics(status);
      report("Resposta rebuda de la placa.", "done", target);
    } else {
      if (!status.includes(" ready ")) throw problem("La placa ha arrencat en recuperació. Revisa la instal·lació.");
      await command("mica begin", s => s === "MICA READY");
      data.utc = Math.floor(Date.now() / 1000);
      const bytes = encoder.encode(JSON.stringify(data));
      if (bytes.length > 4096) throw problem("La configuració és massa llarga.");
      const base64 = btoa(String.fromCharCode(...bytes));
      for (let i = 0; i < base64.length; i += 48) {
        const part = base64.slice(i, i + 48);
        await command("mica +" + part, s => s === "MICA CHUNK " + (i + part.length));
      }
      await command("mica end", s => s === "MICA SAVED");
      if (includeLink) {
        $("password").value = $("ssid").value = $("bridge").value = "";
        localLink=null;
        $("paired").hidden=true;
      }
      report(action==="pair" ? "Pont desat al rellotge. Prova una conversa des de la Mica." :
        action === "save" ? "Configuració desada al rellotge." : "Hora sincronitzada.", "done", target);
    }
  } catch (error) { report(explain(error), "error", target); }
  finally {
    if (reader) { await reader.cancel().catch(() => {}); reader.releaseLock(); }
    if (writer) { writer.releaseLock(); }
    if (port?.readable || port?.writable) await port.close().catch(() => {});
    if(guided)finishTest();
    setBusy(false);
  }
}
$("personal").onsubmit = event => { event.preventDefault(); configure("save"); };
$("pair").onclick = () => configure("pair");
$("time").onclick = () => configure("time");
$("check").onclick = () => configure("check");
$("qualify").onclick = () => configure("qualify");
async function localPair() {
  if (location.protocol!=="http:" || location.hostname!=="127.0.0.1" || location.pathname!=="/usb" ||
    !/^#bridge=[a-zA-Z0-9_-]{43}$/.test(location.hash)) return;
  const ticket=location.hash.slice(8);
  history.replaceState(null,"","#config");
  navigate();
  $("ssid").closest("details").open=true;
  $("bridge").closest("details").open=true;
  try {
    const response=await fetch("/claim",{method:"POST",headers:{"X-Mica-Session":ticket,"Content-Type":"application/json"},
      body:"{}",credentials:"omit",cache:"no-store",redirect:"error",referrerPolicy:"no-referrer"});
    if (!response.ok) throw Error();
    localLink=await readKey(await response.blob());
    $("paired").hidden=false;
    $("paired").textContent="Pont preparat · "+localLink.host+" · port "+localLink.port+". Revisa la Wi-Fi i prem Enllaça el pont.";
  } catch {
    report("L’enllaç ha caducat. Torna al panell i prem Continua per USB.","error","saved");
  }
}
function showEdition() {
  manifest = versions.manifest;
  const {size,sha256}=manifest.parts[3];
  const stable=manifest.channel==="stable";
  $("digest").textContent=$("releaseHash").textContent=sha256.slice(0,16);
  $("version").textContent=stable?"Versió "+manifest.version:manifest.version+" · Pendent de validar en placa";
  $("releaseVersion").textContent=manifest.version;
  $("releaseKind").textContent=stable?"Versió estable":"Candidata · Pendent de validar en placa";
  $("releaseSize").textContent=((size+132)/1e6).toFixed(2).replace(".",",")+" MB";
  $("releaseSource").textContent={file:"Fitxer seleccionat",embedded:"Inclosa a l’instal·lador",web:"Versió del web"}[versions.origin];
  const canInstall=!!navigator.serial && window.isSecureContext;
  if(canInstall)document.querySelector(".local").classList.remove("error");
  $("usbFromFile").hidden=versions.origin!=="file" || !canInstall;
  $("keepUpdate").hidden=true;
  installedChoice=true;
  clearTest();
}
function updateError(error) {
  return error.local?error.message:"No s’ha pogut verificar el paquet .mica.";
}
async function refresh() {
  installedChoice=false;
  $("keepUpdate").hidden=$("usbFromFile").hidden=true;
  report("Comprovant la versió i la signatura…","","updateStatus");
  report("","","fileStatus");
  await versions.latest();
  showEdition();
  report("Signatura verificada. El web comprovarà tot el fitxer abans de desar-lo o instal·lar-lo.","done","updateStatus");
}
function task(action) {
  return async()=>{
    if(busy || !versions)return;
    setBusy(true);
    try {await action();}
    catch(error) {
      report(updateError(error),"error","updateStatus");
      if(!installedChoice) report(updateError(error)+" Ves a Actualitza.","error");
    } finally {setBusy(false);}
  };
}
$("refreshUpdate").onclick=task(async()=>{
  await refresh();
  report("Versió preparada per instal·lar.","done");
});
$("downloadUpdate").onclick=task(async()=>{
  if(!installedChoice)return;
  report("Verificant les dades del fitxer…","","updateStatus");
  const data=await versions.package();
  const url=URL.createObjectURL(new Blob([data],{type:"application/octet-stream"}));
  const link=document.createElement("a");
  link.href=url;
  link.download="micaOS-"+manifest.version+".mica";
  link.click();
  setTimeout(()=>URL.revokeObjectURL(url),60000);
  $("manualOta").open=true;
  report("Paquet verificat. Obre el panell Wi-Fi de la Mica i tria el fitxer a Sistema.","done","updateStatus");
});
$("chooseUpdate").onchange=task(async()=>{
  const input=$("chooseUpdate"),file=input.files[0];
  if(!file)return;
  input.value="";
  $("usbFromFile").hidden=true;
  if(installedChoice)$("keepUpdate").hidden=false;
  installedChoice=false;
  report("Verificant el fitxer…","","fileStatus");
  try {
    await versions.choose(file);
    showEdition();
    report("La signatura i l’empremta coincideixen.","done","fileStatus");
    report("Fitxer local verificat. No s’ha enviat a cap servidor.","done","updateStatus");
    report("S’ha seleccionat el fitxer .mica verificat.","done");
  } catch(error) {
    report(updateError(error),"error","fileStatus");
    throw error;
  }
});
$("keepUpdate").onclick=task(async()=>{
  showEdition();
  report("","","fileStatus");
  report("S’ha conservat la versió "+manifest.version+".","done","updateStatus");
  report("Comprova el model 1.75C. Si hi tens dades, fes primer una còpia.");
});
async function init() {
  try {
    setBusy(true);
    manifest=readManifest(embedded || bundle.site);
    $("refreshUpdate").hidden=!!embedded;
    if(embedded){
      const site=new URL("./",bundle.url);
      if(site.protocol!=="https:")throw problem("L’adreça de les versions no és vàlida.");
      site.hash="actualitza";
      $("openVersions").href=site.href;
      $("openVersions").hidden=false;
    }
    if(!window.isSecureContext || !crypto.subtle)throw problem("Obre l’HTML autònom o utilitza HTTPS o localhost.");
    versions=await releases(bundle,manifest);
    if(embedded){
      showEdition();
      report("Pots extreure el fitxer sense internet. Per cercar una versió nova, obre el web de versions.","","updateStatus");
    }else{
      document.querySelector(".local").lastChild.textContent=" Web · USB";
      await refresh();
    }
    if(!navigator.serial)throw problem("Per instal·lar per USB, obre Chrome o Edge per a ordinador. Pots baixar el .mica des d’Actualitza.");
    report("Comprova el model 1.75C. Si hi tens dades, fes primer una còpia.");
    await localPair();
  } catch (error) {
    const msg=error.local?error.message:"No s’ha pogut obrir el paquet. Fes servir l’HTML autònom.";
    for(const id of ["status","device","saved"])report(msg,"error",id);
    if(!installedChoice){
      $("version").textContent="Paquet no disponible";
      $("releaseVersion").textContent="Sense verificar";
      report(msg,"error","updateStatus");
    }
    document.querySelector(".local").classList.add("error");
  } finally {setBusy(false);}
}
init();
