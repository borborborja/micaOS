import {panelTab} from "../fixtures/panel.mjs";
import assert from "node:assert/strict";
import {test} from "node:test";
import {readFile} from "node:fs/promises";
import {createHash} from "node:crypto";
import {crc32} from "node:zlib";
import {chromium} from "playwright-core";
import create from "../../simulator/runtime.js";
import Mica from "../../sdk/mica.js";
import {laboratory} from "../fixtures/live.mjs";

const load=async path=>readFile(new URL("../../"+path,import.meta.url));
const sample=async path=>Mica.compile((await load("designs/"+path)).toString());
const epoch=Date.UTC(2026,8,19,10,8,17)/1000;
const digest=(g,ptr)=>createHash("sha256").update(new Uint8Array(g.memory.buffer,ptr,466*466*4)).digest("hex");
async function watch(offline=false){
  const g=await create(await load(offline?"build/simulator/mica.wasm":"build/simulator/web.wasm"),epoch);
  const tick=ms=>{while(ms>100){g.render(100);ms-=100}return g.render(ms)};
  const tap=(x,y)=>{g.pointer(x,y,1);tick(70);g.pointer(x,y,0);tick(100)};
  const boot=(n,down=60)=>{for(let i=0;i<n;++i){g.key(0,1);tick(down);g.key(0,0);tick(60)}};
  const prefs=()=>new Int32Array(g.memory.buffer,g.getSettings(),22);
  const options=(settings,targets={})=>{
    const v=prefs();
    for(const [key,value] of Object.entries(settings))v[key]=value;
    for(const [k,id] of Object.entries(targets)){
      const dest=new Uint8Array(g.memory.buffer,g.keyApp(+k),13);
      dest.fill(0);dest.set(Buffer.from(id));
    }
    assert.equal(g.applySettings(epoch),1);tick(80);
  };
  const send=bytes=>{
    new Uint8Array(g.memory.buffer,g.shopBuffer(),172).set(bytes);
    assert.equal(g.shopSend(bytes.length),1);
  };
  const reply=()=>{
    tick(40);const ptr=g.shopRead();
    if(!ptr)return "";
    const bytes=Buffer.from(g.memory.buffer,ptr,144);
    return bytes.toString("utf8",0,bytes.indexOf(0));
  };
  let id=91723420;
  const install=(d,kind=d.kind==="face"?"F":"A")=>{
    const key=String(++id);
    send(Buffer.from("@+"+key+kind+d.size.toString(16).padStart(4,"0")+d.crc));
    for(let i=0;i<d.size;i+=158)send(Buffer.concat([Buffer.from("@:"+key+i.toString(16).padStart(4,"0")),d.bytes.slice(i,i+158)]));
    send(Buffer.from("@="+key));assert.equal(reply(),"@"+key+"?");
    tick(650);tap(315,338);
    assert.equal(reply(),"@"+key+"+");tick(150);
  };
  const swipe=(y0,y1,x0=233,x1=x0)=>{
    g.pointer(x0,y0,1);tick(56);
    for(let i=1;i<=12;i++){
      g.pointer(x0+(x1-x0)*i/12,y0+(y1-y0)*i/12,1);
      tick(18);
    }
    tick(80);g.pointer(x1,y1,0);tick(760);
  };
  return {g,tick,tap,boot,options,prefs,install,send,reply,swipe};
}

test("MICA2 on the watch core · isolated ambient preview, minute cache, seconds, saver and taps",async()=>{
  const {g,tick,install,options,tap}=await watch();
  const calm=await sample("faces/marea.micaface"),seconds=await sample("faces/meridia.micaface");
  const load=d=>{new Uint8Array(g.memory.buffer,g.previewBuffer(),d.size).set(d.bytes);assert(g.previewStart(d.size,0))};
  const frame=(page,time,mode=0)=>digest(g,g.previewFrame(32,page,time,74,mode));
  load(seconds);
  assert.notEqual(frame(0,31013),frame(0,31014));
  assert.equal(frame(0,31013,1),frame(0,31014,1));
  assert.notEqual(frame(0,31013),frame(1,31013));
  assert.equal(frame(1,31013),frame(1,31014));
  assert.equal(g.previewTap(233,210,50),-1);
  assert.equal(g.dial(),0);assert.equal(g.webSize(10),0);
  load(calm);
  assert.equal(frame(0,31013),frame(0,31014));
  assert.notEqual(frame(0,31013),frame(0,31073));
  assert.equal(g.previewTap(188,220,900),2);
  assert.equal(g.webIntent(),0);
  install(calm);assert.equal(g.dial(),4);
  const n=g.sceneReads(0),snap=digest(g,tick(40));
  assert(n>0);
  assert.equal(digest(g,tick(3100)),snap);
  assert.equal(g.sceneReads(0),n);
  install(seconds);assert.equal(g.dial(),5);tick(500);
  const n2=g.sceneReads(0);tick(2400);
  assert(g.sceneReads(0)-n2>=2 && g.sceneReads(0)-n2<=3);
  options({12:1});tick(220);
  const n3=g.sceneReads(0);tick(2100);assert.equal(g.sceneReads(0),n3);
  options({12:0,2:4});tap(188,220);tick(1300);
  assert.equal(g.webIntent(),1);
});

