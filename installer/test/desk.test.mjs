import assert from "node:assert/strict";
import {before,after,test} from "node:test";
import {readFile} from "node:fs/promises";
import {chromium} from "playwright-core";
import {crc32} from "node:zlib";
import {createHash} from "node:crypto";

const root=new URL("../../build/",import.meta.url);
const html=await readFile(new URL("portal.html",root),"utf8");
let browser;
before(async()=>{browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined})});
after(async()=>browser?.close());

const initial=()=>({session:"F1F2F3F4",version:"0.9.0-rc15",beta:10,name:"Prova de canell",city:"Olot",lat:420000,lon:24000,
  lang:2,zone:0,volume:55,face:2,color:0,pixel:1,shortcut:0,triple:11,hold:13,swipes:0,alarm:384,daily:1,aod:1,dark:0,
  lightTone:0,lightLevel:3,alarmSound:0,speech:2,brightness:7,battery:94,diagnosis:true,agenda:2,idle:1,economy:0,dnd:0,
  weather:0,free:6320,clips:[],order:1,raise:1,lockMinutes:5,node:true,pages:"",sensor:true,storageOK:true,clockOK:true,
  ssid:"PrivateName",password:"secret-only-fixture",wireless:{rows:[{ssid:"PrivateName",secured:true}],enabled:true,revision:1,status:0,last:0}});
