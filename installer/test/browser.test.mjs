import { setupSerial } from "./usb-fixture.mjs";
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { createServer } from "node:http";
import { after, before, test } from "node:test";
import { fileURLToPath } from "node:url";
import { build } from "esbuild";
import { chromium } from "playwright-core";

const site = new URL("../../build/installer/", import.meta.url);
const app = fileURLToPath(new URL("../app.js", import.meta.url));
const expected = [0x0, 0x8000, 0xe000, 0x10000];
let browser, server, origin, mockBundle;

before(async () => {
  const result = await build({
    entryPoints: [app],
    bundle: true,
    format: "iife",
    write: false,
    plugins: [{
      name: "serial-loader-fixture",
      setup(builder) {
        builder.onResolve({ filter: /^esptool-js$/ }, () => ({ path: "test-loader", namespace: "fixture" }));
        builder.onLoad({ filter: /.*/, namespace: "fixture" }, () => ({ contents: `
          export class Transport {
            constructor(device) { this.device = device; }
            async disconnect() { window.log.closed = true; }
          }
          export class ESPLoader {
            constructor({transport}){this.transport=transport;transport.read=async()=>new Uint8Array(16);}
            toHex(){return window.scenario==="bad-trailer-backup"?"0":"ec87a838931d4d5d2e94a04644788a55";}
            async checkCommand(title,opcode,data){if(opcode!==11||new DataView(data.buffer).getUint32(4,true)!==33554432)throw Error();}
            async getSecurityInfo() { return {parsedFlags:{SECURE_BOOT_EN:window.scenario==="secure"},flashCryptCnt:window.scenario==="crypt"?1:0}; }
            async main() { this.IS_STUB=true; this.chip = { CHIP_NAME: window.scenario === 'wrong-chip' ? 'ESP32' : 'ESP32-S3' }; }
            async flashMd5sum() {return window.scenario === "bad-backup" ? '0' : '58f06dd588d8ffb3beb46ada6309436b';}
            async readFlash(offset, chunk) { window.log.read = offset+chunk; return new Uint8Array(chunk); }
            async detectFlashSize() { return window.scenario === 'small-flash' ? '16MB' : '32MB'; }
            async writeFlash(options) {
              window.log.writes = options.fileArray.map(file => file.address);
              const app=options.fileArray.find(f=>f.address===0x10000);
              if(app)window.log.application=Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256",app.data)),
                b=>b.toString(16).padStart(2,"0")).join("");
              window.log.fullErase = options.eraseAll;
              window.log.md5 = options.calculateMD5Hash(new Uint8Array());
              options.reportProgress(0, 1, 1);
            }
            async after() { window.log.reset = true; }
          }
        ` }));
      },
    }],
  });
  mockBundle = result.outputFiles[0].text;
  server = createServer(async (request, response) => {
    const path = new URL(request.url, "http://localhost").pathname;
    if (!/^\/[\w.-]*$/.test(path)) { response.writeHead(404).end(); return; }
    const name = path === "/" ? "index.html" : path.slice(1);
    const types = { html: "text/html", css: "text/css", js: "application/javascript", json: "application/json", png: "image/png" };
    try {
      const content = await readFile(new URL(name, site));
      response.writeHead(200, { "Content-Type": types[name.split(".").at(-1)] ?? "application/octet-stream" });
      response.end(content);
    } catch { response.writeHead(404).end(); }
  });
  await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
  origin = `http://127.0.0.1:${server.address().port}/`;
  browser = await chromium.launch({ executablePath: process.env.CHROME_BIN || undefined });
});

after(async () => {
  if (browser) await browser.close();
  if (server) await new Promise((resolve) => server.close(resolve));
});

