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

// Headless WebKit on a scaled Mac display can place the window off-screen
// and deliver even a simple mouse click outside the viewport. Measure its
// transform on a separate blank document, before opening the offline file.
async function mousePosition(page,engine){
  if(engine!==webkit || process.platform!=="darwin")return (x,y)=>[x,y];
  await page.setContent('<button style="position:absolute;left:100px;top:100px;width:50px;height:40px">Prova</button>');
  await page.evaluate(()=>{
    window.samples=[];
    document.addEventListener("pointerdown",e=>window.samples.push([e.clientX,e.clientY,e.target.tagName,e.isTrusted]));
  });
  await page.mouse.click(100,100);
  await page.mouse.click(900,760);
  const [[x0,y0],[x1,y1]]=await page.evaluate(()=>window.samples);
  const point=(x,y)=>[Math.round(100+(x-x0)*800/(x1-x0)),Math.round(100+(y-y0)*660/(y1-y0))];
  await page.mouse.click(...point(125,120));
  const [x,y,target,trusted]=await page.evaluate(()=>window.samples[2]);
  assert(trusted && target==="BUTTON" && Math.abs(x-125)<2 && Math.abs(y-120)<2,"WebKit · mouse coordinates");
  return point;
}

async function drag(page,point,from,to){
  const source=await page.locator(from).boundingBox();
  const x=source.x+source.width/2,y=source.y+source.height/2;
  await page.mouse.move(...point(x,y));await page.mouse.down();
  await page.mouse.move(...point(x+12,y+10));
  await page.locator(".deckGhost").waitFor();
  const dest=await page.locator(to||"#arrangeBin").boundingBox();
  await page.mouse.move(...point(dest.x+dest.width/2,dest.y+(to?10:dest.height/2)),{steps:14});
  await page.locator(to?to+".deckBefore":"#arrangeBin.over").waitFor();
  await page.mouse.up();
  await page.locator(".deckGhost").waitFor({state:"detached"});
}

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
    const point=await mousePosition(page,engine);
    await page.goto(url);await page.locator("#screen[data-state]").waitFor();
    await visible("start");
    if(touch)await page.setViewportSize({width:390,height:844});
    await press("#arrangeHome");await page.locator("#arrangeEditor").waitFor();
    const deck=()=>page.locator(".deckRow").evaluateAll(rows=>rows.map(r=>r.dataset.code).join(""));
    await press("#arrangeAdd");await press('.deckChoice[data-code="D"]');await press("#arrangeFaces");
    await page.locator("#arrangeLibrary").evaluate(e=>e.scrollIntoView({block:"center"}));
    await drag(page,point,'.deckChoice[data-code="8"]','.deckRow[data-code="0"]');
    assert.equal(await deck(),"80123D");
    await press("#arrangeAdd");await press('.deckRow[data-code="8"] .deckHide');
    assert.equal(await deck(),"0123D");await page.locator("#arrangeList").evaluate(e=>e.scrollIntoView({block:"center"}));
    const grip='.deckRow[data-code="D"] .deckGrip';
    // Drag with the browser's own pointer stream in both engines, then
    // use WebKit's touchscreen to exercise the one-finger tap controls.
    await page.waitForTimeout(330);
    await drag(page,point,grip,'.deckRow[data-code="1"]');
    assert.equal(await deck(),"0D123");
    if(touch){
      await press(grip);await press(".deckMove button:first-child");
      assert.equal(await deck(),"D0123");
      await press(grip);await press(".deckMove button:nth-child(3)");
    }
    assert.equal(await deck(),"0D123");await visible("arrange");
    await press("#arrangeSync");await page.locator('#screen[data-pages="0D123"]').waitFor({state:"attached"});
    await page.locator("#arrange:not([inert])").waitFor();
    await page.locator("#arrangeList").evaluate(e=>e.scrollIntoView({block:"center"}));
    await drag(page,point,grip,null);assert.equal(await deck(),"0123");
    await press("#arrangeSync");
    await page.locator('#screen[data-pages="0123"]').waitFor({state:"attached"});
    await page.locator("#arrange:not([inert])").waitFor();await press("#leaveStudio");
    if(touch)await page.setViewportSize({width:1360,height:940});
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
    await page.goto("about:blank");
    await page.goto(url+"#calendari");
    await page.locator('#screen[data-calendar="0"][data-calendar-size="15"]').waitFor({state:"attached"});
    const date=new Date(Date.now()+3600000).toISOString().replace(/[-:]/g,"").slice(0,15)+"Z";
    const raw=["BEGIN:VCALENDAR","VERSION:2.0","BEGIN:VEVENT","UID:engines","DTSTART:"+date,
      "SUMMARY:Teatre","RRULE:FREQ=DAILY;COUNT=3","END:VEVENT","END:VCALENDAR"].join("\r\n");
    await page.setInputFiles("#mcFile",{name:"Teatre.ics",mimeType:"text/calendar",buffer:Buffer.from(raw)});
    await page.locator("#mcStatus").filter({hasText:"3 cites"}).waitFor();
    await page.locator('#screen[data-calendar-size="18"]').waitFor({state:"attached"});
    for(const mode of ["week","day","list","month"]){
      const selector='[data-mc-view="'+mode+'"]';
      await press(selector);assert.equal(await page.getAttribute(selector,"aria-pressed"),"true");
      if(mode==="list")assert.equal(await page.locator("#mcEvents .mcEvent b").filter({hasText:"Teatre"}).count(),3);
    }
    await page.locator("#mcRoot").evaluate(e=>e.scrollIntoView());
    await visible("calendar");
    console.log(id,browser.version(),touch?"· drag + touch taps":"· mouse drag","· file, WASM, home pages, shortcuts, light, calendar Worker, four views, editor, MWEB1 save and restore offline OK");
  }catch(e){
    await page.screenshot({path:resolve(output,id+"-issue.png")}).catch(()=>{});
    console.error(id,errors,await page.textContent("#profileReport").catch(()=>""));
    process.exitCode=1;console.error(e.message);
  }finally{await browser.close()}
}
