// Real browser cryptography. Artificial later revisions use an ephemeral
// identity, never the developer's signing key or a live update endpoint.
import assert from "node:assert/strict";
import {createHash, generateKeyPairSync, sign} from "node:crypto";
import {readFile} from "node:fs/promises";
import {createServer} from "node:http";
import {gzipSync} from "node:zlib";
import {after, before, test} from "node:test";
import {chromium} from "playwright-core";

const site = new URL("../../build/installer/",import.meta.url);
const file = new URL("../Installa-micaOS.html#actualitza",site);
const raw = await readFile(new URL("latest.mica",site));
const main = await readFile(new URL("index.html",site),"utf8");
const seeded = JSON.parse(main.match(/id="payload">(\{.*\})<\/script>/)[1]);
const model = seeded.site;
const actual = await readFile(new URL("../micaOS-"+model.version+".mica",site));
const sha=bytes=>createHash("sha256").update(bytes).digest();
const {privateKey,publicKey}=generateKeyPairSync("ec",{namedCurve:"prime256v1"});
const spki=publicKey.export({format:"der",type:"spki"});
function signed(revision,change=false) {
  const blob=Buffer.from(raw);
  if(change) {
    blob[2500]^=1;
    sha(blob.subarray(132,-32)).copy(blob,blob.length-32);
  }
  sha(blob.subarray(132)).copy(blob,16);
  blob.writeUInt32LE(revision,52);
  blob.fill(0,56,132);
  const der=sign("sha256",blob.subarray(0,56),privateKey);
  blob.writeUInt32LE(der.length,56);
  der.copy(blob,60);
  return blob;
}
const oldTest=signed(800999), updated=signed(900999,true);
const t=structuredClone(seeded);
t.key=spki.toString("base64");
t.site.version="0.8.0";t.site.channel="stable";
t.site.update.revision=800999;t.site.update.key=sha(spki).toString("hex");
t.envelope=oldTest.subarray(0,132).toString("base64");
const testHost=main.replace(JSON.stringify(seeded),JSON.stringify(t));
let browser,server,url,requests,response,document;
before(async()=>{
  server=createServer(async(req,res)=>{
    const target=new URL(req.url,"http://127.0.0.1");
    if(!/^\/test-site\/[\w.-]*$/.test(target.pathname))return res.writeHead(404).end();
    const name=target.pathname.split("/").pop() || "index.html";
    if(name==="latest.mica"){
      requests.push({url:req.url,headers:req.headers});
      return response(req,res);
    }
    const ext=name.split(".").at(-1);
    const mime={html:"text/html; charset=utf-8",png:"image/png",css:"text/css",js:"text/javascript"}[ext];
    if(!mime)return res.writeHead(404).end();
    try{
      const data=name==="index.html"?document:await readFile(new URL(name,site));
      res.writeHead(200,{"Content-Type":mime}).end(data);
    }catch{res.writeHead(404).end();}
  });
  await new Promise(resolve=>server.listen(0,"127.0.0.1",resolve));
  url="http://127.0.0.1:"+server.address().port+"/test-site/#actualitza";
  browser=await chromium.launch({executablePath:process.env.CHROME_BIN || undefined});
});
after(async()=>{await browser?.close();server?.close()});
const deliver=(data,range=true)=>(req,res)=>{
  if(range && req.headers.range){
    return res.writeHead(206,{"Content-Length":132,"Content-Range":"bytes 0-131/"+data.length})
      .end(data.subarray(0,132));
  }
  res.writeHead(200,{"Content-Length":data.length}).end(data);
};
async function visit(t,where=url,source=main,serve=deliver(raw),serial=true){
  requests=[];document=source;response=serve;
  const page=await browser.newPage({viewport:{width:1366,height:830}});
  page.setDefaultTimeout(7500);
  const errors=[];
  page.on("pageerror",error=>errors.push(String(error)));
  t.after(async()=>{await page.close();assert.deepEqual(errors,[])});
  if(!serial)await page.addInitScript(()=>Object.defineProperty(navigator,"serial",{value:undefined}));
  await page.goto(where);
  await page.locator("#chooseUpdate:enabled").waitFor({state:"attached"});
  return page;
}
async function download(page,want,version=model.version){
  const task=page.waitForEvent("download");
  await page.click("#downloadUpdate");
  const item=await task;
  assert.equal(item.suggestedFilename(),"micaOS-"+version+".mica");
  const contents=await readFile(await item.path());
  assert.equal(contents.length,want.length);
  assert(sha(contents).equals(sha(want)));
  assert(await page.locator("#manualOta").evaluate(n=>n.open));
}
async function choose(page,content,name="local.mica"){
  await page.evaluate(()=>document.querySelector("#importUpdate").open=true);
  await page.locator("#chooseUpdate").setInputFiles({name,buffer:content,mimeType:"application/octet-stream"});
  await page.waitForFunction(()=>["done","error"].includes(document.querySelector("#fileStatus").dataset.state));
}
test("Updates · hosted subpath, anonymous 132-byte check, one signed file for a phone without Web Serial",async t=>{
  assert(raw.equals(actual));
  const page=await visit(t,url,main,deliver(raw),false);
  assert.equal(await page.textContent("#releaseVersion"),model.version);
  assert.equal(requests.length,1);
  assert.equal(requests[0].headers.range,"bytes=0-131");
  assert(await page.isDisabled("#install"));
  for(const width of [320,375,390,412,501,600,621,730,820,850,1024,1440]){
    await page.setViewportSize({width,height:800});
    assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),"width "+width);
  }
  await download(page,actual);
  assert.equal(requests.length,2);
  assert.equal(requests[1].headers.range,undefined);
  for(const r of requests){
    assert.equal(r.url,"/test-site/latest.mica");
    for(const k of ["authorization","referer","cookie"])assert.equal(r.headers[k],undefined);
  }
});
test("Updates · a gzip response keeps the signed size of the decoded firmware",async t=>{
  const compressed=gzipSync(raw);
  assert.notEqual(compressed.length,raw.length);
  for(const supportsRange of [true,false]){
    const serve=(req,res)=>{
      if(req.headers.range)return deliver(raw,supportsRange)(req,res);
      res.writeHead(200,{"Content-Encoding":"gzip","Content-Length":compressed.length}).end(compressed);
    };
    const page=await visit(t,url,main,serve);
    assert.equal(await page.textContent("#releaseVersion"),model.version,
      "ranges="+supportsRange+" "+await page.textContent("#updateStatus"));
    assert(await page.isEnabled("#install"));
    await download(page,raw);
    assert.deepEqual(requests.map(r=>r.headers.range),["bytes=0-131",undefined]);
    await page.close();
  }
});
test("Updates · autonomous HTML can export the bundled OTA and import a signed file without network",async t=>{
  const page=await visit(t,file.href);
  const external=[];
  page.on("request",r=>{if(/^https?:/.test(r.url()))external.push(r.url())});
  assert.equal(await page.textContent("#releaseVersion"),model.version);
  await download(page,actual);
  for(const index of [0,12,16,48,52,56,60,131,37000,actual.length-1]){
    const changed=Buffer.from(actual);changed[index]^=1;
    await choose(page,changed);
    assert(await page.isDisabled("#install"));
    assert(await page.isDisabled("#downloadUpdate"));
    assert.equal(await page.getAttribute("#fileStatus","data-state"),"error");
  }
  await choose(page,actual.subarray(0,90000));
  assert(await page.isDisabled("#downloadUpdate"));
  await choose(page,actual,"raw.bin");
  assert(await page.isDisabled("#install"));
  await page.click("#keepUpdate");
  assert(await page.isEnabled("#install"));
  await choose(page,actual);
  assert(await page.isVisible("#usbFromFile"));
  assert.match(await page.textContent("#fileStatus"),/coincideixen/);
  assert(await page.isEnabled("#install"));
  await download(page,actual);
  assert.deepEqual(external,[]);
});
test("Updates · signed replacement alone advances the hosted installer and cannot be reversed",async t=>{
  const page=await visit(t,url,testHost,deliver(updated));
  assert.equal(await page.textContent("#releaseVersion"),"0.9.0");
  assert.equal(await page.textContent("#releaseHash"),updated.subarray(16,24).toString("hex"));
  await download(page,updated,"0.9.0");
  response=deliver(oldTest);
  await page.click("#refreshUpdate");
  await page.locator('#updateStatus[data-state="error"]').waitFor();
  assert.match(await page.textContent("#updateStatus"),/anterior/);
  assert(await page.isDisabled("#install"));
  await choose(page,signed(900999));
  assert.match(await page.textContent("#fileStatus"),/empremta diferent/);
  await choose(page,actual);
  assert.match(await page.textContent("#fileStatus"),/signant/);
  await choose(page,updated);
  assert(await page.isEnabled("#install"));
});
test("Updates · server change during transfer, rollback, invalid ranges, missing and untrusted releases stop before use",async t=>{
  const invalid=Buffer.from(updated);invalid[60]^=1;
  const page=await visit(t,url,testHost,deliver(updated));
  const downloads=[];
  page.on("download",f=>downloads.push(f));
  for(const data of [signed(901999),invalid,updated.subarray(0,-23),Buffer.concat([updated,Buffer.alloc(10)])]){
    response=deliver(data,false);
    await page.click("#downloadUpdate");
    await page.locator('#downloadUpdate:enabled').waitFor();
    assert.equal(await page.getAttribute("#updateStatus","data-state"),"error");
  }
  for(const serve of [deliver(signed(901001)),deliver(invalid),
    (_,res)=>res.writeHead(206,{"Content-Range":"bytes 1-132/4000000"}).end(updated.subarray(0,132)),
    (_,res)=>res.writeHead(302,{Location:"/untrusted"}).end(),
    (_,res)=>res.writeHead(404).end()]){
    response=serve;
    await page.click("#refreshUpdate");
    await page.locator("#refreshUpdate:enabled").waitFor();
    assert.equal(await page.getAttribute("#updateStatus","data-state"),"error");
    assert(await page.isDisabled("#downloadUpdate"));
  }
  assert.equal(downloads.length,0);
  response=deliver(updated);
  await page.click("#refreshUpdate");
  await download(page,updated,"0.9.0");
});
test("Updates · unavailable site accepts a compatible local file and never falls back to unsigned firmware",async t=>{
  const page=await visit(t,url,main,(_,res)=>res.writeHead(404).end());
  assert(await page.isDisabled("#install"));
  assert.match(await page.textContent("#updateStatus"),/latest.mica/);
  await choose(page,actual);
  await download(page,actual);
  assert.equal(requests.length,1);
});
