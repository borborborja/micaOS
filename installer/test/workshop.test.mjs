import {panelTab} from "../fixtures/panel.mjs";
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { after, before, test } from "node:test";
import { chromium } from "playwright-core";
import smooth from "../../tests/smooth.cjs";
import Pet from "../../sdk/pet.js";

const url = new URL("../../build/Prova-micaOS.html",import.meta.url);
let browser;
before(async()=>{browser=await chromium.launch({executablePath:process.env.CHROME_BIN})});
after(async()=>{await browser?.close()});

function crc(bytes) {
  let n=-1;
  for(const byte of bytes){
    n^=byte;
    for(let i=0;i<8;i++)n=(n>>>1)^((n&1)?0xedb88320:0);
  }
  return ((~n)>>>0).toString(16).padStart(8,"0");
}
async function workshop(t,tab="mascotes",width=1280) {
  const page=await browser.newPage({offline:true,viewport:{width,height:width<360?640:860},
    hasTouch:width<500,isMobile:width<500});
  page.setDefaultTimeout(7500);
  const errors=[];
  page.on("pageerror",err=>errors.push(err.message));
  page.on("request",r=>{if(!/^(?:file|blob|data):/.test(r.url()))errors.push(r.url().slice(0,40))});
  t.after(async()=>{await page.close();assert.deepEqual(errors,[])});
  await page.goto(url.href+"#"+tab);
  const screen=page.locator("#screen"),inPanel=tab==="panell";
  let doc=page;
  if(inPanel) {
    for(const n of [1,2])await page.locator('#ap[data-step="'+n+'"] #proceed').click();
    await page.locator('#ap[data-step="3"]').waitFor();
    doc=page.frameLocator("#preview");
    const pin=(await screen.getAttribute("aria-label")).match(/\d{6}/)[0];
    await doc.locator("#pin").fill(pin);
    await doc.locator("#login button").click();
    await doc.locator("#panel").waitFor();
    await panelTab(page,"settings");
    await doc.locator("[name=name]").fill("Canvi pendent");
    await panelTab(page,"start");
    await doc.locator("[data-action=workshop]").click();
  }
  const host=doc.locator(inPanel?"#studio":"#tryStudio");
  const get=selector=>host.locator(selector),click=selector=>get(selector).click();
  const status=async re=>get("#status").filter({hasText:re}).waitFor({state:"visible"});
  const ready=async()=>get("#connection").filter({hasText:/MiB|KiB/}).waitFor();
  await ready();
  const tap=async(x,y)=>{
    await screen.scrollIntoViewIfNeeded();
    const rect=await screen.boundingBox();
    await page.mouse.click(rect.x+x*rect.width/466,rect.y+y*rect.height/466);
  };
  const approve=async(yes=true)=>{
    await status(/Confirma el canvi/);
    await page.locator('#screen[data-app="-2"]').waitFor();
    await page.waitForTimeout(720);
    await tap(yes?315:149,338);
  };
  return {page,doc,screen,get,click,status,ready,tap,approve,host};
}
async function exportPet(page,click,format="MPX1"){
  const [file]=await Promise.all([page.waitForEvent("download"),click("#exportPet")]);
  assert.equal(await file.failure(),null);
  const bytes=await readFile(await file.path());
  assert.equal(file.suggestedFilename(),"mica-"+crc(bytes)+".micapet");
  assert.equal(bytes.subarray(0,4).toString(),format);
  if(format==="MPX1")assert.equal(bytes.length,80+bytes[4]*702);
  else assert.equal(Pet.mpxInfo(bytes).count,bytes[4]);
  return bytes;
}
test("Three profile companions · separate approvals, inventory, replacement and removal",async t=>{
  const {page,get,click,status,approve}=await workshop(t,"mascotes",360);
  const target=i=>get("#petTargets button").nth(i);
  assert.equal(await get("#petTargets button").count(),3);
  const assign=async(i,name)=>{
    await target(i).click();
    assert.equal(await target(i).getAttribute("aria-pressed"),"true");
    await get("#petName").fill(name);
    await click("#adopt");await approve();
    await status(/ja viu al rellotge/);
    assert.match(await get("#petOnWatch").textContent(),new RegExp(name));
  };
  await assign(0,"Sol");
  await assign(1,"Gala");
  await assign(2,"Lluna");
  assert.equal(await page.locator("#name").inputValue(),"Sol");
  await target(1).click();
  assert.match(await get("#petOnWatch").textContent(),/Gala/);
  await click("#petOnWatch .danger");await approve();await status(/recuperat/);
  assert.equal(await get("#petOnWatch .row").count(),0);
  await target(2).click();assert.match(await get("#petOnWatch").textContent(),/Lluna/);
  await target(0).click();assert.match(await get("#petOnWatch").textContent(),/Sol/);
});
test("create offline, name, edit, save, reject, adopt and restore an animated companion",async t=>{
  const {page,get,click,status,approve,screen}=await workshop(t);
  assert.equal(await get("#species option").count(),14);
  assert.equal(await get("#pose option").count(),10);
  assert.ok(await get("#imagine").isHidden());
  await get("#prompt").fill("Un gat taronja amb ulleres i un mocador blau. Que es digui Xispa");
  await click("#create");
  await status(/Disseny creat aquí/);
  assert.equal(await get("#petName").inputValue(),"Xispa");
  assert.equal(await get("#species").inputValue(),"gat");
  assert.equal(await get("#wear").inputValue(),"mocador");
  assert.equal(await get("#eyes").inputValue(),"ulleres");
  await click("#editTab");
  await get("#pattern").selectOption("ratlles");
  await get("#nature").selectOption("2");
  await click("#keep");
  assert.equal(await get("#savedCount").textContent(),"1 / 8");
  await click("#next");
  assert.notEqual(await get("#species").inputValue(),"gat");
  await click("#shelf .row button:first-child");
  assert.equal(await get("#pattern").inputValue(),"ratlles");
  const pet=await exportPet(page,click);
  assert.equal(pet.length,51326);
  assert.equal(pet[5],2);
  assert.equal(pet.subarray(8,8+pet[6]).toString(),"Xispa");
  const cells=new Set();
  for(let f=57;f<73;++f)cells.add(crc(pet.subarray(80+f*702,80+(f+1)*702)));
  assert.equal(cells.size,16);
  await click("#quickSend");
  await approve(false);
  await status(/cancel·lat/);
  assert.equal(await get("#petOnWatch .row").count(),0);
  await click("#adopt");await approve();
  await status(/ja viu al rellotge/);
  assert.match(await get("#petOnWatch").textContent(),new RegExp("Xispa.*"+crc(pet)));
  assert.equal(await page.locator("#name").inputValue(),"Xispa");
  await click("#quickSend");await status(/ja és al rellotge/);
  await click("#petOnWatch .danger");await approve();await status(/recuperat/);
  assert.equal(await page.locator("#name").inputValue(),"Mica");
  assert.equal(await screen.getAttribute("data-app"),null);
  await click("#shelf .danger");await click("#shelf .danger");
  assert.equal(await get("#savedCount").textContent(),"0 / 8");
});

