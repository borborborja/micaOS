import {after,before,test} from "node:test";
import {strict as assert} from "node:assert";
import {readdir,readFile} from "node:fs/promises";
import {join,resolve} from "node:path";
import {pathToFileURL} from "node:url";
import {chromium} from "playwright-core";

// Kept separate from firmware-only builds. Run against the staged package,
// then run again against a genuinely unzipped copy with a different path.
const dir=process.env.MICA_PACKAGE;
if(dir){
  let browser;
  const root=resolve(dir),url=pathToFileURL(join(root,"Comenca-aqui.html")).href;
  before(async()=>{browser=await chromium.launch({executablePath:process.env.CHROME_BIN})});
  after(async()=>{await browser?.close()});
  for (const width of [320,390,820,980,1440]) test("offline delivery and manuals fit "+width+"px",async t=>{
    const page=await browser.newPage({offline:true,viewport:{width,height:809}});
    const errors=[];
    page.on("pageerror",e=>errors.push(e.message));
    page.on("request",r=>{if(!r.url().startsWith("file:"))errors.push(r.url().slice(0,40))});
    t.after(async()=>{await page.close();assert.deepEqual(errors,[])});
    for(const location of ["Comenca-aqui.html",...(await readdir(join(root,"docs"))).filter(f=>f.endsWith(".html")).map(f=>"docs/"+f)]){
      await page.goto(pathToFileURL(join(root,location)).href);
      const issues=await page.evaluate(()=>{
        const missing=Array.from(document.images).filter(i=>!i.complete||!i.naturalWidth).map(i=>i.alt);
        if(document.documentElement.scrollWidth>innerWidth)missing.push("page "+document.documentElement.scrollWidth);
        if(document.querySelectorAll("h1").length!==1)missing.push("missing title");
        if(!document.querySelector('header nav a[href$="Installa-micaOS.html#gestiona"]'))missing.push("missing device link");
        for(const table of document.querySelectorAll(".tab"))if(table.scrollWidth>table.clientWidth+1)missing.push("table "+table.scrollWidth+" "+table.clientWidth);
        if(document.body.textContent.includes("{{"))missing.push("unexpanded template");
        return missing;
      });
      assert.deepEqual(issues,[],location+" "+issues.join(", "));
    }
    await page.goto(url);
    await page.click('.files a[href="docs/actualitzacions.html"]');
    assert.equal(await page.textContent("h1"),"Instal·la i actualitza micaOS");
    await page.click('article a[href="../Installa-micaOS.html#actualitza"]');
    await page.locator("#downloadUpdate:enabled").waitFor({timeout:8000});
    const [download]=await Promise.all([page.waitForEvent("download"),page.click("#downloadUpdate")]);
    const file=download.suggestedFilename();
    assert.match(file,/^micaOS-\d+\.\d+\.\d+(?:-rc\d+)?\.mica$/);
    assert((await readFile(await download.path())).equals(await readFile(join(root,file))));
    await page.goto(url);
    await page.click('#liveGuide[href="docs/mica-web.html"]');
    assert.equal(await page.textContent("h1"),"Mica Web");
    assert.ok((await page.textContent("body")).includes("Connecta per Bluetooth"));
    await page.goto(url);
    await page.click("#preview");
    await page.waitForSelector("#screen[data-state]",{timeout:8000});
    assert.equal(await page.locator('a[href="./Installa-micaOS.html#actualitza"]').count(),1);
    for(const [id,view] of [["tryPomodoro",'#tryStudio #catalog .row:first-child [aria-label="Instal·la · Pomodoro"]'],
                         ["tryTasks",'#tryStudio #catalog .row:first-child [aria-label="Instal·la · Tasques"]'],
                         ["tryWifi",'#screen[data-wifi="1"]'],["tryCalendar",'#screen[data-calendar="0"][data-calendar-size="15"]'],["tryArrange","#tryStudio #arrangeEditor .deckRow:first-child"],["tryHome",'#screen[data-editor="1"]'],["tryDesigns","#tryStudio [data-design=meridia]"],["tryBoot","#demoBoot[open] #demo-triple"],["tryAP","#ap:not([hidden])"],["tryPhone","#pocket:not([hidden])"],
                         ["tryCamera",'#screen[data-value="Entrada"]'],["tryAlarms","#pocket:not([hidden])"],
                         ["tryPets","#tryStudio #portrait"],["tryApps","#tryStudio #catalog .row:first-child"]]){
      await page.goto(url);
      await page.click("#"+id);
      await page.locator(view).waitFor({state:"visible",timeout:8000});
    }
    await page.goto(url);
    await page.click('a[href="docs/copies-audio.html"]');
    assert.equal(await page.textContent("h1"),"Còpies automàtiques d’àudio");
    await page.locator('article img[src="previews/copies-approve.png"]').waitFor({state:"attached"});
    await page.goto(url);
    await page.click("#manageMica");
    await page.locator("body.direct #transports").waitFor({timeout:8000});
    await page.click('#transports [data-tab="transfer"]');
    await page.locator("body.direct #usbNetworks").waitFor();
    await page.click("#usbNetworks > summary");
    const copies=page.locator("#usbBackup");
    await copies.locator("#read").waitFor({timeout:8000});
    assert.equal(await copies.locator("h3").textContent(),"Còpies d’àudio");
    assert(await copies.locator("#editPanel").isHidden());
    assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
    await page.goto(url);
    await page.click("#start");
    assert.ok(new URL(page.url()).pathname.endsWith("Installa-micaOS.html"));
    await page.waitForFunction(()=>!document.querySelector("#install").disabled,{},{timeout:8000});
  });
}