test("BOOT recognizer on the watch core · wait for triple, hold once, cancel, lock and expiry",async()=>{
  const {g,tick,boot,options,prefs}=await watch();
  assert.deepEqual([prefs()[7],prefs()[19],prefs()[20]],[0,11,13]);
  options({7:12,19:13,20:14});
  boot(2);tick(210);assert.equal(g.dial(),0);
  boot(1);tick(530);assert.equal(g.dial(),0);assert.equal(prefs()[13],1);
  boot(2);tick(500);assert.equal(g.dial(),1);
  boot(2);g.cancelButtons();tick(500);assert.equal(g.dial(),1);
  g.key(0,1);tick(800);assert.equal(prefs()[12],0);
  tick(250);assert.equal(prefs()[12],1);
  tick(2700);g.key(0,0);tick(800);
  assert.equal(prefs()[12],1);assert.equal(g.dial(),1);
  boot(2);g.key(1,2);tick(800);assert(g.state()&4096);
  boot(3);tick(600);assert.equal(g.dial(),1);assert.equal(prefs()[13],1);
  assert(!(g.state()&4096),"BOOT alone wakes an unprotected watch, without a second gesture");
  options({7:15,19:15,20:15});
  boot(2);tick(600);boot(3);tick(600);boot(1,1450);tick(600);
  assert.equal(g.dial(),1);assert.equal(prefs()[13],1);assert.equal(g.webIntent(),0);
});
test("Power menu · hold both keys, lock, raise, BOOT and quick settings",async()=>{
  const {g,tick,tap,boot}=await watch(true);
  g.key(1,3);g.key(0,1);tick(1490);
  assert.equal(g.powerMenuOpen(),0);
  g.key(1,2);tick(60);g.key(0,0);g.key(1,4);tick(700);
  assert.equal(g.powerMenuOpen(),1);
  tap(143,286);tick(700);
  assert.equal(g.powerMenuOpen(),0);
  assert(g.state()&4096);
  assert.equal(g.state()>>13&7,3);
  g.action(31);tick(160);
  assert.equal(g.state()>>13&7,0);
  assert(g.state()&4096,"raising the watch does not unlock it");
  boot(1);tick(550);
  assert.equal(g.state()&4096,0);
  g.action(43);tick(750);tap(344,97);tick(80);
  assert.equal(g.powerMenuOpen(),1);
  tap(233,372);tick(80);
  assert.equal(g.powerMenuOpen(),0);
});
test("BOOT voice command · speak and send by releasing, by click or by timeout",async()=>{
  for(const key of [7,19,20]){
    const {g,tick,boot,options}=await watch();
    options({[key]:4});
    if(key===20) {g.key(0,1);tick(2300)}
    else {boot(key===7?2:3);tick(1500)}
    assert.equal(g.webIntent(),2,"listening after gesture "+key);
    if(key===20){g.key(0,0);tick(100)}
    else if(key===19)tick(15300);
    else boot(1);
    assert.equal(g.webIntent(),3,"sent once");
    assert(!(g.state()&4096));
  }
});
test("BOOT by app ID · preview has no side effects, tap, leave, reopen and replace slot",async()=>{
  const {g,tick,tap,boot,install,options,send,reply}=await watch();
  const pot=await sample("apps/pot.micaapp");
  install(pot);options({7:16},{0:"pot"});boot(2);tick(1300);
  assert.equal(g.shopPage(),0);
  const euros=g.sceneVar(0);
  tap(364,197);assert.equal(g.sceneVar(0),euros+1);
  tap(233,399);assert.equal(g.scenePage(),1);
  tap(233,395);tick(1100);assert.equal(g.shopPage(),-1);
  boot(2);tick(1300);assert.equal(g.scenePage(),1);assert.equal(g.sceneVar(0),euros+1);
  g.action(20);tick(1400);assert.equal(g.shopPage(),-1);
  send(Buffer.from("@-0007d0ac0"+pot.crc));assert.equal(reply(),"@0007d0ac?");
  tick(650);tap(315,338);assert.equal(reply(),"@0007d0ac+");tick(130);
  install(await sample("apps/ritme.micaapp"));
  boot(2);tick(1300);assert.equal(g.shopPage(),-1);
  install(pot);boot(2);tick(1300);
  assert.equal(g.shopPage(),1);assert.equal(g.scenePage(),0);assert.equal(g.sceneVar(0),euros);
});
test("Llanterna · normal app, all 9 beams, hidden controls, pause and relaunch via BOOT", async()=>{
  const {g,tick,tap,boot,install,options,prefs}=await watch();
  const lamp=await sample("apps/llanterna.micaapp");
  assert(lamp.size<2048&&!lamp.seconds);
  const frames=new Set();
  for(let mode=0;mode<3;mode++)for(let level=1;level<=3;level++){
    new Uint8Array(g.memory.buffer,g.previewBuffer(),lamp.size).set(lamp.bytes);
    assert(g.previewStart(lamp.size,0));
    const draw=now=>new Uint8Array(g.memory.buffer,g.previewFrame(now,-1,6000,75,1),466*466*4);
    draw(1);g.previewTap(137+96*mode,160,50);
    for(let i=3;i>level;i--)g.previewTap(132,260,50);
    draw(5049);assert.equal(g.previewPage(),0);
    const screen=draw(5050);
    assert.equal(g.previewPage(),1);
    const rgb=Array.from(screen.slice(0,3));
    assert(rgb[0]>25);
    if(!mode)assert(Math.abs(rgb[2]-rgb[0])<5);
    if(mode===1)assert(rgb[0]>rgb[1]&&rgb[1]>rgb[2]);
    if(mode===2)assert.equal(rgb[1]+rgb[2],0);
    if(mode===0&&level===3)assert.deepEqual(rgb,[255,255,255]);
    for(let j=0;j<screen.length;j+=4){
      if(screen[j]!==rgb[0]||screen[j+1]!==rgb[1]||screen[j+2]!==rgb[2])assert.fail("non-uniform beam");
    }
    frames.add(String(rgb));
    draw(60050);assert.equal(g.previewPage(),2);
    draw(3660050);assert.equal(g.previewPage(),2);
  }
  assert.equal(frames.size,9);
  install(lamp);options({7:16,5:4},{0:"llanterna"});
  const before=Array.from(prefs());
  boot(2);tick(1350);
  assert.equal(g.scenePage(),0);assert.equal(g.shopPage(),0);
  tap(329,160);tap(132,260);tap(132,260);tap(132,260);
  assert.deepEqual([g.sceneVar(0),g.sceneVar(1)],[2,1]);
  tick(5100);assert.equal(g.scenePage(),1);
  const reads=g.sceneReads(1);tick(2500);assert.equal(g.sceneReads(1),reads);
  tap(233,233);assert.equal(g.scenePage(),0);
  tap(233,365);assert.equal(g.scenePage(),2);
  tap(233,285);assert.equal(g.scenePage(),0);
  tap(233,80);assert.equal(g.scenePage(),1);
  tick(55200);assert.equal(g.scenePage(),2);
  tap(233,373);tick(1150);assert.equal(g.shopPage(),-1);
  boot(2);tick(1200);
  assert.deepEqual([g.scenePage(),g.sceneVar(0),g.sceneVar(1)],[0,2,1]);
  assert.deepEqual(Array.from(prefs()),before);
});