async function run(scenario, check) {
  const page = await browser.newPage({ viewport: { width: 390, height: 844 } });
  try {
    await page.addInitScript((name) => {
      window.scenario = name;
      window.log = {};
      Object.defineProperty(navigator, "serial", { value: {
        async requestPort(options) {
          window.log.filters = options.filters;
          if (window.scenario === "cancel") throw new DOMException("No port selected", "NotFoundError");
          return { readable: true };
        },
      } });
    }, scenario);
    await page.route("**/app.js", (route) => route.fulfill({ contentType: "application/javascript", body: mockBundle }));
    if (scenario === "corrupt") await page.route("**/latest.mica", route => route.request().headers().range ? route.continue() : route.fulfill({ body:"changed" }));
    await page.goto(origin);
    const button = page.locator(scenario.includes("backup") ? "#backup" : "#install");
    if(scenario==="import"){
      await page.click("nav a[href='#actualitza']");
      await page.click("#importUpdate summary");
      await page.setInputFiles("#chooseUpdate",{name:"update.mica",mimeType:"application/octet-stream",
        buffer:await readFile(new URL("latest.mica",site))});
      await page.locator("#usbFromFile").click();
    }
    if (scenario === "music") { await page.locator("#extras summary").click(); await page.locator("#music").check(); }
    await button.click();
    await page.waitForFunction(() => !document.querySelector("#install").disabled);
    await check(await page.evaluate(() => window.log), page);
  } finally { await page.close(); }
}

test("updates the firmware through the native USB port without erasing user data", async () => {
  await run("update", async (log, page) => {
    assert.deepEqual(log.filters, [{ usbVendorId: 0x303a, usbProductId: 0x1001 }]);
    assert.deepEqual(log.writes, expected);
    assert.equal(log.fullErase, false);
    assert.equal(log.md5, "d41d8cd98f00b204e9800998ecf8427e");
    assert.equal(log.reset && log.closed, true);
    assert.match(await page.getByRole("status").textContent(), /instal·lat i verificat/);
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
  });
});

test("an imported .mica writes exactly the signed application over USB, without the 132-byte envelope", async()=>{
  const {parts}=JSON.parse(await readFile(new URL("manifest.json",site)));
  await run("import",log=>{
    assert.deepEqual(log.writes,expected);
    assert.equal(log.application,parts[3].sha256);
    assert.equal(log.fullErase,false);
  });
});

test("adds the music region only when selected", async () => {
  await run("music", (log) => assert.deepEqual(log.writes, [...expected, 0x910000]));
});

for (const [scenario, message] of [["bad-trailer-backup", /lectura d’un bloc/], ["small-flash", /32 MB/], ["wrong-chip", /ESP32-S3/], ["secure", /protegida/], ["crypt", /protegida/], ["bad-backup", /Còpia incorrecta/], ["corrupt", /està malmès/], ["cancel", /seleccionat cap port/]]) {
  test(`${scenario} does not write flash`, async () => {
    await run(scenario, async (log, page) => {
      assert.equal(log.writes, undefined);
      assert.match(await page.getByRole("status").textContent(), message);
    });
  });
}

test("verifies and downloads a full backup without writing any region", async () => {
  await run("backup", async (log, page) => {
    assert.equal(log.writes, undefined);
    assert.equal(log.read, 32 * 1024 * 1024);
    assert.equal(log.reset && log.closed, true);
    assert.match(await page.getByRole("status").textContent(), /Còpia de 32 MiB verificada/);
  });
});

const file = new URL("../../build/Installa-micaOS.html",import.meta.url);
test("standalone installer includes the exact five images and needs no server", async () => {
  const page = await browser.newPage({viewport:{width:1366,height:768}});
  const requests = [],errors=[];
  page.on("request", r => requests.push(r.url()));
  page.on("pageerror", e => errors.push(e.message));
  try {
    await page.goto(file.href);
    assert.ok(await page.locator("#install").isEnabled());
    const bundle=JSON.parse(await page.locator("#payload").textContent());
    const manifest=JSON.parse(await readFile(new URL("manifest.json",site),"utf-8"));
    assert.deepEqual(bundle.manifest,manifest);
    assert((await page.locator("#version").textContent()).includes(manifest.version));
    for(const part of manifest.parts)assert.deepEqual(Buffer.from(bundle.files[part.path],"base64"),await readFile(new URL(part.path,site)));
    await page.locator(".switch button").nth(2).click();
    assert.equal(await page.locator(".glass img:visible").getAttribute("alt"),"Gravadora amb marcador");
    assert.deepEqual(requests,[file.href]);
    assert.deepEqual(errors,[]);
  } finally {await page.close();}
});

