// Exercise the staged Pages artifact at a real subpath. No physical devices,
// phone app, network credentials or access to the public site are required.
import assert from "node:assert/strict";
import {createHash} from "node:crypto";
import {readFile,readdir} from "node:fs/promises";
import {createServer} from "node:http";
import {test} from "node:test";
import {chromium} from "playwright-core";

const enabled=process.env.MICA_SITE_TEST==="1";
const site=new URL("../../build/site/",import.meta.url);
const types={html:"text/html; charset=utf-8",css:"text/css",js:"text/javascript",svg:"image/svg+xml",
  png:"image/png",webp:"image/webp"};
const digest=b=>createHash("sha256").update(b).digest("hex");
const message=(p,id,text)=>p.locator("#"+id).filter({hasText:text}).waitFor();
const fits=async(p,width)=>{
  await p.setViewportSize({width,height:820});
  assert.equal(await p.evaluate(()=>document.documentElement.scrollWidth),width,p.url()+" at "+width);
};
test("Hosted website",{skip:!enabled&&"Stage with tools/website.py and set MICA_SITE_TEST=1"},async t=>{
  const assets=new Map(await Promise.all((await readdir(site)).map(async name=>[name,await readFile(new URL(name,site))])));
  const firmware=assets.get("latest.mica"),expected=digest(firmware.subarray(132));
  const {site:manifest}=JSON.parse(assets.get("install.html").toString().match(/id="payload">(.+?)<\/script>/)[1]);
  assert(["candidate","stable"].includes(manifest.channel));
  assert.equal(firmware.subarray(16,48).toString("hex"),expected);
  assert(assets.get("Mica-Web.html").includes('const BOARD_HASH="'+expected+'"'));
  const server=createServer((req,res)=>{
    const u=new URL(req.url,"http://127.0.0.1");
    const file=/^\/project\/([A-Za-z0-9._-]*)$/.exec(u.pathname);
    if(!file)return res.writeHead(404).end();
    const name=file[1]||"index.html",data=assets.get(name);
    if(!data)return res.writeHead(404).end();
    const type=types[name.split(".").pop()]||"application/octet-stream";
    if(name==="latest.mica"&&req.headers.range==="bytes=0-131")
      return res.writeHead(206,{"Content-Type":type,"Content-Range":"bytes 0-131/"+data.length}).end(data.subarray(0,132));
    res.writeHead(200,{"Content-Type":type,"Content-Length":data.length}).end(data);
  });
  await new Promise(resolve=>server.listen(0,"127.0.0.1",resolve));
  t.after(()=>server.close());
  const base="http://127.0.0.1:"+server.address().port+"/project/";
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined,args:["--enable-blink-features=WebBluetooth"]});
  t.after(()=>browser.close());
  const fixture=async(t,capabilities=true)=>{
    const p=await browser.newPage({viewport:{width:375,height:812}});
    const errors=[],requests=[];
    p.setDefaultTimeout(7500);
    p.on("pageerror",error=>errors.push(error.message.slice(0,200)));
    p.on("console",m=>{if(m.type()==="error"&&/Content Security Policy|viola.*directive/i.test(m.text()))errors.push("CSP")});
    p.on("response",r=>{if(r.status()>=400)errors.push([r.status(),r.url().slice(0,160)])});
    await p.route("**/*",route=>{
      const url=route.request().url();
      if(url.startsWith(base)){requests.push(url.slice(base.length));return route.continue()}
      if(url.startsWith("blob:")||url.startsWith("data:"))return route.continue();
      errors.push("External request: "+url.slice(0,110));return route.abort();
    });
    await p.addInitScript(active=>{
      window.pickers=[];
      for(const [name,method] of [["bluetooth","requestDevice"],["serial","requestPort"]]){
        const value=active?{async [method](){
          window.pickers.push(name);
          throw new DOMException("Test chooser cancelled","NotFoundError");
        }}:undefined;
        Object.defineProperty(navigator,name,{value});
      }
    },capabilities);
    t.after(async()=>{await p.close();assert.deepEqual(errors,[])});
    return {p,requests};
  };
  for(const [language,page,headline,manage,cable] of [
    ["ca","","El teu assistent","Connecta la Mica","Connecta per USB"],
    ["es","es.html","Tu asistente","Conecta tu Mica","Conectar por USB"],
    ["en","en.html","Your assistant","Connect your Mica","Connect via USB"]
  ])await t.test(language+" · gallery, keyboard, navigation, subpath and physical USB entry",async t=>{
    const {p,requests}=await fixture(t);
    const query=language==="ca"?"":"?lang="+language;
    await p.goto(base+page);
    assert.equal(await p.getAttribute("html","lang"),language);
    assert.equal(await p.getAttribute(".languages [aria-current=page]","lang"),language);
    for (const link of await p.locator(".languages a").all())
      assert((await link.getAttribute("aria-label")).startsWith((await link.innerText()).trim()));
    assert((await p.textContent("h1")).includes(headline));
    assert.equal(await p.locator(".selector button").count(),5);
    assert.equal(await p.locator(".glass img:visible").count(),1);
    await p.locator(".selector button").first().press("ArrowLeft");
    assert.equal(await p.getAttribute(".glass img:visible","src"),"analog-"+language+".png");
    await p.keyboard.press("Home");await p.keyboard.press("ArrowRight");
    assert.equal(await p.getAttribute(".glass img:visible","src"),"chat-thread-"+language+".png");
    assert(await p.locator(".glass img").evaluateAll(images=>images.every(img=>img.complete&&img.naturalWidth===466)));
    for(const width of [320,375,640,768,1024,1440])await fits(p,width);
    const targets=await p.locator("a[href]").evaluateAll(links=>links.map(a=>a.href));
    for(const url of targets)if(url.startsWith(base)){
      const relative=new URL(url).pathname.slice("/project/".length);
      assert(assets.has(relative||"index.html"),"Missing local target "+url);
    }
    assert.equal(requests.some(r=>/\.mica|app\.js|Mica-Web|install\.html|Prova-micaOS/.test(r)),false);
    assert.deepEqual(await p.evaluate(()=>window.pickers),[]);
    assert.equal(await p.getAttribute(".actions a.primary","href"),"Mica-Web.html"+query);
    await p.click('#connect a[href$="#usb"]');
    await p.locator("#connectUSB").waitFor();
    assert.equal(await p.getByRole("heading",{level:1}).count(),1);
    assert.equal(p.url(),base+"Mica-Web.html"+query+"#usb");
    assert.equal((await p.textContent("#connectUSB")).trim(),cable);
    assert.equal(await p.getAttribute("html","lang"),language);
    await fits(p,320);
    assert.deepEqual(await p.evaluate(()=>window.pickers),[]);
    await p.click("#connectUSB");await p.locator("#cableReport.bad").waitFor();
    await p.click("#bleTab");await p.click("#connectBLE");await p.locator("#bleReport.bad").waitFor();
    assert.deepEqual(await p.evaluate(()=>window.pickers),["serial","bluetooth"]);
    assert(!await p.isVisible("#endSession"));
    await p.click("#pkBack");await message(p,"pkName",manage);
    assert.equal(await p.getAttribute("header .brand","href"),language==="ca"?"index.html":page);
    assert.equal(requests.filter(r=>r.startsWith("latest.mica")).length,0);
    await p.click("header .brand");await p.locator(".selector button").first().waitFor();
    assert.equal(await p.getAttribute("html","lang"),language);
  });
  await t.test("Localised tools keep the watch name intact, even if it matches a label",async t=>{
    const {p,requests}=await fixture(t);
    await p.goto(base+"Mica-Web.html?lang=en");
    const tab=key=>p.click("#pkNav [data-tab="+key+"]");
    await p.locator("#pkBoard").waitFor();
    await tab("agenda");
    assert.equal(await p.textContent("#mcGrid span:first-child"),"Mo");
    await tab("voice");
    assert.equal(await p.textContent("#voiceDevicePrefs"),"Set up Mica’s replies");
    await tab("notes");await p.locator("#readCableNotes").waitFor();
    await tab("settings");await p.fill("#name","Desa");await p.click("#apply");
    await tab("start");await p.click("#pkBoard [data-action=backup]");
    await message(p,"copyJSON","Save settings as JSON");
    const bluetooth=p.locator("#readFromWatch .linkBLE");
    await bluetooth.hover();
    // The global hover rule used to turn the primary button dark on dark.
    assert.equal(await bluetooth.evaluate(el=>getComputedStyle(el).backgroundColor),
      await p.locator("#copyJSON").evaluate(el=>getComputedStyle(el).backgroundColor));
    const pending=p.waitForEvent("download");
    await p.click("#copyJSON");
    const saved=JSON.parse(await readFile(await (await pending).path(),"utf8"));
    assert.equal(saved.watch.name,"Desa");
    assert.deepEqual(await p.evaluate(()=>window.pickers),[]);
    assert(!requests.some(r=>r.startsWith("latest.mica")));
  });
  await t.test("Legacy links still reach installer and manager · no forwarded secrets",async t=>{
    const {p}=await fixture(t);
    await p.goto(base+"es.html?ignored=private#actualitza");
    await p.locator("#actualitza").waitFor();
    assert.equal(p.url(),base+"install.html?lang=es#actualitza");
    await p.click('nav a[href="#install-panel"]');
    await p.locator("#install:enabled").waitFor();
    assert.equal(await p.getAttribute("html","lang"),"es");
    assert.equal((await p.textContent("#page-title")).includes("Instala"),true);
    assert.equal(await p.textContent("#releaseVersion"),manifest.version);
    assert.equal(await p.textContent("#releaseKind"),manifest.channel==="stable"?
      "Versión estable":"Candidata · Pendiente de validar en la placa");
    for(const width of [320,390,810,1080])await fits(p,width);
    await p.locator("#install-panel .manage").first().click();
    await p.locator("#pkBoard").waitFor();
    assert.equal(p.url(),base+"Mica-Web.html?lang=es");
    assert.equal(await p.getAttribute("html","lang"),"es");
    await p.goto(base+"?ignored=private#gestiona");
    await p.locator("#pkBoard").waitFor();assert.equal(p.url(),base+"Mica-Web.html");
    assert.deepEqual(await p.evaluate(()=>window.pickers),[]);
  });
  await t.test("Missing browser APIs · Wi-Fi panel, simulator and file access remain available",async t=>{
    const {p}=await fixture(t,false);
    await p.goto(base+"Mica-Web.html#usb");await p.locator("#cableHelp").waitFor();
    assert(await p.isDisabled("#connectUSB"));
    await p.click("#bleTab");assert(await p.isDisabled("#connectBLE"));
    await p.click('#transports [data-tab="access"]');
    assert.equal(await p.getAttribute("#openAP","href"),"http://192.168.4.1/");
    await p.click("#pkBack");await p.click('[data-action="catalogue"]');
    await p.locator("#shopLocal").waitFor();
    assert.equal(await p.getAttribute("#toVirtual","aria-pressed"),"true");
    await p.goto(base+"Prova-micaOS.html?lang=es");
    await p.waitForFunction(()=>document.querySelector("#screen").dataset.state&&document.querySelector("#lang").selectedIndex===1);
    await p.locator("#hint").filter({hasText:"Mantén pulsada"}).waitFor();
    assert.equal(await p.getAttribute("header .brand","href"),"es.html");
    assert.equal(new URL(await p.locator(".install").evaluate(a=>a.href)).href,base+"install.html?lang=es");
    assert.deepEqual(await p.evaluate(()=>window.pickers),[]);
  });
  await t.test("OTA is explicit and bounded · signature, download, corrupt data and no device writes",async t=>{
    const {p,requests}=await fixture(t);
    await p.goto(base+"Mica-Web.html#update");await p.locator("#fwUse").waitFor();
    assert.equal(requests.includes("latest.mica"),false);
    await p.click("#fwUse");await message(p,"fwReview",expected.slice(0,8));
    assert.match(await p.textContent("#fwReview"),/Signatura vàlida/);
    const event=p.waitForEvent("download");
    await p.click("#fwSave");const file=await event;
    assert.equal(digest(await readFile(await file.path())),digest(firmware));
    const corrupt=Buffer.from(firmware);corrupt[1030]^=1;
    await p.route("**/latest.mica",route=>route.fulfill({body:corrupt}));
    await p.click("#fwUse");await p.locator("#fwReview.bad").waitFor();
    assert.match(await p.textContent("#fwReview"),/empremta/);
    assert.match(await p.textContent("#fwUSB"),/Comprova/);
    await p.route("**/latest.mica",route=>route.fulfill({body:Buffer.alloc(0x480000+133)}));
    await p.click("#fwUse");await message(p,"fwReview","No s’ha pogut baixar");
    assert.deepEqual(await p.evaluate(()=>window.pickers),[]);
  });
});