test("Bluetooth shortcut closes the active Wi-Fi panel on either QR page",async()=>{
  for(const page of [2,3]){
    const {g,tick,tap}=await watch(true);
    tick(750);g.action(6);tick(1550);
    if(g.portalStage()===1){tap(233,303);tick(650);}
    if(page===3)tap(233,190);
    assert.equal(g.portalStage(),page);
    assert.equal(g.voiceState()&128,0);
    tap(281,422);tick(1800);
    assert.equal(g.portalStage(),0);
    assert.equal(g.voiceState()&128,0);
    assert(g.pairing() && g.pocketAction(1,g.pairing()));
    assert.equal(g.voiceState()&128,128);
  }
});

test("Bluetooth · cancel keeps the PIN, confirmation renews it and allows a new connection",async()=>{
  const {g,tick,tap}=await watch(true);
  tick(750);g.action(42);tick(1600);
  const first=g.pairing();
  assert(first);
  tap(233,269);tap(233,386);tick(500);
  assert.equal(g.pairing(),first);
  tap(233,269);tap(233,309);tick(1200);
  const next=g.pairing();
  assert(next && next!==first);
  assert(!g.pocketAction(1,first));
  assert(g.pocketAction(1,next));
  assert(g.pocketAction(2,0));tick(1500);
  assert.equal(g.pairing(),0);
  tap(233,206);tick(500);
  assert(g.pairing() && g.pocketAction(1,g.pairing()));
});

test("Bluetooth · first setup opens the PIN and the watch can restart an expired pairing",async()=>{
  const {g,tick,tap,boot}=await watch(true);
  tick(750);g.action(39);tick(350);
  // Remove the sample network from the simulated watch through its W1 panel.
  g.action(6);tick(1550);
  assert.equal(g.portalStage(),2);
  const blank=Uint8Array.of(87,1,0,1,0,1,0,0,0);
  new Uint8Array(g.memory.buffer,g.netBuffer(),blank.length).set(blank);
  assert(g.netApply(blank.length));
  tap(166,422);tick(1450);g.action(40);tick(1600);
  assert(g.state()&256);
  tap(310,294);tick(1400);
  const pin=g.pairing();
  assert(pin);
  tick(180500);assert.equal(g.pairing(),0);
  boot(1);tick(1400);
  tap(233,206);tick(1300);
  assert(g.pairing() && pin!==g.pairing());
  assert(g.pocketAction(1,g.pairing()));
});

function scrollSettings(g,tick){
  g.pointer(233,365,1);tick(60);
  for(let y=350;y>100;y-=18){g.pointer(233,y,1);tick(20)}
  g.pointer(233,100,1);tick(60);g.pointer(233,100,0);tick(650);
}
test("Ajustos · watch diagnostics require local consent, accept a marker and clear on stop",async()=>{
  const {g,tick,tap}=await watch(true);
  tick(750);g.action(39);tick(350);
  g.action(9);tick(1550);
  for(let n=0;n<3;n++)scrollSettings(g,tick);
  tap(233,222);tick(1200); // Diagnòstic, between Idioma and Còpies d’àudio
  assert.equal(g.diagnosticCount(),0);
  tap(233,176);tick(800);
  const first=g.diagnosticCount();
  assert(first>=15 && first<192,"watch snapshot missing");
  tap(233,324);tick(200);
  assert(g.diagnosticCount()>first);
  tap(233,176);tick(500);
  assert.equal(g.diagnosticCount(),0);
});
test("Ajustos · the OpenClaw node links back to Bluetooth and only shows the PIN on request",async()=>{
  const {g,tick,tap}=await watch(true);
  tick(750);g.action(39);tick(350);
  g.action(9);tick(1550);
  scrollSettings(g,tick);
  tap(233,311);tick(1200); // Node OpenClaw
  assert.equal(g.pairing(),0);
  tap(233,318);tick(1300); // Bluetooth
  assert.equal(g.pairing(),0);
  tap(233,206);tick(1300);
  assert(g.pairing() && g.pocketAction(1,g.pairing()));
});

// Scroll to the hard stop so rows inserted above BOOT do not change the
// target. BOOT is the third row from the end, above Sistema and Formata.
const settingsSwipes=5,bootRow=64;
test("Ajustos opened with BOOT · scroll, tap the three rows and launch the selected app",async()=>{
  const {g,tick,tap,install,prefs,options,boot}=await watch();
  install(await sample("apps/pot.micaapp"));
  options({19:10});boot(3);tick(1550);
  for(let n=0;n<settingsSwipes;++n)scrollSettings(g,tick);
  tick(950);tap(233,bootRow);tick(1200);
  tap(99,136);tap(370,234);tap(99,332);tick(300);
  assert.deepEqual([prefs()[7],prefs()[19],prefs()[20]],[16,11,12]);
  assert.equal(Buffer.from(g.memory.buffer,g.keyApp(0),3).toString(),"pot");
  boot(2);tick(1950);
  assert.equal(g.shopPage(),0);
});

async function canvasTap(page,canvas,x,y){
  await canvas.scrollIntoViewIfNeeded();
  const b=await canvas.boundingBox();
  await page.mouse.click(b.x+x*b.width/466,b.y+y*b.height/466);
}
async function confirmWatch(page,studio){
  await studio.locator("#status").filter({hasText:/Confirma el canvi/}).waitFor();
  await page.locator('#screen[data-app="-2"]').waitFor();
  await page.waitForTimeout(740);
  await canvasTap(page,page.locator("#screen"),315,338);
  await page.locator('#screen[data-app="-2"]').waitFor({state:"detached"});
  await studio.locator("#sync:enabled").waitFor();
}
async function offline(t,hash,width){
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN});
  const page=await browser.newPage({offline:true,viewport:{width,height:858},isMobile:width<500,hasTouch:true});
  page.setDefaultTimeout(7500);
  const errors=[];
  page.on("pageerror",err=>errors.push(err.message));
  page.on("request",r=>{if(!/^(?:file|blob|data):/.test(r.url()))errors.push(r.url().slice(0,40))});
  t.after(async()=>{await browser.close();assert.deepEqual(errors,[])});
  await page.goto(new URL("../../build/Prova-micaOS.html#"+hash,import.meta.url).href);
  return page;
}