async function serialScenario(mode, check) {
  const page = await browser.newPage({viewport:{width:390,height:844}});
  page.setDefaultTimeout(7500);
  const outbound=[],errors=[];
  page.on("request", r=>{if(!r.url().startsWith("file:"))outbound.push(r.url());});
  page.on("pageerror", e=>errors.push(e.message));
  await setupSerial(page,mode);
  try{
    await page.goto(file.href+"#config");
    assert.equal(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),true);
    await check(page);
    assert.deepEqual(errors,[]);assert.deepEqual(outbound,[]);
    assert.equal(await page.evaluate(()=>localStorage.length+sessionStorage.length),0);
  }finally{await page.close();}
}
async function sendConfig(page,id="save") {
  await page.locator("#"+id).click();
  await page.waitForFunction(()=>!document.querySelector("#save").disabled);
  return page.evaluate(()=>window.log);
}
test("USB configuration sends bounded UTF-8 chunks and awaits the final acknowledgement",async()=>{
  await serialScenario("valid",async page=>{
    await page.locator("#name").fill("Llum d’Àneu");
    await page.locator("#personal summary").first().click();
    await page.locator("#ssid").fill("Casa Núvol");
    await page.locator("#password").fill("just-a-test-123");
    await page.locator("#weather").check();
    await page.locator("#lat").fill("41.1234");await page.locator("#lon").fill("-1.1112");
    await page.locator("#city").fill("Prova");
    await page.locator("#personal summary").last().click();
    const bridge={host:"mica.test",port:9020,token:"a".repeat(43),ca:"-----BEGIN CERTIFICATE-----\n"+"b".repeat(730)+"\n-----END CERTIFICATE-----\n"};
    await page.locator("#bridge").setInputFiles({name:"bridge.json",mimeType:"application/json",buffer:Buffer.from(JSON.stringify(bridge))});
    const log=await sendConfig(page);
    assert.ok(log.closed&&log.opened);assert.equal(log.rate,115200);
    assert.ok(log.writes.length>15&&log.writes.every(s=>s.length<=54));
    assert.deepEqual(log.data.bridge,bridge);
    assert.equal(log.data.ssid,"Casa Núvol");assert.equal(log.data.name,"Llum d’Àneu");
    assert.equal(log.data.password,"just-a-test-123");assert.equal(log.data.lat,411234);assert.equal(log.data.lon,-11112);
    assert.equal(log.data.lang,2);
    assert.equal(log.data.pixel,1);
    for(const key of ["face","swipes","shortcut","triple","hold","doubleApp","tripleApp","holdApp"])assert(!(key in log.data));
    assert.equal(await page.locator("#password").inputValue(),"");
    assert.match(await page.locator("#saved").textContent(),/desada al rellotge/);
  });
});
test("USB setup changes only selected BOOT gestures, preserves custom face and rejects bad app IDs",async()=>{
  for(const valid of [false,true])await serialScenario("valid",async page=>{
    await page.locator("#usbButtons summary").click();
    await page.selectOption("#shortcut","16");
    await page.fill("#doubleApp",valid?"pot":"bad!id");
    await page.selectOption("#hold","4");
    const log=await sendConfig(page);
    if(!valid){assert(!log.opened);assert.equal(log.writes.length,0);return}
    assert.deepEqual([log.data.shortcut,log.data.doubleApp,log.data.hold,log.data.holdApp],[16,"pot",4,""]);
    for(const k of ["triple","tripleApp","face"])assert(!(k in log.data));
  });
});
test("USB setup · configure a swipe layout and the resident flashlight by ID",async()=>{
  for(const mode of ["0","1","2"])await serialScenario("valid",async page=>{
    await page.locator("#usbButtons summary").click();
    await page.selectOption("#swipes",mode);
    await page.selectOption("#triple","app.llanterna");
    const {data}=await sendConfig(page);
    assert.deepEqual([data.swipes,data.triple,data.tripleApp],[Number(mode),16,"llanterna"]);
    for(const k of ["shortcut","doubleApp","hold","holdApp","face"])assert(!(k in data));
  });
});
for(const mode of ["locked","invalid","time","check","unsupported","bad-json"]){
  test("USB configuration handles "+mode,async ()=>{
    await serialScenario(mode,async page=>{
      if(mode==="unsupported"){
        assert.ok(await page.locator("#install").isDisabled());
        assert.match(await page.locator("#device").textContent(),/Chrome/);return;
      }
      if(mode==="bad-json"){
        await page.locator("#bridge").setInputFiles({name:"wrong.json",mimeType:"application/json",buffer:Buffer.from('{"token":"never-leak-this"}')});
        const log=await sendConfig(page);assert.equal(log.opened,false);assert.equal(log.writes.length,0);
        assert.doesNotMatch(await page.locator("#saved").textContent(),/never-leak/);return;
      }
      const log=await sendConfig(page,mode==="time"||mode==="check"?mode:"save");
      assert.ok(log.closed);
      if(mode==="locked"){
        assert.deepEqual(log.writes,["mica status","mica begin"]);
        assert.match(await page.locator("#saved").textContent(),/Desbloqueja/);
      }else if(mode==="invalid")assert.match(await page.locator("#saved").textContent(),/rebutjat/);
      else if(mode==="time")assert.deepEqual(Object.keys(log.data),["utc"]);
      else{
        assert.deepEqual(log.writes,["mica status"]);
        const info=await page.locator("#diagnostics").textContent();
        for (const match of [/85%/,/32 MiB \/ 8 MiB/,/16 tocs/,/3960 mV/,/Xip de l’altaveuSí/,/GravadoraA punt/,/134 min/])
          assert.match(info,match);
      }
    });
  });
}