test("install and use a real WASM miniapp, retain state on exit, update and remove it",async t=>{
  const {page,get,click,status,tap,approve,screen}=await workshop(t,"apps");
  const face=async()=>{
    await page.locator("#showFace").click();
    await page.waitForFunction(()=>{
      const view=document.querySelector("#screen");
      return !view.hasAttribute("data-app") && (Number(view.dataset.state)&256) && !document.querySelector("#tryStudio").inert;
    });
  };
  assert.equal(await get("#catalog .row").count(),11);
  assert.equal(await get("#capacity").textContent(),"0 / 8");
  await click("#catalog .row:first-child button");await approve();await status(/App instal·lada/);
  assert.equal(await get("#capacity").textContent(),"1 / 8");
  await click("#installed button:first-child");
  await page.locator('#screen[data-value="0 / 8"]').waitFor();
  await page.waitForTimeout(470);
  for(let i=0;i<3;i++){await tap(233,264);await page.waitForTimeout(140)}
  await page.locator('#screen[data-value="3 / 8"]').waitFor();
  await click("#installed .danger");await status(/surt d’aquesta app/);
  await face();
  await click("#installed button:first-child");
  await page.locator('#screen[data-value="3 / 8"]').waitFor();
  await face();
  const original=await readFile(new URL("../../apps/aigua.micaapp",import.meta.url),"utf8");
  const upgrade=original.replace("|aigua|1|","|aigua|2|");
  const input=get("#appFile");
  await input.setInputFiles({name:"nova.micaapp",mimeType:"text/plain",buffer:Buffer.from(upgrade)});
  await get("#imported button").first().click();await approve();await status(/App instal·lada/);
  assert.match(await get("#installed").textContent(),/v2/);
  await click("#installed button:first-child");
  await page.locator('#screen[data-value="0 / 8"]').waitFor();
  // Remove immediately after requesting the face, even on a slow renderer.
  await page.locator("#showFace").click();
  await page.locator("#tryStudio:not([inert])").waitFor();
  assert.equal(await screen.getAttribute("data-app"),null);
  await click("#installed .danger");await approve();await status(/dades esborrades/);
  assert.equal(await get("#capacity").textContent(),"0 / 8");
  await click("#menuTab");
  assert.equal(await get("#switches input").count(),7);
  assert.equal(await get("#switches .code").count(),3);
  await get("#switches input").first().uncheck();
  await click("#applyMenu");await status(/Menú desat/);
  await click("#sync");await get("#sync:enabled").waitFor();
  assert.equal(await get("#switches input").first().isChecked(),false);
  await click("#restoreMenu");await status(/Menú desat/);
  assert.equal(await get("#switches input").first().isChecked(),true);
  assert.equal(await screen.getAttribute("data-app"),null);
  await page.locator("#leaveStudio").click();
  await page.locator("#tryPets").click();
  await get("#stage").waitFor();
});