test("The compact design preview leaves all five tabs visible and switching back reveals the watch",async t=>{
  const page=await offline(t,"crea",366);
  const settle=()=>page.evaluate(()=>new Promise(r=>requestAnimationFrame(()=>requestAnimationFrame(()=>r()))));
  const visibleNav=async()=>{
    await page.locator("#designPreview").waitFor();
    await settle();
    const [bar,stage]=await Promise.all([page.locator("nav").boundingBox(),page.locator("section#stage").boundingBox()]);
    assert.ok(bar.y>=stage.y+stage.height-1,"sticky preview covers navigation");
    assert.ok(bar.y+bar.height<=page.viewportSize().height);
    assert.equal(await page.locator("nav button").count(),5);
  };
  await visibleNav();
  for(const [width,height] of [[320,640],[390,844],[768,1024]]){
    await page.setViewportSize({width,height});
    await page.evaluate(()=>window.scrollTo(0,document.documentElement.scrollHeight));
    await page.click("#liveWatch");await settle();
    const screen=await page.locator("#screen").boundingBox();
    assert.ok(screen.y>=0&&screen.y+screen.height<=height);
    await page.click("#tryDrawing");await visibleNav();
    await page.click("#expandDrawing");await visibleNav();
    await page.click("#expandDrawing");await visibleNav();
    await page.locator("nav [data-tab='start']").click();
    await page.click("#tryDesigns");await visibleNav();
  }
});

test("Crea offline at phone width · preview, undo, download, import, reject, install, activate, remove",async t=>{
  const page=await offline(t,"crea",366);
  const host=page.locator("#tryStudio"),get=s=>host.locator(s);
  const choose=async id=>get("[data-design="+id+"]").click();
  await get("[data-design=pot]").waitFor();
  assert.equal(await get("#designSamples button").count(),7);
  assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
  await choose("pot");
  await canvasTap(page,page.locator("#bezel #designPreview"),233,399);
  assert.equal(await get("#designPage").inputValue(),"1");
  assert.equal(await page.locator("#screen").getAttribute("data-app"),null);
  await choose("marea");
  await get("#designPage").selectOption("1");
  await get("#designTitle").fill("Badia");
  await get("#designId").fill("badia");
  await get("#designVersion").fill("3");
  await get("#designPalette input").first().evaluate(c=>{c.value="#ff8844";c.dispatchEvent(new Event("input"))});
  const draft=await get("#designSource").inputValue();
  const info=Mica.compile(draft);
  assert.equal(info.id,"badia");assert.equal(info.revision,3);assert.equal(info.title,"Badia");
  assert.equal(Object.values(info.source.palette)[0],"#ff8844");
  await choose("radar");await get("#designUndo").click();
  assert.equal(await get("#designSource").inputValue(),draft);
  const [file]=await Promise.all([page.waitForEvent("download"),get("#designSave").click()]);
  assert.equal(file.suggestedFilename(),"badia.micaface");
  assert.equal(await readFile(await file.path(),"utf8"),draft);
  await get("#designAdvanced summary").click();
  await get("#designSource").fill(draft.replace('"face"','"script"'));
  await get("#designIssue.problem").waitFor();
  assert(await get("#designInstall").isDisabled());assert(await get("#designSave").isDisabled());
  await get("#designFile").setInputFiles(await file.path());
  await get("#designIssue:not(.problem)").waitFor();
  for(const id of ["badia","meridia"]){
    if(id!=="badia")await choose(id);
    assert.equal(await get("#designId").inputValue(),id);
    await get("#designInstall").click();await confirmWatch(page,host);
    await get("#designInstall").filter({hasText:"Esfera activa"}).waitFor();
  }
  assert.equal(await page.locator("#dial").evaluate(c=>String(c.selectedIndex)),"5");
  await get("#faceShelf button").filter({hasText:"Activa"}).click();
  await confirmWatch(page,host);
  assert.equal(await page.locator("#dial").evaluate(c=>String(c.selectedIndex)),"4");
  await get("#faceShelf .danger").first().click();await confirmWatch(page,host);
  assert.equal(await page.locator("#dial").evaluate(c=>String(c.selectedIndex)),"0");
  assert.equal(await get("#faceShelf .danger").count(),1);
});

test("AP portal · preserve pending shortcut, list a new app and save three gestures",async t=>{
  const page=await offline(t,"panell",1200);
  for(const n of [1,2])await page.locator('#ap[data-step="'+n+'"] #proceed').click();
  await page.locator('#ap[data-step="3"]').waitFor();
  const doc=page.frameLocator("#preview"),host=doc.locator("#studio");
  const pin=(await page.locator("#screen").getAttribute("aria-label")).match(/\d{6}/)[0];
  await doc.locator("#pin").fill(pin);
  await doc.locator("#login button").click();
  await doc.locator("#panel").waitFor();
  await panelTab(page,"settings");
  const field=s=>doc.locator("[name="+s+"]");
  await field("hold").selectOption("4");
  await field("swipes").selectOption({index:2});
  await panelTab(page,"start");
  await doc.locator("[data-action=workshop]").click();
  await host.locator("#designsTab").click();
  assert.equal(await host.locator("#backupRemote").evaluate(node=>node.shadowRoot),null);
  await host.locator("[data-design=pot]").click();
  assert(!(await host.locator("#designDisplay").isVisible()));
  await host.locator("#designInstall").click();await confirmWatch(page,host);
  await panelTab(page,"settings");
  assert.equal(await field("hold").inputValue(),"4");
  assert.equal(await field("swipes").evaluate(e=>e.selectedIndex),2);
  await field("shortcut").selectOption("app.pot");await field("triple").selectOption("12");
  await doc.locator("#profile #save").click();await doc.getByText(/Ajustos desats/).waitFor();
  assert.equal(await field("swipes").evaluate(e=>e.selectedIndex),2);
  assert.equal(await page.locator("#swipes").evaluate(e=>e.selectedIndex),2);
  for(const [key,value] of [["hold","4"],["triple","12"],["shortcut","app.pot"]])
    assert.equal(await field(key).inputValue(),value);
  // The simulator must not offer to take a real user's WebDAV password.
  await doc.locator("[data-tab=notes]").click();
  await doc.locator("#notes [data-workshop=backup]").click();
  const copies=host.locator("#backupRemote");
  await copies.locator("#notice.bad").filter({hasText:/Mica física/}).waitFor();
  assert(await copies.locator("#editPanel").isHidden());
  await panelTab(page,"settings");
  await doc.locator("#profile #save").waitFor();
});