const failureLog=(page,errors)=>{
  page.on("pageerror",error=>errors.push(error.message));
  page.on("console",a=>{if(a.type()==="error")errors.push(a.text().slice(0,200))});
};
const widthOK=async p=>assert.deepEqual(await p.evaluate(()=>[
  innerWidth===document.documentElement.scrollWidth,
  document.getElementById("pkNav").getBoundingClientRect().right<=innerWidth+0.5
]),[true,true]);
async function enter(t,archive){
  const page=await browser.newPage({viewport:{width:360,height:770}}),errors=[],state=initial(),posts=[];
  state.archive=!!archive;
  page.setDefaultTimeout(5200);failureLog(page,errors);
  const api="http://192.168.4.1";
  await page.route("**/*",route=>{
    const req=route.request(),u=new URL(req.url()),path=u.pathname;
    if(u.origin!==api||u.search){errors.push("Unexpected request "+u.origin);return route.abort()}
    if(path==="/")return route.fulfill({body:html,contentType:"text/html; charset=utf-8",headers:{
      "Content-Security-Policy":"default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; img-src data: blob:; media-src blob:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'"}});
    if(path==="/session")return route.fulfill({body:state.session});
    if(req.headers()["x-mica-pin"]!=="029143"){errors.push("Missing authorization");return route.abort()}
    if(path==="/state")return route.fulfill({json:state});
    if(path==="/backup"&&archive){
      if(req.headers()["x-mica-session"]!==state.session){errors.push("Session not bound");return route.abort()}
      return route.fulfill({body:archive(req.postDataBuffer()),contentType:"application/octet-stream"});
    }
    if(path==="/diagnostics"){
      const raw=Buffer.alloc(69);
      raw.set([37,1]);raw.writeUInt32LE(4199,10);raw[18]=raw[19]=1;raw[20]=7;
      raw.writeUInt32LE(3900,60);raw[64]=26;raw.writeInt32LE(-1,65);
      return route.fulfill({body:raw,contentType:"application/octet-stream"});
    }
    const body=req.postData();
    if(path==="/settings")Object.assign(state,JSON.parse(body));
    else if(path==="/agenda")state.agenda=body==="C"?0:body.split("\n").length-2;
    else if(path!=="/close"){errors.push("Unexpected operation "+path);return route.abort()}
    posts.push({path,body});
    return route.fulfill({body:"OK"});
  });
  const click=q=>page.locator(q).click();
  const action=async key=>{
    await click("#pkNav [data-tab=start]");
    await click("[data-action="+key+"]");
  };
  t.after(async()=>{await page.close();assert.deepEqual(errors,[])});
  await page.goto(api);await page.fill("#pin","029143");await click("#login button");
  await page.locator("#panel").waitFor();
  return {page,click,action,state,posts};
}
async function download(page,btn){
  const [file]=await Promise.all([page.waitForEvent("download"),page.locator(btn).click()]);
  return readFile(await file.path(),"utf8");
}
test("Pocket home on the AP · live settings, session, JSON, selective restore and technical report",async t=>{
  const {page:p,click,action,state,posts}=await enter(t);
  assert.deepEqual(await p.locator("#pkNav button").allTextContents(),["Rellotge","Agenda","Xat","Notes","Ajustos"]);
  await action("display");await p.uncheck("input[name=raise]");await p.uncheck("input[name=aod]");
  await action("wifi");await p.selectOption("select[name=order]",{index:2});
  await action("display");assert.ok(!await p.isChecked("input[name=raise]"));
  await action("backup");
  const file=await download(p,"#copyJSON");
  assert.doesNotMatch(file,/secret-only|PrivateName|ssid|lockMinutes|029143|F1F2F3F4/);
  const data=JSON.parse(file);
  assert.equal(data.format,"mica-backup");assert.equal(data.watch.raise,1);
  data.watch.name="Sol";data.watch.brightness=3;data.watch.order=0;data.watch.password="ignored";
  const review=async()=>{
    await p.locator("#copyFile").setInputFiles({name:"Ajustos.json",mimeType:"application/json",buffer:Buffer.from(JSON.stringify(data))});
    await p.locator("#copyReview").waitFor();
    assert.ok(await p.isDisabled("#copyApply"));
    assert.equal(await p.locator("#copyReview input[value=password]").count(),0);
    await p.check("#copyReview input[value=brightness]");
    p.once("dialog",d=>d.accept());await click("#copyApply");
  };
  await review();await p.getByText(/Desa els canvis pendents a Ajustos/).waitFor();
  assert.equal(posts.length,0);
  await action("display");await click("#save");await p.getByText(/Ajustos desats/).waitFor();
  assert.equal(state.raise,0);assert.equal(state.order,2);assert.equal(state.aod,0);
  await action("backup");await review();await p.getByText(/Configuració recuperada/).waitFor();
  assert.deepEqual(JSON.parse(posts[1].body),{brightness:3});assert.equal(state.name,"Prova de canell");
  await action("diagnosis");const report=await download(p,"#saveReport");
  assert.doesNotMatch(report,/secret-only|Prova de canell|Olot|420000|PrivateName|029143|F1F2F3F4/);
  assert.equal(JSON.parse(report).log.events[0].event,"Error de micròfon");
  assert.equal(JSON.parse(report).log.events[0].value,-1);
  p.once("dialog",d=>d.accept());await click("#finish");await p.locator("#login").waitFor();
  assert.doesNotMatch(await p.locator("#panel").textContent(),/Prova de canell|PrivateName|Olot/);
});
test("AP ZIP · HTTP fallback checksums, local grant and individual file restore",async t=>{
  const word=n=>{const b=Buffer.alloc(4);b.writeUInt32LE(n);return b};
  const pcm=Buffer.alloc(8264,43);
  const items=[["settings.json",Buffer.from('{"name":"Mica"}')],["R028.pcm",pcm]];
  let mode,received,proposed,refuse=false;
  const history=[];
  const {page:p,action,click,posts}=await enter(t,bytes=>{
    const op=String.fromCharCode(bytes[1]),payload=bytes.subarray(10);
    const reply=(status=0,data=Buffer.alloc(0))=>Buffer.concat([bytes.subarray(0,10),Buffer.of(status),data]);
    history.push(op);
    switch(op){
      case "G":case "P":mode=op;assert.deepEqual(payload,Buffer.of(1));return reply(1);
      case "?":return reply(refuse?2:0);
      case "I":
        if(!items.length)return reply(6);
        received=Buffer.alloc(0);
        return reply(0,Buffer.concat([word(items[0][1].length),Buffer.from(items[0][0])]));
      case "R":{
        const part=items[0][1].subarray(received.length,received.length+8192);
        received=Buffer.concat([received,part]);return reply(0,part);
      }
      case "W":proposed=payload.subarray(8).toString();received=Buffer.alloc(0);return reply();
      case "D":received=Buffer.concat([received,payload]);return reply();
      case "F":if(mode==="G")items.shift();return reply(0,word(crc32(received)));
      case "E":return reply();
      default:assert.fail(op);
    }
  });
  assert.equal(await p.evaluate(()=>!!crypto.subtle),false);
  await action("backup");
  const downloading=p.waitForEvent("download");await click("#copyZIP");
  const bytes=await readFile(await (await downloading).path());
  assert(bytes.includes(createHash("sha256").update(pcm).digest("hex")));
  assert(!bytes.includes("PrivateName"));assert(!bytes.includes("secret-only-fixture"));
  await p.setInputFiles("#copyFile",{name:"Mica.zip",mimeType:"application/zip",buffer:bytes});
  await p.check('#copyReview input[value="R028.pcm"]');
  p.once("dialog",d=>d.accept());await click("#copyApply");
  await p.getByText("Configuració recuperada i comprovada.").waitFor();
  assert.equal(proposed,"R028.pcm");assert.deepEqual(received,pcm);assert.equal(posts.length,0);
  assert.equal(history.join(""),"G?IRFIRRFIEP?WDDFE");
  refuse=true;await click("#copyZIP");await p.getByText(/rebutjat la petició/).waitFor();
  assert.equal(history.slice(-2).join(""),"G?");
  await widthOK(p);
});
test("AP agenda · one-off events, scoped places, checked replacement, cancel and erase",async t=>{
  const {page:p,click,state,posts}=await enter(t);
  await click("#pkNav [data-tab=agenda]");
  await p.fill("#apEventName","Cita de prova");await p.fill("#apPlace","Privat");
  await click("#apEvents button");
  const day=new Date(Date.now()+86400000).toISOString().slice(0,10).replaceAll("-","");
  const calendar="BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nDTSTART:"+day+"T100000Z\r\nDTEND:"+day+
    "T110000Z\r\nSUMMARY:Demà\r\nLOCATION:Segon lloc\r\nDESCRIPTION:private-only\r\nEND:VEVENT\r\nEND:VCALENDAR";
  await p.setInputFiles("#apICS",{name:"Agenda.ics",mimeType:"text/calendar",buffer:Buffer.from(calendar)});
  await p.locator("#agendaCount").filter({hasText:"2 de 96"}).waitFor();
  p.once("dialog",d=>d.dismiss());await click("#sendEvents");assert.equal(posts.length,0);
  p.once("dialog",d=>d.accept());await click("#sendEvents");
  await p.getByText(/Agenda confirmada/).waitFor();
  const payload=posts.at(-1);
  assert.equal(payload.path,"/agenda");assert.match(payload.body,/^C\*\d+,2,10,/);
  assert.match(payload.body,/Demà/);assert.match(payload.body,/Cita de prova/);
  assert.doesNotMatch(payload.body,/Privat|Segon lloc|private-only/);
  await p.check("#apPlaces");p.once("dialog",d=>d.accept());await click("#sendEvents");
  await p.waitForFunction(()=>!document.getElementById("sendEvents").disabled);
  assert.match(posts.at(-1).body,/Segon lloc/);
  p.once("dialog",d=>d.accept());await click("#clearEvents");await p.getByText(/Agenda retirada/).waitFor();
  assert.equal(state.agenda,0);assert.equal(posts.at(-1).body,"C");
  p.once("dialog",d=>d.accept());await click("#finish");await p.locator("#login").waitFor();
  assert.doesNotMatch(await p.locator("#panel").textContent(),/Privat|Cita de prova|Demà/);
});
test("Shared dashboard fits phones and desktop · same actions, virtual changes and offline catalogue",async t=>{
  const {page:panel,action}=await enter(t);
  const p=await browser.newPage({viewport:{width:320,height:714}}),errors=[];
  failureLog(p,errors);p.setDefaultTimeout(5200);
  p.on("request",r=>{if(/^https?:/.test(r.url()))errors.push("Unrequested network access")});
  t.after(async()=>{await p.close();assert.deepEqual(errors,[])});
  await p.goto(new URL("Mica-Web.html",root).href);
  await p.locator("body.direct #transports").waitFor();
  const names=page=>page.locator("#pkBoard [data-action] b").allTextContents();
  assert.deepEqual(await names(p),await names(panel));
  assert.ok((await names(p)).includes("Notificacions del mòbil"));
  for(const width of [320,390,880,1024,1330]){
    for(const page of [p,panel]){
      await page.setViewportSize({width,height:812});
      await page.click("#pkNav [data-tab=start]");await widthOK(page);
    }
    for(const key of ["display","wifi","backup","update","diagnosis","notifications","buttons","lock"]){
      await action(key);await widthOK(panel);
      await p.click("#pkNav [data-tab=start]");await p.click("[data-action="+key+"]");await widthOK(p);
    }
  }
  await p.click("#pkNav [data-tab=start]");await p.click("[data-action=catalogue]");
  await p.locator("#studio #shop-face").waitFor();
  const ids=["face","pet","app"];let total=0;
  for(const id of ids){
    await p.locator("#studio #shop-"+id).click();
    total+=await p.locator("#studio .shopCard").count();
  }
  assert.equal(total,26);
  await p.click("#pkNav [data-tab=start]");await p.click("[data-action=workshop]");
  await p.locator("#studio #petsTab").waitFor();
  assert.equal(await p.locator("#studio #appsTab").isVisible(),false);
  await p.click("#pkNav [data-tab=start]");await p.click("[data-action=backup]");
  const profile=JSON.parse(await download(p,"#copyJSON"));
  const state=JSON.parse(await panel.evaluate(()=>MicaSettingsCopy.serialize(info)));
  state.watch.name="Alba";state.watch.brightness=1;
  await p.setInputFiles("#copyFile",{name:"Mica.json",mimeType:"application/json",buffer:Buffer.from(JSON.stringify(state))});
  await p.check("#copyReview input[value=name]");
  p.once("dialog",d=>d.accept());await p.click("#copyApply");
  await p.getByText(/Ajustos aplicats al rellotge virtual/).waitFor();
  const saved=JSON.parse(await download(p,"#copyJSON"));
  assert.equal(saved.watch.name,"Alba");assert.equal(saved.watch.brightness,profile.watch.brightness);
});
