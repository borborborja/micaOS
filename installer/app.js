import { ESPLoader, Transport } from "esptool-js";
import { createMD5 } from "hash-wasm";

const install = document.querySelector("#install");
const music = document.querySelector("#music");
const status = document.querySelector("#status");
const progress = document.querySelector("#progress");
const version = document.querySelector("#version");
const manifestUrl = new URL("./manifest.json", location.href);
let manifest;

function report(message, state = "") {
  status.dataset.state = state;
  status.textContent = message;
}

function setBusy(busy) {
  install.disabled = busy;
  music.disabled = busy;
}

async function getFile(url) {
  const response = await fetch(url, { cache: "no-cache" });
  if (!response.ok) throw new Error(`No s’ha pogut descarregar ${url.pathname.split("/").at(-1)}.`);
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
  if (data.model !== "ESP32-S3-Touch-AMOLED-1.75C" || !data.version || data.parts?.length !== expected.length) {
    throw new Error("El paquet no correspon a la Waveshare 1.75C.");
  }
  for (const [index, [path, offset, limit]] of expected.entries()) {
    const part = data.parts[index];
    if (part.path !== path || part.offset !== offset || !Number.isInteger(part.size) || part.size <= 0 ||
        part.size > limit - offset || !/^[a-f0-9]{64}$/.test(part.sha256)) {
      throw new Error("El paquet de firmware té un format incorrecte.");
    }
  }
  return data;
}

async function loadPart(part) {
  const url = new URL(part.path, manifestUrl);
  const data = new Uint8Array(await (await getFile(url)).arrayBuffer());
  const checksum = await crypto.subtle.digest("SHA-256", data);
  const hex = Array.from(new Uint8Array(checksum), (byte) => byte.toString(16).padStart(2, "0")).join("");
  if (data.length !== part.size || hex !== part.sha256) throw new Error(`El fitxer ${part.path} està malmès.`);
  return { data, address: part.offset };
}

install.addEventListener("click", async () => {
  setBusy(true);
  progress.hidden = true;
  report("Selecciona el port USB del rellotge a la finestra de Chrome.");
  let transport;
  let wrote = false;
  try {
    // Web Serial requires the port picker to run directly within the button gesture.
    const port = await navigator.serial.requestPort({ filters: [{ usbVendorId: 0x303a, usbProductId: 0x1001 }] });
    report("Descarregant i verificant el firmware…");
    const parts = manifest.parts.filter((part) => part.path !== "music.bin" || music.checked);
    const fileArray = await Promise.all(parts.map(loadPart));
    const md5 = await createMD5();
    const totalBytes = fileArray.reduce((sum, file) => sum + file.data.length, 0);
    const flash = { flashSize: "keep", flashMode: "keep", flashFreq: "keep", eraseAll: false, compress: true };
    report("Identificant la placa…");
    transport = new Transport(port, false);
    const loader = new ESPLoader({ transport, baudrate: 460800 });
    await loader.main();
    if (loader.chip.CHIP_NAME !== "ESP32-S3" || await loader.detectFlashSize() !== "32MB") {
      throw new Error("La placa ha de ser una Waveshare 1.75C amb un ESP32-S3 i 32 MB de memòria flaix.");
    }
    report("Escrivint el firmware. Mantén el rellotge connectat.");
    progress.value = 0;
    progress.hidden = false;
    await loader.writeFlash({
      ...flash,
      fileArray,
      calculateMD5Hash: (bytes) => md5.init().update(bytes).digest(),
      reportProgress(index, written, total) {
        const previous = fileArray.slice(0, index).reduce((sum, file) => sum + file.data.length, 0);
        progress.value = 100 * (previous + fileArray[index].data.length * written / total) / totalBytes;
      },
    });
    wrote = true;
    progress.value = 100;
    report("Firmware instal·lat i verificat. Reiniciant el rellotge…", "done");
    await loader.after("hard_reset");
    report("Firmware instal·lat i verificat. Ja pots utilitzar el rellotge.", "done");
  } catch (error) {
    if (wrote) {
      report("Firmware instal·lat i verificat. Apaga completament el rellotge i torna’l a engegar amb PWR.", "done");
    } else if (error.name === "NotFoundError") {
      report("No s’ha seleccionat cap port. Connecta el rellotge i torna-ho a provar.");
    } else {
      progress.hidden = true;
      report(error.message || "La instal·lació s’ha interromput. Reconnecta el rellotge i torna-ho a provar.", "error");
    }
  } finally {
    if (transport?.device.readable) await transport.disconnect().catch(() => {});
    setBusy(false);
  }
});

if (window.isSecureContext && "serial" in navigator) {
  try {
    manifest = readManifest(await (await getFile(manifestUrl)).json());
    version.textContent = manifest.channel === "stable" ? `Firmware ${manifest.version}` :
      `Candidat ${manifest.version} · pendent de validar a la placa física`;
    version.hidden = false;
    report("El procés conserva les gravacions i els ajustos de HaloWatch.");
    setBusy(false);
  } catch (error) {
    report(error.message || "El paquet de firmware no està disponible.", "error");
  }
} else {
  report("Obre l’instal·lador amb Chrome a l’ordinador i des d’una adreça HTTPS o localhost.", "error");
}
