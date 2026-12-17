// Optional smoke test for the file shipped to users without the Mac bridge.
// Run with the matching Playwright WebKit and Firefox browser builds.
import {strict as assert} from "node:assert";
import {resolve} from "node:path";
import {pathToFileURL} from "node:url";
import {readFile,mkdir} from "node:fs/promises";
import {webkit,firefox} from "playwright-core";

const url=pathToFileURL(resolve(process.argv[2]||"build/Prova-micaOS.html")).href;
const output=resolve("build/previews/engines");
await mkdir(output,{recursive:true});
for(const engine of [webkit,firefox]){
  const browser=await engine.launch();
  const id=engine.name(),errors=[];
  // Exercise both the touch and mouse paths in fresh profiles.
  const touch=engine===webkit;
  const page=await browser.newPage({offline:true,hasTouch:touch,isMobile:touch,viewport:{width:1360,height:940}});
  page.setDefaultTimeout(11000);
  const press=selector=>touch?page.tap(selector):page.click(selector);
  page.on("pageerror",err=>errors.push(err.message));
  page.on("request",r=>{if(!/^(?:file|blob|data):/.test(r.url()))errors.push(r.url().slice(0,40))});
  const visible=async tag=>{
    await page.waitForTimeout(320);
    assert.equal(await page.locator("#bezel canvas:visible").count(),1,id+" · "+tag);
    assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),id+" · overflow in "+tag);
    assert.equal(await page.locator("nav button").count(),5);
    await page.screenshot({path:resolve(output,id+"-"+tag+".png")});
    assert.deepEqual(errors,[]);
  };
  try{
    await page.goto(url);await page.locator("#screen[data-state]").waitFor();
    await visible("start");
    await press("#arrangeHome");await page.locator("#arrangeEditor").waitFor();
    await press("#arrangeAdd");await press('.deckChoice[data-code="D"]');await press("#arrangeAdd");
    const deck=()=>page.locator(".deckRow").evaluateAll(rows=>rows.map(r=>r.dataset.code).join(""));
    assert.equal(await deck(),"0123D");await page.locator("#arrangeList").evaluate(e=>e.scrollIntoView({block:"center"}));
    const grip='.deckRow[data-code="D"] .deckGrip';
    // Drag with the browser's own pointer stream in both engines, then
    // use WebKit's touchscreen to exercise the one-finger tap controls.
    await page.waitForTimeout(330);
    await page.locator(grip).dragTo(page.locator('.deckRow[data-code="1"]'),{targetPosition:{x:64,y:8}});
    assert.equal(await deck(),"0D123");
    if(touch){
      await press(grip);await press(".deckMove button:first-child");
      assert.equal(await deck(),"D0123");
      await press(grip);await press(".deckMove button:nth-child(3)");
    }
    assert.equal(await deck(),"0D123");await visible("arrange");
    await press("#arrangeSync");await page.locator('#screen[data-pages="0D123"]').waitFor({state:"attached"});
    await page.locator("#arrange:not([inert])").waitFor();
    await press('.deckRow[data-code="D"] .deckHide');await press("#arrangeSync");
    await page.locator('#screen[data-pages="0123"]').waitFor({state:"attached"});
    await page.locator("#arrange:not([inert])").waitFor();await press("#leaveStudio");
    await press("#editHome");await page.locator('#screen[data-editor="1"]').waitFor();await page.waitForTimeout(740);
    const tap=async(x,y)=>{
      const b=await page.locator("#screen").boundingBox(),px=b.x+b.width*x/466,py=b.y+b.height*y/466;
      if(touch)await page.touchscreen.tap(px,py);
      else await page.mouse.click(px,py,{delay:90});
      await page.waitForTimeout(220);
    };
    await tap(233,340);await tap(311,364);await tap(148,274);await tap(318,292);
    await page.locator('#screen[data-editor="2"][data-pages="01D23"]').waitFor();
    await visible("home");await tap(311,370);await tap(299,404);
    await page.locator('#screen[data-editor="0"][data-current="D"]').waitFor();
    await press('[data-route="43"]');await page.locator("#page").filter({hasText:"Dreceres"}).waitFor();
    await visible("shortcuts");
    const b=await page.locator("#screen").boundingBox();
    if(touch)await page.touchscreen.tap(b.x+b.width*0.25,b.y+b.height*0.4);
    else await page.mouse.click(b.x+b.width*0.25,b.y+b.height*0.4,{delay:120});
    await page.locator("#page").filter({hasText:"Llanterna"}).waitFor();
    await visible("light");
    await press('.controls [data-route="20"]');
    await page.setViewportSize({width:390,height:844});await press("#tryDesigns");
    await page.locator("#designPreview").waitFor();await visible("editor");
    await press("#liveWatch");await page.locator("#screen:visible").waitFor();
    await visible("watch");
    await press('header [data-tab="profile"]');
    await page.fill("#phrase","Una prova temporal");await page.fill("#repeat","Una prova temporal");
    const [download]=await Promise.all([page.waitForEvent("download"),press("#export")]);
    const file=await readFile(await download.path());
    assert.equal(file.subarray(0,6).toString(),"MWEB1.");
    await page.setInputFiles("#archive",{name:"Disseny.micaweb",mimeType:"application/octet-stream",buffer:file});
    await page.fill("#phrase","Una prova temporal");
    let prompt="";
    page.once("dialog",d=>{prompt=d.message();return d.accept()});
    await press("#restore");
    await page.locator('[data-page="start"]:visible').waitFor();
    assert.match(prompt,/Recupera el disseny/);
    await page.locator('#screen[data-pages="01D23"]').waitFor();
    await visible("restore");
    console.log(id,browser.version(),touch?"· drag + touch taps":"· mouse drag","· file, WASM, home pages, shortcuts, light, editor, MWEB1 save and restore offline OK");
  }catch(e){
    await page.screenshot({path:resolve(output,id+"-issue.png")}).catch(()=>{});
    console.error(id,errors,await page.textContent("#profileReport").catch(()=>""));
    process.exitCode=1;console.error(e.message);
  }finally{await browser.close()}
}
