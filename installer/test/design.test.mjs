import assert from "node:assert/strict";
import {test} from "node:test";
import {readFile} from "node:fs/promises";
import {createHash} from "node:crypto";
import {chromium} from "playwright-core";
import create from "../../simulator/runtime.js";
import Mica from "../../sdk/mica.js";
import {laboratory} from "../fixtures/live.mjs";

const load=async path=>readFile(new URL("../../"+path,import.meta.url));
const sample=async path=>Mica.compile((await load("designs/"+path)).toString());
const epoch=Date.UTC(2026,8,19,10,8,17)/1000;
const digest=(g,ptr)=>createHash("sha256").update(new Uint8Array(g.memory.buffer,ptr,466*466*4)).digest("hex");
async function watch(){
  const g=await create(await load("build/simulator/web.wasm"),epoch);
  const tick=ms=>{while(ms>100){g.render(100);ms-=100}return g.render(ms)};
  const tap=(x,y)=>{g.pointer(x,y,1);tick(70);g.pointer(x,y,0);tick(100)};
  const boot=(n,down=60)=>{for(let i=0;i<n;++i){g.key(0,1);tick(down);g.key(0,0);tick(60)}};
  const prefs=()=>new Int32Array(g.memory.buffer,g.getSettings(),21);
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
  const install=d=>{
    const key=String(++id);
    send(Buffer.from("@+"+key+(d.kind==="face"?"F":"A")+d.size.toString(16).padStart(4,"0")+d.crc));
    for(let i=0;i<d.size;i+=158)send(Buffer.concat([Buffer.from("@:"+key+i.toString(16).padStart(4,"0")),d.bytes.slice(i,i+158)]));
    send(Buffer.from("@="+key));assert.equal(reply(),"@"+key+"?");
    tick(650);tap(315,338);
    assert.equal(reply(),"@"+key+"+");tick(150);
  };
  return {g,tick,tap,boot,options,prefs,install,send,reply};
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
  g.key(1,2);tick(800);assert(!(g.state()&4096));
  options({7:15,19:15,20:15});
  boot(2);tick(600);boot(3);tick(600);boot(1,1450);tick(600);
  assert.equal(g.dial(),1);assert.equal(prefs()[13],1);assert.equal(g.webIntent(),0);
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

test("Ajustos opened with BOOT · scroll, tap the three rows and launch the selected app",async()=>{
  const {g,tick,tap,install,prefs,options,boot}=await watch();
  install(await sample("apps/pot.micaapp"));
  options({19:10});boot(3);tick(1550);
  for(let n=0;n<3;++n){
    g.pointer(233,365,1);tick(60);
    for(let y=350;y>100;y-=18){g.pointer(233,y,1);tick(20)}
    g.pointer(233,100,1);tick(60);g.pointer(233,100,0);tick(650);
  }
  tick(950);tap(233,166);tick(1200);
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

test("Crea offline at phone width · preview, undo, download, import, reject, install, activate, remove",async t=>{
  const page=await offline(t,"crea",366);
  const host=page.locator("#tryStudio"),get=s=>host.locator(s);
  const choose=async id=>get("[data-design="+id+"]").click();
  await get("[data-design=pot]").waitFor();
  assert.equal(await get("#designSamples button").count(),6);
  assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
  await choose("pot");
  await canvasTap(page,get("#designPreview"),233,399);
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
  const field=s=>doc.locator("[name="+s+"]");
  await field("hold").selectOption("4");
  await doc.locator("[data-tab=studio]").click();
  await host.locator("#designsTab").click();
  await host.locator("[data-design=pot]").click();
  assert(!(await host.locator("#designDisplay").isVisible()));
  await host.locator("#designInstall").click();await confirmWatch(page,host);
  await doc.locator("[data-tab=profile]").click();
  assert.equal(await field("hold").inputValue(),"4");
  await field("shortcut").selectOption("app.pot");await field("triple").selectOption("12");
  await doc.locator("#save").click();await doc.getByText(/Ajustos desats/).waitFor();
  for(const [key,value] of [["hold","4"],["triple","12"],["shortcut","app.pot"]])
    assert.equal(await field(key).inputValue(),value);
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
  const canvas=get("#designPreview");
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
  await page.click("#tryDesigns");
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
  for(let n=0;n<3;n++){
    await move(365);await page.mouse.down();await page.waitForTimeout(60);
    for(let y=350;y>100;y-=18){await move(y);await page.waitForTimeout(17)}
    await page.mouse.up();await page.waitForTimeout(610);
  }
  await canvasTap(page,canvas,233,166);await page.waitForTimeout(965);
  for(const [x,y,key,action] of [[370,136,"shortcut","1"],[370,234,"triple","12"],[99,332,"hold","12"]]){
    await canvasTap(page,canvas,x,y);
    await page.waitForFunction(([key,value])=>document.querySelector("#demo-"+key).value===value,[key,action]);
  }
  assert.match(await page.getAttribute("#boot","title"),/Dos clics · Gravadora/);
});