test("strict file inputs leave the installed inventory untouched",async t=>{
  const {page,get,click,status}=await workshop(t);
  const original=await exportPet(page,click);
  await click("#fileTab");
  const load=async buffer=>get("#petFile").setInputFiles({name:"prova.micapet",mimeType:"application/octet-stream",buffer});
  const badName=Buffer.from(original);badName[6]=240;
  const empty=Buffer.from(original);empty.fill(0,80,782);
  for(const bytes of [badName,empty,original.subarray(0,81)]){
    await load(bytes);
    await status(/incomplet|incompatible/);
  }
  await load(original);await status(/Importació completada/);
  assert.equal(await get("#recolor input").count(),15);
  assert.deepEqual(await exportPet(page,click),original);
  await get("#petName").fill("A|B");
  await click("#quickSend");await status(/Tria un nom/);
  await click("#appsTab");
  const originalApp=await readFile(new URL("../../apps/daus.micaapp",import.meta.url),"utf8");
  for(const source of ["<script>throw 1</script>","x".repeat(2050),originalApp.replace("a?6","a/0"),
    originalApp.replace("a?6",":8"),originalApp.replace("Daus","A\nB"),originalApp.replace("a?6","a=99999")]){
    await get("#appFile").setInputFiles({name:"no.micaapp",mimeType:"text/plain",buffer:Buffer.from(source)});
    await status(/MICA1|2.048/);
  }
  assert.equal(await get("#imported .row").count(),0);
  assert.equal(await get("#capacity").textContent(),"0 / 8");
  const safe=originalApp.replace("Daus","<b>Daus</b>").replace("daus|1","extra|1");
  await get("#appFile").setInputFiles({name:"text.micaapp",mimeType:"text/plain",buffer:Buffer.from(safe)});
  await status(/Revisa el nom/);
  assert.equal(await get("#imported b").innerText(),"<b>Daus</b>");
  assert.equal(await get("#imported b b").count(),0);
});

test("the PIN-protected AP and the simulator use the same firmware inventory and preserve unsaved settings",async t=>{
  const {page,get,click,doc,status,approve}=await workshop(t,"panell");
  await get("#prompt").fill("Una granota rosa amb corona que es digui Salt");
  await click("#create");await click("#quickSend");
  await approve();await status(/viu al rellotge/);
  assert.match(await get("#petOnWatch").textContent(),/Salt/);
  assert.equal(await doc.locator("#device").textContent(),"Salt");
  await panelTab(page,"start");
  await doc.locator("[data-action=arrange]").click();
  await get("#arrangeEditor").waitFor();
  await click("#arrangeAdd");await click("#arrangeWidgets");await click('.deckChoice[data-code="R"]');
  await click("#arrangeFaces");await click('.deckChoice[data-code="9"]');await click("#arrangeAdd");
  await click('.deckRow[data-code="9"] .deckPage');
  await click('.deckRow[data-code="3"] .deckHide');
  await get('.deckRow[data-code="R"] .deckGrip').press("Home");
  await click("#arrangeSync");await approve(false);await status(/cancel·lat/);
  assert(!await get("#arrangeSync").isDisabled());
  await click("#arrangeSync");await approve();await status(/Inici sincronitzat/);
  await click("#sync");await get("#arrange:not([inert])").waitFor();
  assert.equal(await get(".deckRow").evaluateAll(rows=>rows.map(r=>r.dataset.code).join("")),"R0129");
  await panelTab(page,"settings");
  assert.equal(await doc.locator("[name=name]").inputValue(),"Canvi pendent");
  assert.equal(await doc.locator("[name=face]").evaluate(e=>e.selectedIndex),9);
  await panelTab(page,"start");
  await doc.locator("[data-action=catalogue]").click();
  await click("#shop-app");await get(".shopCard").filter({hasText:"Gots d’aigua"}).click();
  await click("#shopInstall");await approve();await status(/App instal·lada/);
  await page.locator("#quit").click();
  await page.locator("#tryApps").click();
  await page.locator("#tryStudio #installed .row").waitFor();
  assert.match(await page.locator("#tryStudio #installed").textContent(),/Gots d’aigua/);
  await page.locator("#tryStudio #petsTab").click();
  assert.match(await page.locator("#tryStudio #petOnWatch").textContent(),/Salt/);
  await page.locator("#tryStudio #arrangeTab").click();
  await page.locator('#tryStudio .deckRow[data-code="9"]').waitFor();
  assert.equal(await page.locator("#tryStudio .deckRow").evaluateAll(rows=>rows.map(r=>r.dataset.code).join("")),"R0129");
});

for(const width of [320,390,840,970,1440])test("workshop fits "+width+"px and stays usable",async t=>{
  const {get,click,host,page}=await workshop(t,"mascotes",width);
  const fits=async()=>{
    assert.ok(await host.evaluate(h=>h.scrollWidth<=h.clientWidth+1));
    assert.equal(await page.evaluate(()=>document.documentElement.scrollWidth),width);
  };
  await fits();
  assert.ok(await get("#quickSend").evaluate(b=>b.getBoundingClientRect().width>=54));
  await click("#editTab");await get("#petName").fill("MMMMMMMMMMMMMMMMMMMMMMMM");await fits();
  await click("#keep");await fits();
  await click("#appsTab");await fits();
  await click("#menuTab");await fits();
});