test("Mica Web · set BOOT from Ajustos, switch face and open a user app",async()=>{
  await laboratory(async({page,tap,tab})=>{
    const host=page.locator("#studio"),view=page.locator("#view");
    await tab("studio");await host.locator("#designsTab").click();
    await host.locator("[data-design=pot]").click();
    await host.locator("#designInstall").click();
    await view.filter({hasText:"Revisa el canvi"}).waitFor();
    await page.waitForTimeout(760);await tap(315,338);
    await host.locator("#designInstall").filter({hasText:"Instal·lada"}).waitFor();
    await tab("settings");
    await page.locator("#buttonOptions summary").click();
    await page.selectOption("#shortcut","app.pot");
    await page.selectOption("#triple","12");
    await page.selectOption("#hold","4");
    await page.click("#apply");
    await page.locator("#settingsInfo").filter({hasText:"Ajustos aplicats"}).waitFor();
    await page.locator("#boot").click({clickCount:3,delay:58});
    await view.filter({hasText:"Esfera · Halo"}).waitFor();
    await page.dblclick("#boot",{delay:65});
    await view.filter({hasText:"El pot"}).waitFor();
    assert.equal(await page.locator("#shortcut").inputValue(),"app.pot");
    assert.equal(await page.locator("#triple").inputValue(),"12");
    assert.equal(await page.locator("#hold").inputValue(),"4");
  });
});
test("Visual layers · drag and cancel, keyboard, formula protection, ordering, ambient and app pages",async t=>{
  const page=await offline(t,"crea",1350),get=s=>page.locator("#tryStudio").locator(s);
  const read=async()=>Mica.compile(await get("#designSource").inputValue()).source;
  const pick=async n=>get("#layerPicker").selectOption(String(n));
  const select=async id=>get("[data-design="+id+"]").click();
  await select("marea");
  const original=await read();
  await get("#layerEdit").click();
  await pick(5);
  assert.match(await get("#layerHelp").innerText(),/fórmula/);
  const canvas=page.locator("#bezel #designPreview");
  await canvas.press("ArrowRight");
  assert.deepEqual(await read(),original);
  await get("#layerType").selectOption("circle");
  await get("#layerAdd").click();
  assert.equal((await read()).layers[6].type,"circle");
  const initial=await read();
  await canvas.scrollIntoViewIfNeeded();
  const rect=await canvas.boundingBox(),x=rect.x+rect.width/2,y=rect.y+rect.height/2;
  for(const cancel of [true,false]){
    await page.mouse.move(x,y);await page.mouse.down();
    await page.mouse.move(x+rect.width*0.18,y-rect.width*0.1,{steps:7});
    assert(await get("#designSave").isDisabled());
    if(cancel)await page.keyboard.press("Escape");
    await page.mouse.up();
    assert(!(await get("#designSave").isDisabled()));
    if(cancel)assert.deepEqual(await read(),initial);
  }
  const pos=(await read()).layers[6];
  assert(Math.abs(pos.x-317)<=2&&Math.abs(pos.y-186)<=2);
  await canvas.press("Shift+ArrowLeft");
  assert.equal((await read()).layers[6].x,pos.x-10);
  await get("#layerUndo").click();
  assert.deepEqual((await read()).layers[6],pos);
  const r=get("#layer-r");
  await r.fill("battery + 1");await r.press("Enter");
  assert.equal((await read()).layers[6].r,"battery + 1");
  await r.fill("window()");await r.press("Enter");
  assert.match(await get("#layerHelp").innerText(),/conservat/);
  assert.equal((await read()).layers[6].r,"battery + 1");
  await get("#layerInspector button").filter({hasText:"Endavant"}).click();
  assert.equal((await read()).layers[7].r,"battery + 1");
  await get("#layerInspector button").filter({hasText:"Elimina"}).click();
  assert.deepEqual((await read()).layers,original.layers);
  await get("#designPage").selectOption("1");
  assert.equal(await get("#layerType option[value=rect]").count(),0);
  await get("#layerType").selectOption("line");await get("#layerAdd").click();
  assert.equal((await read()).ambient[1].type,"line");
  await canvas.press("ArrowUp");
  assert.equal((await read()).ambient[1].y2,232);
  await select("ritme");assert(!(await get("#layerInspector").isVisible()));
  await get("#designPage").selectOption("1");await get("#layerEdit").click();
  await get("#layerType").selectOption("text");await get("#layerAdd").click();
  await get("#layer-text").fill("Hola!");await get("#layer-text").press("Enter");
  assert.equal((await read()).screens[1].layers[1].text,"Hola!");
  await get("#layerEdit").click();assert.equal(await get("#designPage").inputValue(),"0");
  assert.equal(await page.locator("#screen").getAttribute("data-app"),null);
});
test("Offline BOOT controls · narrow layout, install an app and try two gestures immediately",async t=>{
  const page=await offline(t,"boto",320),boot=page.locator("#boot");
  await page.locator("#demoBoot[open] #demo-shortcut").waitFor();
  assert.equal(await page.inputValue("#demo-shortcut"),"0");
  assert.equal(await page.inputValue("#demo-triple"),"11");
  assert.equal(await page.inputValue("#demo-hold"),"13");
  assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
  await page.selectOption("#demo-triple","12");await page.selectOption("#demo-hold","4");
  await page.locator("#keyVoice").waitFor();
  await page.click("nav [data-tab=studio]");
  await page.locator("#tryStudio #designsTab:enabled").click();
  const host=page.locator("#tryStudio");
  await host.locator("[data-design=pot]").click();
  await host.locator("#designInstall").click();await confirmWatch(page,host);
  await page.click("#leaveStudio");
  await page.selectOption("#demo-shortcut","app.pot");
  assert.match(await boot.getAttribute("title"),/El pot\nTres clics · Esfera següent\nMantén · Ordre de veu/);
  assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
  await page.click("#testBoot");
  assert(await boot.evaluate(b=>document.activeElement===b && b.getBoundingClientRect().bottom<=innerHeight));
  await page.waitForTimeout(730);
  await boot.click({clickCount:3,delay:58});
  await page.locator("#page").filter({hasText:"Halo"}).waitFor();
  await boot.dblclick({delay:63});
  await page.locator("#page").filter({hasText:"El pot"}).waitFor();
  assert.equal(await page.inputValue("#demo-shortcut"),"app.pot");
});
test("Offline BOOT controls · the three settings reflect changes from the round touchscreen",async t=>{
  const page=await offline(t,"boto",1380);
  const canvas=page.locator("#screen");
  await page.click('[data-route="9"]');await page.waitForTimeout(1140);
  await canvas.scrollIntoViewIfNeeded();
  const b=await canvas.boundingBox();
  const move=y=>page.mouse.move(b.x+b.width/2,b.y+y*b.height/466);
  for(let n=0;n<settingsSwipes;n++){
    await move(365);await page.mouse.down();await page.waitForTimeout(60);
    for(let y=350;y>100;y-=18){await move(y);await page.waitForTimeout(17)}
    await page.mouse.up();await page.waitForTimeout(610);
  }
  await canvasTap(page,canvas,233,bootRow);await page.waitForTimeout(965);
  for(const [x,y,key,action] of [[370,136,"shortcut","1"],[370,234,"triple","12"],[99,332,"hold","12"]]){
    await canvasTap(page,canvas,x,y);
    await page.waitForFunction(([key,value])=>document.querySelector("#demo-"+key).value===value,[key,action]);
  }
  assert.match(await page.getAttribute("#boot","title"),/Dos clics · Gravadora/);
});
test("Panells · short pull cancels, 3 layouts, all built-in faces, MICA2, lock and navigation",async()=>{
  const {g,tick,tap,swipe,options,prefs,install}=await watch();
  tick(800);
  swipe(58,89);
  assert(g.state()&256);assert.equal(g.panelPage(),0);
  for(const face of [0,1,2,3]){
    options({2:face});
    swipe(39,350);assert.equal(g.panelPage(),1);assert.equal(g.dial(),face);
    swipe(420,123);assert.equal(g.panelPage(),0);assert(g.state()&256);
  }
  swipe(364,90);assert(g.state()&512);
  g.action(20);tick(1200);
  install(await sample("faces/radar.micaface"));
  assert.equal(g.dial(),4);
  options({21:1});
  swipe(364,86);assert.equal(g.panelPage(),3);assert.equal(g.alertCount(),0);
  swipe(35,296);assert(g.state()&256);
  swipe(95,342);assert.equal(g.panelPage(),1);
  tap(105,286);tick(1750);assert(g.state()&512);
  g.action(20);tick(1200);options({21:2});
  swipe(56,354);assert.equal(g.panelPage(),3);
  tap(233,112);assert.equal(g.panelPage(),1);
  g.key(1,2);tick(840);
  assert(g.state()&4096);assert.equal(g.panelPage(),0);
  swipe(35,322);assert.equal(g.panelPage(),0);assert(g.state()&4096);
  g.key(1,2);tick(850);assert(!(g.state()&4096));
  swipe(377,67);assert(g.state()&512);
  prefs()[21]=3;
  assert.equal(g.applySettings(epoch),0);assert.equal(g.swipes(),2);
});

