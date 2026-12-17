// Run against the extracted offline SDK with no network or companion service.
import {strict as assert} from "node:assert";
import {join,resolve} from "node:path";
import {pathToFileURL} from "node:url";
import {readFile,mkdir} from "node:fs/promises";
import {chromium} from "playwright-core";

assert(process.argv[2],"Pass the directory of the extracted creator kit");
const dir=resolve(process.argv[2]);
const url=name=>pathToFileURL(join(dir,name)).href;
const start=url("Comenca-aqui.html");
const browser=await chromium.launch({executablePath:process.env.CHROME_BIN});
try{
  const page=await browser.newPage({offline:true});
  page.setDefaultTimeout(7500);
  const errors=[];
  page.on("pageerror",error=>errors.push(error.message));
  page.on("console",msg=>{if(msg.type()==="error")errors.push(msg.text())});
  page.on("request",r=>{if(/^https?:/.test(r.url()))errors.push(r.url())});
  for(const width of [320,390,820,1280]){
    await page.setViewportSize({width,height:870});
    for(const file of ["Comenca-aqui.html","docs/mica2.html","docs/mic2.html","docs/boto.html","docs/gestos.html","docs/credits.html"]){
      await page.goto(url(file));
      assert(await page.evaluate(()=>[...document.images].every(i=>i.complete&&i.naturalWidth)),file);
      assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),file+" overflow at "+width);
      if(page.url()===start && process.env.MICA_SDK_PREVIEWS){
        const path=process.env.MICA_SDK_PREVIEWS;
        await mkdir(path,{recursive:true});
        await page.screenshot({path:join(path,"sdk-"+width+".png"),fullPage:true});
      }
    }
  }
  for(const id of ["marea","meridia","refugi","radar","pot","ritme","llanterna"]){
    await page.goto(start);
    await page.locator('[data-example="'+id+'"]').click();
    assert.equal(await page.locator('a[href*="Installa-micaOS.html"]').count(),0);
    const editor=page.locator("#tryStudio");
    await editor.locator("#sync:enabled").waitFor();
    await editor.locator("#designSave:enabled").waitFor();
    assert.equal(await editor.locator("#designId").inputValue(),id);
    const [download]=await Promise.all([page.waitForEvent("download"),editor.locator("#designSave").click()]);
    const app=["pot","ritme","llanterna"].includes(id);
    const file=id+(app?".micaapp":".micaface");
    assert.equal(download.suggestedFilename(),file);
    assert.deepEqual(await readFile(await download.path()),await readFile(join(dir,"designs",app?"apps":"faces",file)));
    console.log("OK · "+file);
  }
  await page.goto(start);
  await page.locator("nav a[href$='#crea']").click();
  await page.locator("#tryStudio #designSave:enabled").waitFor();
  await page.goto(start);
  await page.locator("nav a[href$='#boto']").click();
  await page.locator("#demoBoot[open] #demo-shortcut").waitFor();
  await page.goto(start);
  await page.locator('a[href$="#ordena"]').first().click();
  await page.locator("#tryStudio #arrangeEditor .deckRow").first().waitFor();
  await page.click('#arrangeAdd');await page.click('.deckChoice[data-code="D"]');await page.click('#arrangeSync');
  await page.locator('#screen[data-pages="0123D"]').waitFor();
  for(const [hash,route] of [["inici",'data-editor="1"'],["dreceres",'data-panel="1"'],["avisos",'data-panel="3"'],["llanterna",'data-app="8"']]){
    await page.goto(start);
    await page.locator('a[href$="#'+hash+'"]').first().click();
    await page.locator('#screen['+route+']').waitFor();
  }
  assert.deepEqual(errors,[]);
  console.log("SDK offline · 6 pages at 4 widths · 7 identical downloads · home sync, editor, BOOT, quick panel, alerts and flashlight");
}finally{
  await browser.close();
}