// Synthetic stationary tiles only exercise the importer. No user pet account
// or external artwork is consulted, and nothing is sent to a remote service.
test("local conversion of v1 PNG and v2 WebP sheets preserves grid boundaries and rejects stray ink",async t=>{
  const {page,get,click,status,approve}=await workshop(t,"mascotes",390);
  const generate=async(rows,format,problem=false,scale=1)=>{
    const image=await page.evaluate(([rows,format,problem,scale])=>{
      const canvas=document.createElement("canvas");
      canvas.width=1536*scale;canvas.height=rows*208*scale;
      const c=canvas.getContext("2d");
      c.scale(scale,scale);
      for(let y=0;y<rows;y++){
        for(let x=0;x<[6,8,8,4,5,8,6,6,6,8,8][y];x++){
          c.fillStyle="hsl("+((y*35+x*3)%360)+"deg,73%,58%)";
          c.fillRect(192*x+45,208*y+20,90,160);
          c.fillStyle="#101617";c.fillRect(192*x+62+x*4,208*y+60,14,19);
          c.fillStyle="#f1faf5";c.fillRect(192*x+116,208*y+121,32,27);
        }
      }
      if(problem)c.fillRect(7*192+10,10,9,9);
      return canvas.toDataURL("image/"+format,.9);
    },[rows,format,problem,scale]);
    assert.ok(image.startsWith("data:image/"+format+";base64,"));
    return {name:"Estel."+format,mimeType:"image/"+format,buffer:Buffer.from(image.split(",")[1],"base64")};
  };
  const [picker]=await Promise.all([page.waitForEvent("filechooser"),click("#fromChatGPT")]);
  const scaled=await generate(11,"png",false,0.5);
  await picker.setFiles(scaled);
  await status(/ChatGPT Pets · 73 fotogrames/);
  assert.equal(await get("#recipe").textContent(),"ChatGPT Pets");
  const first=await exportPet(page,click);
  assert.equal(first[4],73);
  await get("#petName").fill("Lluna");
  await get("#nature").selectOption("2");
  await click("#smoothPet");
  await get("#styleInfo").filter({hasText:/Suau · 144 × 156/}).waitFor();
  assert(await get("#paintTab").isHidden());
  assert.equal(await get("#portrait").evaluate(c=>c.style.imageRendering),"auto");
  const high=await exportPet(page,click,"MPX2");
  assert.equal(high[5],2);assert.equal(Pet.mpxInfo(high).name,"Lluna");
  assert.equal(high[7],12);
  await click("#pixelPet");
  assert(await get("#paintTab").isVisible());
  await get("#petName").fill("Estel");await get("#nature").selectOption("0");
  assert.deepEqual(await exportPet(page,click),first);
  await get("#coatFile").setInputFiles(scaled);
  await status(/ChatGPT Pets · 73 fotogrames/);
  assert.ok(await get("#coatLab").isHidden());
  assert.deepEqual(await exportPet(page,click),first);
  await click("#fileTab");
  await get("#petFile").setInputFiles(await generate(9,"png",true));
  await status(/fora de les cel·les/);
  await get("#petFile").setInputFiles(await generate(9,"png"));
  await status(/Importació completada/);
  assert.equal(await get("#petName").inputValue(),"Estel");
  assert.ok(await get('#pose option[value="9"]').isDisabled());
  const v1=await exportPet(page,click);assert.equal(v1.length,40094);
  assert.equal(v1[4],57);
  await click("#smoothPet");
  assert.equal((await exportPet(page,click,"MPX2"))[4],57);
  await click("#pixelPet");
  await click("#fileTab");await get("#petFile").setInputFiles(await generate(11,"webp"));
  await status(/Importació completada/);
  assert.ok(await get('#pose option[value="9"]').isEnabled());
  const v2=await exportPet(page,click);assert.equal(v2.length,51326);
  assert.equal(v2[4],73);
  await click("#quickSend");await approve();await status(/viu al rellotge/);
  assert.match(await get("#petOnWatch").textContent(),new RegExp("Estel.*"+crc(v2)));
});

for(const tab of ["mascotes","panell"])test("MPX2 · send and remove a large smooth pet through "+tab,async t=>{
  const {get,click,status,approve}=await workshop(t,tab,392);
  const bytes=smooth();
  const choose=buffer=>get("#petFile").setInputFiles({name:"Sol.micapet",mimeType:"application/octet-stream",buffer});
  await click("#fileTab");await choose(bytes);
  await status(/Importació completada/);
  assert(await get("#petStyles").isHidden());assert(await get("#paintTab").isHidden());
  assert.match(await get("#styleInfo").innerText(),/Suau · 144 × 156/);
  await click("#quickSend");await approve();await status(/viu al rellotge/);
  assert.match(await get("#petOnWatch").textContent(),new RegExp("Sol.*"+crc(bytes)));
  const bad=Buffer.from(bytes);bad[376]=0;
  await choose(bad);await status(/malmesa/);
  assert.equal(await get("#petName").inputValue(),"Sol");
  await click("#petOnWatch .danger");await approve();await status(/recuperat/);
});

test("cancel the watch prompt and return to a readable catalogue",async t=>{
  const {page,get,click,status}=await workshop(t,"apps");
  await click("#catalog .row:first-child button");await status(/Confirma el canvi/);
  await click("#cancel");await status(/cancel·lada/);
  await page.locator('#screen[data-app="-2"]').waitFor({state:"detached"});
  await click("#sync");
  await get("#sync:enabled").waitFor();
  assert.equal(await get("#capacity").textContent(),"0 / 8");
  assert.equal(await get("#catalog .row").count(),11);
});