test("Panells · brightness taps/drag, quiet, saver, shortcuts, protected launch and voice tap",async()=>{
  const {g,tick,tap,swipe,prefs,options,install}=await watch();
  tick(730);
  install(await sample("apps/pot.micaapp"));
  options({7:16,19:12,20:4,17:5},{0:"pot"});
  swipe(38,380);
  tap(130,382);assert.equal(prefs()[17],4);
  swipe(382,382,162,326);assert.equal(prefs()[17],8);assert.equal(g.panelPage(),1);
  tap(336,382);assert.equal(prefs()[17],8);
  tap(233,187);assert.equal(prefs()[13],1);
  tap(361,187);assert.equal(prefs()[12],1);
  tap(233,187);tap(361,187);assert.equal(prefs()[12]+prefs()[13],0);
  swipe(212,212,350,112);assert.equal(g.panelPage(),2);
  tap(230,133);tick(1700);assert.equal(g.shopPage(),0);
  g.action(20);tick(1200);swipe(36,380);tap(233,286);tap(233,218);
  tick(1000);assert.equal(g.dial(),1);assert(g.state()&256);
  swipe(48,354);tap(233,286);tap(233,302);
  tick(1900);assert.equal(g.webIntent(),2);
  g.key(0,1);tick(80);g.key(0,0);tick(120);
  assert.equal(g.webIntent(),3);
});

test("Llanterna · resident version, BOOT, installed override and restoration without consuming a slot",async()=>{
  const {g,tick,tap,swipe,boot,install,options,prefs,send,reply}=await watch();
  tick(700);
  options({7:16},{0:"llanterna"});
  const before=Array.from(prefs());
  swipe(45,355);tap(105,187);tick(1550);
  assert.equal(g.shopPage(),8);assert.equal(g.scenePage(),0);
  tap(233,160);tap(132,260);tap(233,365);tap(233,373);tick(1080);
  boot(2);tick(1300);
  assert.deepEqual([g.shopPage(),g.sceneVar(0),g.sceneVar(1)],[8,1,2]);
  assert.deepEqual(Array.from(prefs()),before);
  g.action(20);tick(1200);
  const lamp=await sample("apps/llanterna.micaapp");
  install(lamp);swipe(44,380);tap(105,187);tick(1550);
  assert.deepEqual([g.shopPage(),g.sceneVar(0),g.sceneVar(1)],[0,0,3]);
  g.action(20);tick(1300);
  send(Buffer.from("@-0007d0ac0"+lamp.crc));assert.equal(reply(),"@0007d0ac?");
  tick(650);tap(315,338);assert.equal(reply(),"@0007d0ac+");tick(400);
  boot(2);tick(1400);
  assert.deepEqual([g.shopPage(),g.sceneVar(0),g.sceneVar(1)],[8,1,2]);
});

