import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { createHash,createPublicKey,verify } from "node:crypto";
import { test } from "node:test";
import { chromium } from "playwright-core";

const root=new URL("../../",import.meta.url);
const html=await readFile(new URL("build/portal.html",root));
const manifest=JSON.parse(await readFile(new URL("build/installer/manifest.json",root)));
const name="micaOS-"+manifest.version+".mica";
const update=await readFile(new URL("build/"+name,root));
test("OTA payload matches USB application, length, digest and target",async()=>{
  assert.equal(update.subarray(0,12).toString(),"MICA-S3-175C");
  assert.equal(update.readUInt32LE(12),update.length-132);
  assert.equal(update.subarray(48,52).toString(),"SIG2");
  assert.equal(update.readUInt32LE(52),manifest.update.revision);
  const pub=createPublicKey(await readFile(new URL("build/installer/ota-public.pem",root)));
  const der=pub.export({type:"spki",format:"der"});
  assert.equal(createHash("sha256").update(der).digest("hex"),manifest.update.key);
  const sig=update.subarray(60,60+update.readUInt32LE(56));
  assert.ok(verify("sha256",update.subarray(0,56),pub,sig));
  assert.ok(update.subarray(132).includes(der));
  const modified=Buffer.from(update.subarray(0,56));modified[52]^=1;
  assert.equal(verify("sha256",modified,pub,sig),false);
  assert.equal(update.subarray(16,48).toString("hex"),manifest.parts[3].sha256);
  assert.deepEqual(createHash("sha256").update(update.subarray(132)).digest(),update.subarray(16,48));
  assert.deepEqual(update.subarray(132),await readFile(new URL("build/installer/firmware.bin",root)));
});
test("local panel handles PIN, settings, marks, a download, deletion and staged OTA",async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined});
  const page=await browser.newPage({viewport:{width:375,height:818}});
  const errors=[],visited=[];
  page.on("pageerror",e=>errors.push(e.message));
  page.setDefaultTimeout(4800);
  let profile={session:"session-sample",brightness:7,battery:94,name:"Mica",ssid:"Casa",city:"",version:manifest.version,lang:2,zone:0,volume:55,face:2,color:0,pixel:1,
    shortcut:0,alarm:384,daily:1,aod:1,dark:0,idle:1,economy:0,dnd:0,weather:0,lat:0,lon:0,free:6320,
    clips:[{id:7,seconds:20,kind:1,utc:0},{id:8,seconds:0.4,kind:4,utc:0}]};
  let saved,transferred;
  await page.route("**/*",async route=>{
    const req=route.request(),url=new URL(req.url()),path=url.pathname;
    if(url.hostname!=="192.168.4.1"){errors.push("Network access "+url.hostname);return route.abort();}
    visited.push(path);
    if(path==="/")return route.fulfill({body:html,contentType:"text/html; charset=utf-8",headers:{
      "Content-Security-Policy":"default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; media-src blob:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'"
    }});
    if(path==="/session"){assert.equal(req.headers()["x-mica-pin"],undefined);return route.fulfill({body:"session-sample"})}
    if(req.headers()["x-mica-pin"]!=="029143")return route.fulfill({status:403,body:"PIN incorrecte"});
    switch(path){
      case "/state":return route.fulfill({json:profile});
      case "/settings":saved=JSON.parse(req.postData());Object.assign(profile,saved);break;
      case "/note/7.ogg":return route.fulfill({contentType:"audio/ogg",body:"ogg-sample"});
      case "/note/7/delete":profile.clips.shift();break;
      case "/update":
        transferred=req.postDataBuffer();
        return route.fulfill({body:manifest.parts[3].sha256.slice(0,16)});
      default:errors.push("Unexpected "+path);return route.abort();
    }
    await route.fulfill({body:"OK"});
  });
  try{
    await page.goto("http://192.168.4.1/");
    await page.locator("#pin").fill("111111");
    await page.locator("#login button").click();
    await page.getByText("PIN incorrecte").waitFor();
    assert.ok(await page.locator("#panel").isHidden());
    await page.locator("#pin").fill("029143");
    await page.locator("#login button").click();
    await page.locator("#panel").waitFor({state:"visible"});
    await page.click('#pkNav [data-tab="settings"]');
    assert.equal(await page.locator("#pin").inputValue(),"");
    assert.equal(await page.locator('[name="alarm"]').inputValue(),"06:24");
    assert.equal(await page.locator('[name="lang"]').inputValue(),"Català");
    assert.equal(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),true);
    assert.equal(await page.locator('[name="pixel"]').inputValue(),"Píxel");
    await page.locator('[name="pixel"]').selectOption("Halo");
    await page.locator('[name="zone"]').selectOption("Sydney");
    await page.locator('[name="name"]').fill("Mica & <prova>");
    await page.locator("#save").click();
    await page.getByText("Ajustos desats.",{exact:false}).waitFor();
    assert.equal(saved.pixel,0);assert.equal(saved.zone,6);
    assert.equal(saved.name,"Mica & <prova>");assert.equal(saved.ssid,undefined);
    assert.equal(saved.password,undefined);assert.equal(saved.alarm,384);
    assert.equal(await page.locator("#device").textContent(),saved.name);
    await page.locator('[data-tab="notes"]').click();
    assert.equal(await page.getByText("Marques",{exact:true}).count(),1);
    const download=page.waitForEvent("download");
    await page.getByText("OGG",{exact:true}).click();
    const item=await download;
    assert.equal(item.suggestedFilename(),"R7.ogg");
    assert.equal(await readFile(await item.path(),"utf-8"),"ogg-sample");
    page.once("dialog", d=>d.dismiss());
    await page.getByText("Suprimeix").first().click();assert.ok(!visited.includes("/note/7/delete"));
    page.once("dialog", d=>d.accept());await page.getByText("Suprimeix").first().click();
    await page.getByText("OGG",{exact:true}).waitFor({state:"hidden"});
    await page.click('#pkNav [data-tab="start"]');
    await page.click('[data-action="update"]');
    await page.locator("#package").setInputFiles({name,mimeType:"application/octet-stream",buffer:update});
    await page.locator("#update").click();
    await page.locator("#digest").getByText(/Compara/).waitFor();
    assert.deepEqual(transferred,update);
    assert.ok((await page.locator("#digest").textContent()).includes(manifest.parts[3].sha256.slice(0,16)));
    assert.deepEqual(errors,[]);
  } finally {await browser.close();}
});