test("draw one mark on a moving face, undo it, revise a single pose, zoom and cancel without changing the saved animation",async t=>{
  const {page,get,click,status,host}=await workshop(t,"mascotes",320);
  const original=await exportPet(page,click);
  await click("#paintTab");
  await get("#paintCanvas").waitFor();
  const fit=async()=>assert.ok(await host.evaluate(h=>h.scrollWidth<=h.clientWidth+1));
  await fit();
  const draw=async(x,y)=>{
    const grid=get("#paintCanvas");
    await grid.scrollIntoViewIfNeeded();
    const b=await grid.boundingBox();
    await page.touchscreen.tap(b.x+(x+.5)*b.width/36,b.y+(y+.5)*b.height/39);
  };
  await click("#paintPalette button:nth-child(14)");
  await draw(17,12);
  await click("#paintUndo");assert.ok(await get("#paintUndo").isDisabled());
  await click("#paintRedo");assert.ok(await get("#paintRedo").isDisabled());
  await click("#paintZoom");await fit();await click("#paintPan");
  assert.ok(await get("#paintPan").getAttribute("aria-pressed")==="true");
  await click("#paintZoom");
  await click("#paintApply");await status(/Dibuix aplicat/);
  const changed=await exportPet(page,click);
  assert.equal(original.length,changed.length);
  const differences=[];
  for(let f=0;f<73;f++) {
    const start=80+f*702;
    const modified=[];
    for(let i=0;i<702;i++)if(original[start+i]!==changed[start+i])modified.push(i);
    assert.equal(modified.length,1,"Changed pixels in frame "+f);
    differences.push(modified[0]);
  }
  assert.ok(new Set(differences).size>=6,"Stroke follows the head");
  await click("#paintTab");
  await get("#paintScope").selectOption("one");
  await get("#paintPose").selectOption("3");await click("#paintNext");
  assert.equal(await get("#paintFrame").textContent(),"2/4");
  await click("#paintMirror");await draw(9,3);
  await click("#paintApply");await status(/Dibuix aplicat/);
  const revised=await exportPet(page,click);
  const at=80+(22+1)*702;
  assert.deepEqual(revised.subarray(0,at),changed.subarray(0,at));
  assert.deepEqual(revised.subarray(at+702),changed.subarray(at+702));
  const nibble=(x,y)=>(revised[at+y*18+(x>>1)]>>(x%2===0?4:0))&15;
  assert.equal(nibble(9,3),13);assert.equal(nibble(26,3),13);
  await click("#paintTab");await click("#paintBlank");await click("#paintBlank");await click("#paintApply");
  await status(/almenys vuit/);
  await click("#paintBack");
  assert.deepEqual(await exportPet(page,click),revised);
});

test("editable examples reproduce the Android and reference-coat MPX1 exports byte for byte",async t=>{
  const {page,click,get}=await workshop(t);
  for(const [name,index] of [["Xispa",0],["Troc",1],["Nuc",2]]){
    await click("#petsSaved");
    await get("#samples .row").nth(index).locator("button").click();
    assert.equal(await get("#petName").inputValue(),name);
    assert.ok(await get("#parts").isVisible());
    const backup=await readFile(new URL("../../mascotes/"+name+".micapet",import.meta.url));
    assert.deepEqual(await exportPet(page,click),backup);
  }
});

// Synthetic colour chart, generated in the same decoder under test. No test
// depends on a personal photograph or on a network connection.
async function coatSource(page,type="image/jpeg",blank=false){
  const payload=await page.evaluate(({type,blank})=>{
    const art=document.createElement("canvas");art.width=480;art.height=560;
    const pen=art.getContext("2d");
    if(!blank){
      pen.fillStyle="#262626";pen.fillRect(0,0,480,560);
      pen.fillStyle="#646978";pen.fillRect(35,0,150,560);
      pen.fillStyle="#fcf5e1";pen.fillRect(208,0,88,560);
      pen.fillStyle="#de783d";pen.fillRect(275,230,88,55);
      pen.fillStyle="#de783d";pen.fillRect(152,176,55,120);
    }
    return art.toDataURL(type,.92).split(",")[1];
  },{type,blank});
  return {name:"ONLY_PRIVATE_FILE_A.unknown",mimeType:"application/octet-stream",buffer:Buffer.from(payload,"base64")};
}

test("reference coat is local, editable and animated, with no source retained on cancel or apply",async t=>{
  const {get,click,status,page,approve}=await workshop(t,"mascotes",380);
  await click("#editTab");
  await get("#species").selectOption("gos");
  await get("#hat").selectOption("corona");
  await get("#petName").fill("Lluna");
  const initial=await exportPet(page,click);
  await click("#ideaTab");
  const image=await coatSource(page);
  const [dialog]=await Promise.all([page.waitForEvent("filechooser"),click("#fromPhoto")]);
  await dialog.setFiles(image);
  await get("#coatPhoto").waitFor();
  assert.equal(await get("#coatShape").inputValue(),"gos");
  const preview=async()=>get("#coatPet").evaluate(e=>e.toDataURL());
  const untouched=await preview();
  await click("#coatRotate");
  await page.waitForTimeout(100);
  assert.notEqual(await preview(),untouched);
  await get("#coatPhoto").press("+");
  assert.equal(await get("#coatZoom").inputValue(),"152");
  await click("#coatBack");
  const empty=async()=>get("#coatPhoto").evaluate(e=>!e.getContext("2d").getImageData(0,0,e.width,e.height).data.some(Boolean));
  assert.ok(await empty());
  assert.deepEqual(await exportPet(page,click),initial);
  await get("#coatFile").setInputFiles(image);
  await get("#coatPhoto").waitFor();
  assert.equal(await get("#coatZoom").inputValue(),"140");
  assert.equal(await preview(),untouched);
  await get("#coatPhoto").press("ArrowLeft");
  await get("#coatPhoto").press("Shift+ArrowUp");
  await page.waitForTimeout(100);
  assert.notEqual(await preview(),untouched);
  await click("#coatApply");await status(/Pelatge aplicat/);
  assert.ok(await empty());
  assert.equal(await get("#coatFile").inputValue(),"");
  assert.equal(await get("#hat").inputValue(),"corona");
  assert.ok(await get("#coatBadge").isVisible());
  const bytes=await exportPet(page,click);
  assert.equal(bytes.length,51326);
  assert.notEqual(crc(initial),crc(bytes));
  assert.equal(bytes.subarray(8,8+bytes[6]).toString(),"Lluna");
  assert.ok(!bytes.includes("ONLY_PRIVATE"));
  assert.equal(new Set(Array.from({length:16},(_,i)=>crc(bytes.subarray(80+702*(57+i),80+702*(58+i))))).size,16);
  await click("#keep");await click("#coatReset");
  assert.equal(await get("#hat").inputValue(),"corona");
  assert.equal(await get("#coatBadge").isVisible(),false);
  assert.notEqual(crc(await exportPet(page,click)),crc(bytes));
  await click("#shelf .row button:first-child");
  assert.equal(await get("#coatBadge").isVisible(),true);
  assert.deepEqual(await exportPet(page,click),bytes);
  await get("#wear").selectOption("capa");
  assert.ok(await get("#coatBadge").isVisible());
  await click("#adopt");await approve();
  await status(/ja viu/);
  assert.match(await get("#petOnWatch").textContent(),/Lluna/);
});