test("Panells · notifications queue, handle arrivals during touch, scroll, decline, lock",async()=>{
  const {g,tick,tap,swipe}=await watch(true);
  tick(650);assert(g.demoSwipes(2));tick(75);
  const note=()=>{g.action(32);tick(140)};
  note();note();swipe(50,350);
  assert.equal(g.alertCount(),2);assert.equal(g.panelPage(),3);
  g.pointer(233,209,1);tick(65);note();g.pointer(0,0,0);tick(240);
  assert.equal(g.alertCount(),3);assert.equal(g.panelPage(),3);
  tap(233,209);assert.equal(g.panelPage(),4);
  const current=digest(g,tick(40));
  note();assert.equal(g.alertCount(),4);
  assert.equal(digest(g,tick(40)),current,"New arrival must not replace the current message");
  tap(311,364);assert.equal(g.alertCount(),3);assert.equal(g.panelPage(),3);
  for(let i=0;i<10;i++)note();
  assert.equal(g.alertCount(),10);
  const top=digest(g,tick(100));swipe(338,91);tick(1000);
  assert.notEqual(digest(g,tick(60)),top);assert.equal(g.panelPage(),3);
  swipe(439,142);assert(g.state()&256);
  g.action(42);tick(1600);assert(g.pairing());
  assert(g.pocketAction(1,g.pairing()));
  assert.equal(g.alertCount(),0,"Re-pairing clears messages from the old session");
  for(let i=0;i<9;i++)assert(g.pocketAction(5,i%2));
  assert(g.pocketAction(6,1));tick(1600);swipe(41,333);tap(233,209);
  assert.equal(g.panelPage(),4);assert(g.pocketState()&2048);
  tap(311,364);assert(!(g.pocketState()&2048));assert.equal(g.alertCount(),9);
  g.key(1,2);tick(720);assert.equal(g.panelPage(),0);assert.equal(g.alertCount(),0);
});
test("Llanterna · sleep and wake cannot relight a beam unintentionally",async()=>{
  for(const installed of [false,true]){
    const {g,tick,tap,install}=await watch();
    if(installed)install(await sample("apps/llanterna.micaapp"));
    tick(530);g.action(45);tick(5600);
    assert.equal(g.scenePage(),1);
    g.action(33);tick(1600);
    assert.equal(g.scenePage(),2);
    tap(233,285);tick(620);
    assert.equal(g.scenePage(),2);
    tap(233,285);assert.equal(g.scenePage(),0);
    tick(16700);assert.equal(g.scenePage(),2);
  }
});

test("Notificacions · preview a picture, review a reply and clear only the simulated inbox",async t=>{
  const page=await offline(t,"notificacions",365);
  const canvas=page.locator("#screen");
  const wait=async n=>{await page.locator('#screen[data-panel="'+n+'"]').waitFor();await page.waitForTimeout(510)};
  const tap=(x,y)=>canvasTap(page,canvas,x,y);
  await wait(3);await tap(233,209);await wait(4);
  await tap(315,289);await wait(9);
  await tap(233,390);await wait(4);
  await tap(151,289);await wait(6);
  await tap(147,294);await wait(8);
  await tap(310,358);await wait(10);
  assert.match(await page.locator("#hint").innerText(),/simulada/);
  await tap(233,337);await wait(3);
  await tap(315,112);await wait(5);
  await tap(233,310);await wait(10);
  await tap(233,337);await wait(3);
  await tap(233,112);await wait(1);
  assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
});

test("Panells · offline phone layout, swipe preferences and direct access to the beam",async t=>{
  const page=await offline(t,"avisos",390);
  const canvas=page.locator("#screen");
  const wait=async n=>{await page.locator('#screen[data-panel="'+n+'"]').waitFor();await page.waitForTimeout(720)};
  const tap=(x,y)=>canvasTap(page,canvas,x,y);
  await wait(3);await tap(233,209);await wait(4);
  await tap(311,364);await wait(3);await tap(149,112);await wait(1);
  await tap(233,286);await wait(2);await tap(233,392);await wait(1);
  await tap(105,187);await page.locator('#screen[data-app="8"]').waitFor();
  await page.waitForTimeout(950);
  await tap(233,365);await page.locator("#hint").filter({hasText:"Encén"}).waitFor();
  await tap(233,375);await page.waitForTimeout(1200);
  await page.click('[data-route="20"]');await page.waitForTimeout(900);
  await page.click("nav [data-tab=settings]");
  await page.selectOption("#swipes",{index:2});
  await canvas.press("ArrowDown");await wait(3);
  assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
});

test("Mica Web · swipe settings, quick tile and unique flashlight option",async()=>{
  await laboratory(async({page,tap,tab})=>{
    await page.locator('[data-go="43"]').click();
    await page.locator('#screen[data-panel="1"]').waitFor();
    await page.waitForTimeout(760);await tap(105,187);
    await page.locator('#screen[data-page="8"]').waitFor();
    await tab("settings");await page.locator("#buttonOptions summary").click();
    await page.selectOption("#shortcut","app.llanterna");
    await page.locator("details:has(#swipes) summary").first().click();
    await page.selectOption("#swipes",{index:1});await page.click("#apply");
    await page.locator("#settingsInfo").filter({hasText:"Ajustos aplicats"}).waitFor();
    assert.equal(await page.locator('#shortcut option[value="app.llanterna"]').count(),1);
    assert.equal(await page.inputValue("#shortcut"),"app.llanterna");
    assert.equal(await page.locator("#swipes").evaluate(e=>e.selectedIndex),1);
  });
});
test("Panells · change layout from Settings and keep previous notifications in quiet mode",async()=>{
  const {g,tap,tick,swipe,prefs}=await watch(true);
  tick(700);
  g.action(32);tick(180);
  swipe(42,381);tap(361,286);tick(1850);
  tap(233,206);tick(1080);
  swipe(233,233,193,385);tap(385,232);
  assert.equal(g.swipes(),1);
  g.action(20);tick(1500);
  swipe(37,387);assert.equal(g.panelPage(),1);
  tap(233,187);assert.equal(prefs()[13],1);
  g.action(32);tick(150);assert.equal(g.alertCount(),1);
  swipe(430,132);assert(g.state()&256);
  swipe(355,42);assert.equal(g.panelPage(),3);
  assert.equal(g.alertCount(),1);
  tap(149,112);tap(233,187);assert.equal(prefs()[13],0);
  g.action(32);tick(150);assert.equal(g.alertCount(),2);
});