for (const kind of ["proven","mismatch","reboot","frozen","broken","stop"]) {
  test("guided board verification · "+kind,async()=>{
    const info=JSON.parse(await readFile(new URL("manifest.json",site),"utf8"));
    const mode={digest:kind==="mismatch"?"3".repeat(64):info.parts[3].sha256,[kind]:true};
    await serialScenario(mode,async page=>{
      await page.clock.install();
      await page.click("#acceptance summary");
      await page.selectOption("#duration","20");
      await page.click("#qualify");
      await page.clock.runFor(600);
      if(kind==="stop") {
        await page.locator("#stopTest").click();
      }
      await page.clock.runFor(22000);
      await page.waitForFunction(()=>window.log.closed);
      assert.ok(await page.evaluate(()=>window.log.writes.every(s=>s==="mica status"||s==="mica image")));
      assert.equal(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),true);
      if(kind==="broken"||kind==="stop"){
        assert.equal(await page.isVisible("#testResult"),false);
        assert.match(await page.textContent("#testStatus"),kind==="stop"?/aturada/:/incompleta/);
        return;
      }
      assert.equal(await page.isVisible("#testResult"),true);
      const exported=async()=>{
        const [download]=await Promise.all([page.waitForEvent("download"),page.click("#exportTest")]);
        assert.match(download.suggestedFilename(),/^micaOS-placa-.*json$/);
        return JSON.parse(await readFile(await download.path(),"utf8"));
      };
      if(kind==="proven"){
        const partial=await exported();
        assert.equal(partial.passed,false);
        assert.equal(partial.issues.length,5);
      }
      for(const check of await page.locator("#observations input").all())await check.check();
      const report=await exported();
      assert.equal(report.passed,kind==="proven");
      assert.ok(report.samples.length>=16);
      assert.equal(report.expectedImage,info.parts[3].sha256);
      assert.equal(report.imageDigest,mode.digest);
      assert.equal(report.firmwareSha256,info.parts[3].sha256);
      assert.ok(report.samples.every(s=>!("other" in s)));
      assert.ok(!JSON.stringify(report).includes("boot noise"));
      const status=await page.textContent("#testStatus");
      assert.match(status,kind==="proven"?/superades/:/Cal revisar/);
      if(kind==="mismatch")assert.match(report.issues.join(" "),/no coincideix/);
      if(kind==="reboot")assert.match(report.issues.join(" "),/reinici/);
      if(kind==="frozen")assert.match(report.issues.join(" "),/moviment/);
    });
  });
}
for (const standalone of [true,false]) test("Direct control from "+(standalone?"self-contained installer":"hosted installer")+" without a bridge or storage",async()=>{
  const page=await browser.newPage({viewport:{width:1370,height:940}});
  page.setDefaultTimeout(7500);
  const errors=[],calls=[];
  page.on("pageerror",e=>errors.push(e.message));
  page.on("console",m=>{if(/Content Security Policy|viola.*directive/.test(m.text()))errors.push(m.text().slice(0,200))});
  page.on("request",r=>{if(!["document","image","script","stylesheet"].includes(r.resourceType())&&r.url()!==origin+"latest.mica"&&!r.url().startsWith("blob:"))calls.push(r.url())});
  try{
    await page.goto(standalone?file.href:origin);
    await page.locator("#manage").click();
    await page.locator("body.direct #transports").waitFor();
    assert.equal(await page.textContent("#issue"),"");
    assert.equal(await page.locator("#screen").count(),1);
    assert.equal(await page.locator("#install").count(),0);
    await page.click('#transports [data-tab="transfer"]');
    assert(await page.isEnabled("#inspect"));
    await page.click("#usbNetworks summary");
    assert(await page.isVisible("#usbWifiBody .wnAction"));
    await page.click('#transports [data-tab="access"]');
    await page.click("#prepareNetworks");
    await page.fill("#ssid","Prova web");
    await page.fill("#wifiKey","actual-key-test");
    await page.click("#apply");
    await page.locator("#settingsInfo").filter({hasText:/aplicats/}).waitFor();
    await page.click('header [data-tab="profile"]');
    assert(await page.isHidden("#persist"));
    for(const id of ["phrase","repeat"])await page.fill("#"+id,"Només per a la prova");
    const result=page.waitForEvent("download");
    await page.click("#export");
    const contents=await readFile(await (await result).path(),"utf8");
    assert(contents.startsWith("MWEB1.")&&!contents.includes("actual-key-test"));
    await page.reload();await page.locator("body.direct").waitFor();
    assert.equal(await page.inputValue("#wifiKey"),"");
    await page.click('header [data-tab="profile"]');
    await page.setInputFiles("#archive",{name:"Prova.micaweb",mimeType:"application/octet-stream",buffer:Buffer.from(contents)});
    await page.locator("#persist").filter({hasText:/Revisa la còpia/}).waitFor();
    await page.fill("#phrase","Només per a la prova");
    page.once("dialog",d=>d.accept());
    await page.click("#persist");await page.locator('[data-page="start"]').waitFor();
    assert.equal(await page.inputValue("#ssid"),"Prova web");
    assert.equal(await page.inputValue("#wifiKey"),"actual-key-test");
    await page.click('nav [data-tab="voice"]');
    assert(await page.isVisible("#watchBridge")&&!await page.isVisible("#voiceSetup"));
    assert.equal(await page.evaluate(()=>localStorage.length+sessionStorage.length),0);
    await page.click("#connectDevice");await page.click('#transports [data-tab="transfer"]');
    for(const width of [320,390,900,1440]){
      await page.setViewportSize({width,height:856});
      assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
    }
    await page.click("#installer");await page.locator("#install").waitFor();
    assert.deepEqual(errors,[]);assert.deepEqual(calls,[]);
  }catch(e){console.error(errors,await page.title(),await page.locator("#issue, #profileReport, #watchFeedback").allTextContents());throw e}
  finally{await page.close()}
});