test("photo selection on the AP rejects malformed files and keeps the previous design intact",async t=>{
  const {page,click,get,status}=await workshop(t,"panell");
  await click("#petsTab");
  const initial=await get("#petName").inputValue();
  const valid=await coatSource(page,"image/png"),giant=Buffer.from(valid.buffer);
  giant.writeUInt32BE(50000,16);
  for(const [buffer,re] of [[giant,/megapíxels/],[Buffer.from("<svg onload='alert(1)'/>"),/JPEG/],
      [Buffer.from("ffd8ffe1ffff011f", "hex"),/JPEG/],[Buffer.alloc(20*1024*1024+1),/20 MiB/]]){
    await get("#coatFile").setInputFiles({...valid,buffer});
    await status(re);
    assert.ok(!await get("#coatPhoto").isVisible());
    assert.equal(await get("#petName").inputValue(),initial);
  }
  await get("#coatFile").setInputFiles(await coatSource(page,"image/png",true));
  await get("#coatPhoto").waitFor();
  assert.ok(await get("#coatApply").isDisabled());
  await click("#coatBack");
  for(const type of ["image/webp","image/png"]){
    await get("#coatFile").setInputFiles(await coatSource(page,type));
    await get("#coatPhoto").waitFor();
    await get("#coatShape").selectOption("gat");
    if(type==="image/png"){
      await get("#coatDetail").fill("0");
      await get("#coatHint").filter({hasText:"Només color"}).waitFor();
    }
    await click("#useCoat");await status(/Pelatge aplicat/);
    assert.equal(await get("#coatBadge").isVisible(),type!=="image/png");
  }
});

test("Casa · install, pin, verify consent, read, cancel, change, leave, unpin and uninstall",async t=>{
  const {page,get,click,status,screen,tap,approve}=await workshop(t,"casa");
  const config=()=>get("#installed").getByRole("button",{name:/Configura/}).click();
  const value=name=>page.locator('#screen[data-value="'+name+'"]').waitFor();
  const key=name=>page.keyboard.press("Arrow"+name);
  assert.match(await get("#catalog .row").first().textContent(),/Home Assistant/);
  const spoof=(await readFile(new URL("../../apps/casa.micaapp",import.meta.url),"utf8")).replace("|1|","|2|");
  await get("#appFile").setInputFiles({name:"nova.micaapp",mimeType:"text/plain",buffer:Buffer.from(spoof)});
  await status(/paquet original/);
  await click("#catalog .row:first-child button");await approve();await status(/Casa instal·lada/);
  await config();await get("#homeEditor").waitFor();
  assert.ok(await get("#homeServer").isHidden());
  assert.equal(await get("#homeTiles .homeTile").count(),4);
  assert.ok(await get("#homePin").isChecked());
  assert.ok(await get(".homeControl").nth(1).isHidden());
  await get(".homeID").nth(1).fill("script.some_script");await click("#homeSave");
  assert.match(await get("#homeError").textContent(),/entitat 2/);
  await get(".homeID").nth(1).fill("sensor.cuina");
  await get(".homeName").nth(1).fill("Menjador");await click("#homeSave");
  assert.match(await get("#homeError").textContent(),/diferents/);
  await get(".homeName").nth(1).fill("Cuina");
  await click("#homeSave");await approve(false);await status(/cancel·lat/);
  assert.ok(await get("#homeEditor").isVisible());
  await click("#homeSave");await approve();await status(/Casa desada/);
  await page.waitForFunction(()=>Number(document.querySelector("#screen").dataset.state)&256);
  await key("Left");await value("Menjador");
  await page.waitForTimeout(1300);
  await tap(233,342);await value("Wi-Fi");
  await tap(233,314);await value("off");
  await tap(233,342);await value("Confirma");
  await tap(146,337);await value("off");
  await tap(233,342);await value("Confirma");await page.waitForTimeout(550);
  await tap(320,337);await value("on");
  await tap(413,195);await value("21.7");
  await key("Right");await page.waitForFunction(()=>!document.querySelector("#screen").hasAttribute("data-app"));
  await config();
  await get("#homeEditor").waitFor();
  assert.equal(await get(".homeName").nth(1).inputValue(),"Cuina");
  await click("#homePin");await get(".homeTile .earlier").nth(1).click();
  await click("#homeSave");await approve();await status(/Obre-la des del menú/);
  await get("#installed").getByRole("button",{name:/Obre/}).click();
  await value("Cuina");
  await page.locator("#showFace").click();
  await page.locator("#tryStudio:not([inert])").waitFor();
  await click("#installed .danger");await approve();await status(/dades esborrades/);
  assert.equal(await screen.getAttribute("data-app"),null);
  assert.equal(await get("#capacity").textContent(),"0 / 8");
});