test("Llanterna · tap from a custom watch face, installed override and missing app fallback",async()=>{
  const {g,tap,tick,install}=await watch();
  tick(720);
  const design=JSON.parse(await load("designs/faces/radar.micaface"));
  design.taps[0].do=[{open:"app.llanterna"}];
  design.taps[1].do=[{open:"app.unknown"}];
  install(Mica.compile(design));
  tap(162,302);tick(960);
  assert.deepEqual([g.shopPage(),g.scenePage()],[8,0]);
  g.action(20);tick(1200);
  install(await sample("apps/llanterna.micaapp"));
  tap(162,302);tick(960);
  assert.deepEqual([g.shopPage(),g.scenePage()],[0,0]);
  g.action(20);tick(1200);
  tap(304,302);tick(1700);
  assert.equal(g.shopPage(),-1);assert(g.state()&512);
});

test("Llanterna · only the built-in version follows the four system languages",async()=>{
  const {g,tap,tick,options,install}=await watch();
  tick(700);
  for(const custom of [false,true]){
    if(custom)install(await sample("apps/llanterna.micaapp"));
    g.action(45);tick(980);
    tap(233,365);tick(210);
    assert.equal(g.scenePage(),2);
    const labels=new Set();
    for(let i=0;i<4;i++){
      options({3:i});
      labels.add(digest(g,tick(90)));
    }
    assert.equal(labels.size,custom?1:4);
    g.action(20);tick(1400);
  }
});
test("MICA2 home · hide, restore, BOOT cycling, uninstall the last clock and replace a Studio slot",async()=>{
  const {g,tick,tap,install,options,send,reply,boot}=await watch();
  const order=()=>Buffer.from(g.memory.buffer,g.homePreview(),21).toString().split("\0")[0];
  const visit=page=>{g.action(page);tick(1000)};
  const m=await sample("faces/marea.micaface");
  install(m);tick(780);visit(47);assert.equal(order(),"01234");
  tap(318,274);tap(299,404);tick(820);assert.equal(order(),"0123");
  assert.equal(g.dial(),3);assert.ok(g.webSize(10)>0);
  visit(47);tap(233,340);tap(155,102);
  assert.equal(String.fromCharCode((g.homeState()>>8)&255),"4");
  tap(311,364);tap(299,404);tick(850);assert.equal(g.dial(),4);
  const fields=new Int32Array(g.memory.buffer,g.getSettings(),22);
  fields[7]=12;
  const pages=Buffer.from(g.memory.buffer,g.homeOrder(),21);
  pages.fill(0);pages.write("4B9D2");assert.equal(g.applySettings(epoch),1);
  tick(240);boot(2);tick(1050);assert.equal(g.dial(),9);
  options({2:4});visit(47);tap(383,158);tap(383,158);
  tap(318,274);tap(383,158);tap(318,274);tap(299,404);tick(900);
  assert.equal(order(),"4BD");assert.equal(g.dial(),4);
  visit(20);send(Buffer.from("@-0007d0aca"+m.crc));assert.equal(reply(),"@0007d0ac?");
  tick(650);tap(315,338);assert.equal(reply(),"@0007d0ac+");tick(700);
  assert.equal(order(),"0BD");assert.equal(g.dial(),0);
  install(await sample("faces/radar.micaface"));tick(900);
  assert.equal(g.dial(),4);assert.equal(order(),"0BD4");
});
test("Home at capacity · 10 faces and 10 widgets, empty shelves, two-way ring and maximum K3 response",async()=>{
  const {g,tap,tick,install,send,reply}=await watch();
  const file=(bytes,kind)=>install({size:bytes.length,crc:crc32(bytes).toString(16).padStart(8,"0"),bytes},kind);
  for(const name of ["meridia","marea","refugi","radar"])install(await sample("faces/"+name+".micaface"));
  file(await load("apps/casa.micaapp"),"A");
  file(Buffer.from("MHA1\n1\n1\nhome.invalid\n8123\n1\nlight.test\nTest\n1\neyJhbGciOi.IsolatedTestOnly.abcdefgh1234567890\n"),"H");
  for(const name of ["pomodoro","tasques"])file(await load("apps/"+name+".micaapp"),"A");
  const visit=page=>{g.action(page);tick(970)};
  const order=()=>Buffer.from(g.memory.buffer,g.homePreview(),21).toString().split("\0")[0];
  const selected=()=>String.fromCharCode((g.homeState()>>8)&255);
  const mode=()=>g.homeState()&255;
  tick(850);visit(47);
  assert.equal(order(),"0H1234567");
  for(const page of "DWALRBVPT89"){
    tap(233,340);assert.equal(selected(),page);
    tap(311,364);assert.equal(mode(),1);assert.equal(selected(),page);
  }
  const full="0H1234567DWALRBVPT89";
  assert.equal(order(),full);
  tap(233,340);
  for(const x of [155,311]){
    tap(x,102);assert.ok([3,4].includes(mode()));
    tap(311,364);assert.ok([3,4].includes(mode()));assert.equal(order(),full);
  }
  tap(155,364);tap(148,274);
  for(let i=0;i<full.length;i++)tap(148,292);
  const moved="9"+full.slice(0,-1);
  assert.equal(order(),moved);tap(311,370);tap(299,404);tick(950);
  for(const [action,expected] of [[34,moved.slice(1)+"9"],[35,[...moved.slice(1)].reverse().join("")+"9"]]){
    for(const c of expected){
      visit(action);assert.equal(selected(),c);assert.equal(g.noteState(),0);assert.ok(!(g.state()&1024));
    }
  }
  send(Buffer.from("@Kf1e2d3a43"));
  assert.ok(reply().endsWith("|9|0|"+moved));assert.equal(reply(),"@f1e2d3a4=");
});
