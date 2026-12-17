import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { after, before, test } from "node:test";
import { chromium } from "playwright-core";

let browser,source;
const code=path=>readFile(new URL("../../atelier/"+path,import.meta.url),"utf8");
before(async()=>{
  browser=await chromium.launch({executablePath:process.env.CHROME_BIN});
  source=(await code("backup.js")).replace("/*COPIES_UI*/",JSON.stringify(await code("backup.html")));
});
after(async()=>{await browser?.close()});

async function preview(t,width,android){
  const page=await browser.newPage({offline:true,viewport:{width,height:900}});
  page.setDefaultTimeout(4500);
  const errors=[];
  page.on("pageerror",err=>errors.push(err.message));
  page.on("request",r=>errors.push(r.url().slice(0,40)));
  t.after(async()=>{await page.close();assert.deepEqual(errors,[])});
  await page.setContent('<style>body{margin:0;padding:16px;background:#101617}</style><main></main>');
  await page.addScriptTag({content:source});
  await page.evaluate(mobile=>{
    window.saved=[];window.pending=[];
    let revision=0,flags=0,mask=0;
    window.panel=MicaCopies.panel(document.querySelector("main"),{
      android:mobile?async()=>"0a".repeat(16):undefined,pending:flag=>window.pending.push(flag),
      async request(op,bytes){
        if(op==="Q")return MicaCopies.parse(["Q|1|"+String(revision).padStart(8,"0")+"|"+mask+"|"+flags+"|0|0|0|0|0|0|0|1"]);
        if(op!=="Y")throw Error("unexpected operation");
        const data=new TextDecoder().decode(bytes);
        if(data.slice(4,12)!==String(revision).padStart(8,"0"))throw Error("stale");
        window.last=bytes;window.saved.push(data);
        if(window.fail)throw Error("Operació cancel·lada.");
        mask=+data[12];flags=parseInt(data[13],16)&13;revision++;
      }
    });
  },android);
  await page.click("#read");
  await page.locator("#fields").waitFor();
  return page;
}

for(const width of [320,390,680])test("Audio backups · "+width+"px, both destinations, refusal, reuse, locked and off",async t=>{
  const page=await preview(t,width,true);
  const el=id=>page.locator("#"+id);
  assert(await el("save").isDisabled());
  await el("android").check();
  assert(await el("dirty").isVisible());
  assert.deepEqual(await page.evaluate(()=>window.pending),[true]);
  await el("dav").check();
  await el("include").check();await el("power").check();await el("locked").check();await el("erase").check();
  assert(await el("caution").isVisible());
  await el("folder").fill("https://cloud.example/Mica àudio");
  await el("login").fill("prova@example.org");
  await el("password").fill("només local!");
  assert.equal(await page.evaluate(()=>document.documentElement.scrollWidth),width);
  if(width===390&&process.env.MICA_CAPTURE_COPIES)
    await page.screenshot({path:process.env.MICA_CAPTURE_COPIES,fullPage:true});
  await page.evaluate(()=>window.fail=true);await el("save").click();
  assert.match(await el("notice").innerText(),/cancel·lada/);
  assert(await el("notice").evaluate(e=>e.getBoundingClientRect().top>=0&&e.getBoundingClientRect().bottom<=innerHeight));
  assert.equal(await el("password").inputValue(),"");
  assert(await page.evaluate(()=>window.last.every(b=>b===0)));
  await page.evaluate(()=>window.fail=false);await el("password").fill("només local!");await el("save").click();
  assert.match(await el("notice").innerText(),/verificada/);
  assert.equal((await page.evaluate(()=>window.saved[1])),
    "MAB1000000003f\n"+"0a".repeat(16)+"\nhttps://cloud.example/Mica%20%C3%A0udio/\nprova@example.org\nnomés local!");
  assert.equal(await el("folder").inputValue(),"");
  assert.equal(await el("login").inputValue(),"");
  assert(!await el("include").isChecked());
  assert(await el("dirty").isHidden());
  assert.deepEqual(await page.evaluate(()=>window.pending),[true,false]);
  assert(await el("save").isDisabled());
  assert(await el("locked").isChecked());
  await el("erase").uncheck();await el("save").click();
  assert.equal(await page.evaluate(()=>window.saved[2]),"MAB1000000013c\n-\n-\n\n");
  await el("android").uncheck();await el("dav").uncheck();await el("save").click();
  assert.equal(await page.evaluate(()=>window.saved[3]),"MAB10000000200\n\n\n\n");
  assert.equal(await el("headline").textContent(),"Còpies desactivades");
  await page.evaluate(()=>window.panel.reset());
  assert(!await el("fields").isVisible());
});

test("Audio backups · server-only clients, malformed readbacks, unsafe URLs and credentials",async t=>{
  const page=await preview(t,360,false);
  assert(await page.isDisabled("#android"));
  await page.check("#dav");
  await page.fill("#password","secret");
  await page.fill("#login","lab");
  for(const s of ["http://cloud.example/a","https://u:pass@cloud.example", "https://e.invalid/a?b",
    "https://e.invalid/#","https://example.org/a/../b","https://example.org/%2E%2e/",
    "https://example.org/%2f","https://example.org/%00","https://example.org/%2",
    "https://cloud.example:65537/","https://cloud.example//f/"]){
    await page.fill("#folder",s);
    await page.click("#save");
    assert.match(await page.textContent("#notice"),/HTTPS/);
  }
  assert.equal(await page.evaluate(()=>window.saved.length),0);
  await page.fill("#folder","https://cloud.example/dav/");
  await page.fill("#login","wrong:name");await page.click("#save");
  assert.match(await page.textContent("#notice"),/usuari/);
  assert(await page.evaluate(()=>{
    for(const response of ["Q|1","Q|1|00000000|3|0|1|0|0|0|0|1|0|20","Q|1|00000001|3|0|1|666|0|0|0|0|0|1"]){
      try{MicaCopies.parse([response]);return false}catch{}
    }
    return true;
  }));
  await page.fill("#login","lab");
  await page.click("#save");
  assert.equal(await page.evaluate(()=>window.saved[0]),"MAB10000000020\n\nhttps://cloud.example/dav/\nlab\nsecret");
});