test("Casa · setup from the authenticated AP on a narrow phone, revoke from the simulator",async t=>{
  const {page,get,doc,click,status,approve}=await workshop(t,"panell",390);
  await panelTab(page,"start");
  await doc.locator("[data-action=catalogue]").click();
  await click("#shop-app");await get(".shopCard").filter({hasText:"Casa"}).click();
  await click("#shopInstall");await approve();await status(/Casa instal·lada/);
  await panelTab(page,"start");
  await doc.locator("[data-action=apps]").click();
  await get("#installed").getByRole("button",{name:/Configura/}).click();
  await get("#homeEditor").waitFor();
  for(let n=4;n<6;n++) {
    await click("#homeAdd");
    await get(".homeName").nth(n).fill("Ventilador "+n);
    await get(".homeID").nth(n).fill("fan.prova_"+n);
  }
  assert.ok(await get("#homeAdd").isDisabled());
  assert.ok(await get("#homeEditor").evaluate(view=>view.scrollWidth<=view.clientWidth+1));
  assert.equal(await get("#homeCount").textContent(),"6 / 6");
  await click("#homeSave");await approve();await status(/Casa desada/);
  // A widget move on a narrow panel must leave all six entities intact.
  await click("#arrangeTab");
  const casa=get('.deckRow[data-code="H"] .deckGrip');
  await casa.waitFor();await casa.evaluate(e=>e.scrollIntoView({block:"center"}));
  await casa.dragTo(get('.deckRow[data-code="0"]'),{targetPosition:{x:85,y:8}});
  await get('.deckRow:first-child[data-code="H"]').waitFor();
  await click("#arrangeSync");await approve();await status(/Inici sincronitzat i verificat/);
  await panelTab(page,"settings");
  assert.equal(await doc.locator("[name=name]").inputValue(),"Canvi pendent");
  assert.equal(await doc.locator("[name=face]").evaluate(e=>e.selectedIndex),0);
  await page.locator("#quit").click();await page.locator("#tryApps").click();
  const manager=page.locator("#tryStudio");
  await manager.locator("#installed").getByRole("button",{name:/Configura/}).click();
  await manager.locator("#homeEditor").waitFor();
  assert.equal(await manager.locator(".homeName").nth(5).inputValue(),"Ventilador 5");
  await manager.locator("#homeExit").click();
  assert.equal(await manager.locator(".homeID").count(),0);
  await manager.locator("#installed .danger").click();
  await manager.locator("#status").filter({hasText:/Confirma el canvi/}).waitFor();
  await page.waitForTimeout(770);
  await page.locator("#screen").scrollIntoViewIfNeeded();
  const rect=await page.locator("#screen").boundingBox();
  await page.mouse.click(rect.x+315*rect.width/466,rect.y+338*rect.height/466);
  await manager.locator("#status").filter({hasText:/dades esborrades/}).waitFor();
});