test("phone on an offline AP can pick a network and listen, loses its data on timeout or a different AP",async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined});
  const page=await browser.newPage({viewport:{width:320,height:668},isMobile:true,hasTouch:true});
  page.setDefaultTimeout(5200);
  const errors=[],saved=[],clip=await readFile(new URL("simulator/chime.ogg",root));
  let tag="0000session00000",closed=0,probes=0,truncated=true,requests=0,stall=false;
  const ssid="Casa · <prova>",original="Mica · antiga",secret="fictícia-241";
  page.on("pageerror",e=>errors.push(e.message));
  const profile={session:tag,brightness:7,battery:81,name:original,ssid:"",city:"Olot",version:manifest.version,lang:2,zone:0,volume:55,face:2,color:0,pixel:1,
    shortcut:0,alarm:384,daily:1,aod:1,dark:0,idle:1,economy:0,dnd:0,weather:0,lat:0,lon:0,free:6320,
    clips:[{id:15,seconds:0.6,kind:1,utc:0}]};
  await page.route("**/*",route=>{
    const req=route.request(),url=new URL(req.url()),path=url.pathname,headers=req.headers();
    if(url.hostname!=="192.168.4.1" || url.search || req.url().includes(secret)){errors.push("Network access "+req.url());return route.abort()}
    if(path==="/")return route.fulfill({body:html,contentType:"text/html; charset=utf-8",headers:{
      "Content-Security-Policy":"default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; media-src blob:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'"
    }});
    if(path==="/session"){probes++;assert.equal(headers["x-mica-pin"],undefined);return route.fulfill({body:tag})}
    ++requests;
    if(stall && path==="/note/15.ogg")return;
    if(headers["x-mica-pin"]!=="029143")return route.fulfill({status:403,body:"PIN incorrecte"});
    switch(path){
      case "/state":return route.fulfill({json:profile});
      case "/networks":return route.fulfill({json:[{ssid,signal:-50,password:true},{ssid:"Cafè",signal:-75,password:false}]});
      case "/settings":saved.push(JSON.parse(req.postData()));profile.ssid=saved.at(-1).ssid;profile.brightness=saved.at(-1).brightness;break;
      case "/note/15.ogg":return route.fulfill({contentType:"audio/ogg",body:truncated?clip.subarray(0,20):clip,headers:{"X-Mica-Bytes":String(clip.length)}});
      case "/note/15.txt":return route.fulfill({body:"200\n400\n10000\n-12\n"});
      case "/close":closed++;break;
      default:errors.push("Unexpected "+path);return route.abort();
    }
    return route.fulfill({body:"OK"});
  });
  const signIn=async()=>{
    await page.fill("#pin","029143");await page.click("#login button");await page.locator("#panel").waitFor();
    assert.equal(await page.locator("#battery").textContent(),"Bateria 81 %");
    await page.click('#pkNav [data-tab="settings"]');
  };
  const clean=async()=>{
    await page.locator("#login").waitFor();
    const [text,values,player]=await page.locator("#panel").evaluate(p=>[p.textContent,Array.from(p.querySelectorAll("input")).map(e=>e.value),p.querySelector("audio").getAttribute("src")]);
    for(const item of [original,ssid,secret,"R15","Olot"]){assert.ok(!text.includes(item));assert.ok(!values.includes(item))}
    assert.equal(player,null);
  };
  try{
    await page.clock.install();
    await page.goto("http://192.168.4.1/");
    await signIn();
    await page.click("#scan");
    await page.selectOption("#networks",ssid);
    assert.equal(await page.inputValue("[name=ssid]"),ssid);
    await page.click("#save");
    await page.getByText("Escriu la contrasenya de la xarxa.").waitFor();
    assert.equal(saved.length,0);
    await page.fill("[name=password]",secret);
    await page.fill("[name=brightness]","4");
    assert.equal(await page.locator("#light").innerText(),"5/9");
    await page.click("#save");
    await page.getByText(/Ajustos desats/).waitFor();
    assert.equal(saved.length,1);assert.equal(saved[0].ssid,ssid);assert.equal(saved[0].password,secret);assert.equal(saved[0].brightness,4);
    assert.equal(await page.inputValue("[name=password]"),"");
    await page.click("[data-tab=notes]");
    await page.getByText("Escolta",{exact:true}).click();await page.getByText(/Fitxer incomplet/).waitFor();
    truncated=false;
    await page.getByText("Escolta",{exact:true}).click();await page.locator("#player").waitFor();
    await page.waitForFunction(()=>document.querySelector("audio").readyState>=2);
    assert.equal(await page.locator("#marks button").count(),2);
    await page.locator("#marks button").last().click();
    assert.ok(await page.locator("audio").evaluate(a=>a.currentTime>=.39));
    assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
    const before=probes;
    await page.clock.fastForward(17500);
    await page.waitForTimeout(100);
    assert.ok(probes>before);
    await page.clock.fastForward(300100);
    await clean();
    await signIn();
    await page.locator("#change").check();await page.fill("[name=password]",secret);
    tag="different-session";
    await page.click("#save");await clean();assert.equal(saved.length,1);
    tag=profile.session;
    await signIn();
    const beforeRead=requests;
    tag="different-session";
    await page.click("[data-tab=notes]");
    await page.getByText("Escolta",{exact:true}).click();
    await clean();
    assert.equal(requests,beforeRead,"no PIN or note ID sent to a different AP");
    tag=profile.session;
    await signIn();
    await page.click("[data-tab=notes]");
    stall=true;
    const pending=page.waitForRequest(r=>r.url().endsWith("/note/15.ogg"));
    await page.getByText("Escolta",{exact:true}).click();
    await pending;
    await page.clock.fastForward(21000);
    await clean();
    await page.getByText(/Sense resposta de la Mica/).waitFor();
    stall=false;
    await signIn();page.once("dialog",d=>d.accept());await page.click("#finish");await clean();
    assert.equal(closed,1);
    assert.deepEqual(errors,[]);
  }finally{await browser.close()}
});