test("Casa · direct camera demo, fresh frames, fit and fill, stop, snapshots, edit and disconnect",async t=>{
  const {page,screen,get,click,tap,status,approve}=await workshop(t,"camera");
  const value=name=>page.locator('#screen[data-value="'+name+'"]').waitFor();
  const stamp=async()=>Number(await screen.getAttribute("data-frame"));
  const start=async mode=>{
    await tap(233,341);await value("Wi-Fi");assert.equal(await stamp(),0);
    await tap(233,314);await value(mode);
  };
  await value("Entrada");
  await page.waitForTimeout(1250);
  assert.equal(await get("#capacity").textContent(),"1 / 8");
  assert.match(await page.locator("#studioTip").textContent(),/Càmera de mostra/);
  const bytes=new TextEncoder().encode("MHA1\n1\n1\nmica.invalid\n443\n4\ncamera.entrada\nEntrada\n0\ncamera.pati\nPati\n2\nlight.menjador\nMenjador\n1\nsensor.cuina\nCuina\n0\neyJhbGciOi.IsolatedTestOnly.abcdefgh1234567890\n");
  assert.ok((await get("#installed").textContent()).includes(bytes.length+" B"));
  assert.equal(await stamp(),0);
  await start("MJPEG");
  await page.waitForFunction(()=>Number(document.querySelector("#screen").dataset.frame)>=4);
  const corner=()=>screen.evaluate(c=>[...c.getContext('2d').getImageData(233,76,1,1).data].slice(0,3));
  assert.deepEqual(await corner(),[0,0,0]);
  await tap(233,220);
  await page.waitForFunction(()=>document.querySelector("#screen").getContext("2d").getImageData(233,76,1,1).data[0]>35);
  await tap(233,410);await value("Entrada");assert.equal(await stamp(),0);
  await page.keyboard.press("ArrowLeft");await value("Pati");
  await start("Captures");
  await page.waitForTimeout(1030);assert.equal(await stamp(),1);
  await page.waitForFunction(()=>Number(document.querySelector("#screen").dataset.frame)>=2);
  await page.keyboard.press("ArrowRight");await value("Pati");assert.equal(await stamp(),0);
  await page.locator("#showFace").click();await page.locator("#tryStudio:not([inert])").waitFor();
  await get("#installed").getByRole("button",{name:/Configura/}).click();
  await get("#homeEditor").waitFor();
  for(let i=0;i<2;i++){
    assert.ok(await get(".homeControl").nth(i).isHidden());
    assert.equal(await get(".homeStill").nth(i).isChecked(),!!i);
  }
  assert.ok(await get(".homeStill").nth(2).isHidden());
  await get(".homeStill").nth(0).check();
  await get(".homeID").nth(1).fill("light.pati");
  assert.ok(await get(".homeStill").nth(1).isHidden());
  assert.equal(await get(".homeControl").nth(1).isChecked(),false);
  await click("#homeSave");await approve();await status(/Casa desada/);
  await page.waitForFunction(()=>Number(document.querySelector("#screen").dataset.state)&256);
  await page.keyboard.press("ArrowLeft");await value("Entrada");await page.waitForTimeout(1300);
  await start("Captures");
  await page.locator("#showFace").click();await page.locator("#tryStudio:not([inert])").waitFor();
  assert.equal(await stamp(),0);
});
for(const panel of [false,true])test("Optional Pomodoro and Tasques · "+(panel?"PIN panel":"offline demo")+", install, separate widgets and local edits",async t=>{
  const {get,click,status,approve,screen,page,host,doc}=await workshop(t,panel?"panell":"tasques",panel?382:1280);
  const route=async key=>{
    await panelTab(page,"start");
    await doc.locator("[data-action="+key+"]").click();
  };
  if(panel)await route("apps");
  await click("#appsTab");
  const install=async title=>{
    if(panel){
      await route("catalogue");await click("#shop-app");
      await get(".shopCard").filter({hasText:title}).click();
      await click("#shopInstall");
    }else await click('[aria-label="Instal·la · '+title+'"]');
    await approve();await status(/App instal·lada/);
    if(panel)await route("apps");
  };
  if(!panel)assert.equal(await get("#catalog .row").first().locator("b").textContent(),"Tasques");
  await click("#arrangeTab");await click("#arrangeAdd");await click("#arrangeWidgets");
  assert.equal(await get('.deckChoice[data-code="P"],.deckChoice[data-code="T"]').count(),0);
  await click("#appsTab");
  await install("Tasques");
  await click('[aria-label="Gestiona · Tasques"]');
  await get("#taskEditor").waitFor();
  assert.equal(await get("#taskDav").isVisible(),false);
  assert.equal(await get("#taskOffline").isVisible(),true);
  assert.equal(await get("#taskEditor").evaluate(n=>n.scrollWidth<=n.clientWidth+1),true);
  const title=get("#taskTitle");
  await title.fill("🌬");await click("#taskAdd");await status(/títol/);
  await title.fill("Cita amb en Pep");await get("#taskPriority").selectOption("1");await click("#taskAdd");
  await title.fill("Cafè | <u>½</u>");await click("#taskAdd");await status(/títol/);
  await title.fill("Cafè | <u>hola</u>");await click("#taskAdd");
  assert.equal(await get("#taskRows u").count(),0);
  await click("#taskExit");await status(/Desa els canvis/);await click("#taskSave");await status(/desada i verificada/);
  await click('[aria-label="Completa · Cita amb en Pep"]');await click("#taskSave");await status(/desada i verificada/);
  await click("#taskDone");assert.match(await get("#taskRows").textContent(),/Cita amb en Pep/);
  await click("#taskReload");await status(/Llista actualitzada/);assert.equal(await get("#taskDone").textContent(),"Fetes · 1");
  await click("#taskPending");await click("#taskWidget");
  await get('#arrangeList [data-code="T"]').waitFor();await click("#arrangeSync");
  if(panel)await approve();
  await status(/Inici sincronitzat/);await click("#appsTab");await install("Pomodoro");
  await click('[aria-label="Giny a l’inici · Pomodoro"]');await get('#arrangeList [data-code="P"]').waitFor();
  await click("#arrangeSync");if(panel)await approve();
  await status(/Inici sincronitzat/);
  await page.waitForTimeout(540);
  const codes=()=>get("#arrangeList .deckRow").evaluateAll(rs=>rs.map(r=>r.dataset.code).join(""));
  assert.equal(await codes(),"0PT123");
  await get('[data-code="P"] .deckHide').click();
  await click("#arrangeSync");if(panel)await approve();
  await status(/Inici sincronitzat/);assert.equal(await codes(),"0T123");
  await click("#appsTab");assert.equal(await get('[aria-label="Desinstal·la · Pomodoro"]').count(),1);
  await click('[aria-label="Desinstal·la · Tasques"]');await approve();await status(/App desinstal·lada/);
  await click("#arrangeTab");await get("#arrange:not([inert])").waitFor();assert.equal(await codes(),"0123");
  assert(await host.isVisible());assert(await screen.count());
});
