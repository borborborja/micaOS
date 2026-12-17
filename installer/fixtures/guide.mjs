// Produce guide illustrations from real interactions on the current builds.
// No personal accounts, device access, remote resources or rendered mockups.
import {strict as assert} from "node:assert";
import {mkdir} from "node:fs/promises";
import {join} from "node:path";
import {pathToFileURL} from "node:url";
import {chromium} from "playwright-core";
import {laboratory,root} from "./live.mjs";

const output=join(root,"build","previews","guide");
await mkdir(output,{recursive:true});
const viewport={width:1360,height:940};
async function capture(p,name){
  await p.evaluate(()=>{window.scrollTo(0,0);document.activeElement?.blur()});
  await p.mouse.move(2,2);
  await p.waitForTimeout(380);
  assert(await p.evaluate(()=>innerWidth>=document.documentElement.scrollWidth));
  assert.equal(await p.locator("#bezel canvas:visible").count(),1,name);
  await p.screenshot({path:join(output,name+".png"),animations:"disabled"});
  console.log(name);
}
await laboratory(async({page:p,tab})=>{
  await p.waitForTimeout(780);
  await capture(p,"mica-web");
  await p.click("#arrangeHome");
  await p.locator("#arrangeEditor").waitFor();
  await p.click("#arrangeAdd");
  await p.click('.deckChoice[data-code="D"]');await p.click('.deckChoice[data-code="W"]');
  await p.click("#arrangeAdd");
  await p.setViewportSize({...viewport,height:1250});
  await p.evaluate(()=>window.scrollTo(0,0));
  await p.waitForTimeout(380);
  const from=await p.locator('.deckRow[data-code="D"] .deckGrip').boundingBox();
  const to=await p.locator('.deckRow[data-code="1"]').boundingBox();
  await p.mouse.move(from.x+from.width/2,from.y+from.height/2);await p.mouse.down();
  await p.mouse.move(to.x+to.width*.58,to.y+8,{steps:10});
  await p.locator('.deckRow[data-code="1"].deckBefore').waitFor();
  await p.screenshot({path:join(output,"ordena-inici.png"),animations:"disabled"});
  await p.mouse.up();
  await p.click("#arrangeUndo");await tab("start");await p.setViewportSize(viewport);
  await p.click("#tryDesigns");
  await p.locator("#studio [data-design=marea]").click();
  await p.locator("#bezel #designPreview").waitFor();
  await capture(p,"mica-taller");
  await tab("start");await p.click("#manageAgenda");
  await p.fill("#eventTitle","Reunió de redacció");
  await p.fill("#eventPlace","Biblioteca");await p.click("#dayAdd");
  await p.locator("#nowTitle").filter({hasText:"Reunió de redacció"}).waitFor({state:"attached"});
  await tab("start");await p.click("#nowCard");await p.waitForTimeout(700);
  await capture(p,"mica-avui");
},{viewport});
const browser=await chromium.launch({executablePath:process.env.CHROME_BIN});
const p=await browser.newPage({offline:true,viewport});
const errors=[];
p.setDefaultTimeout(9200);
p.on("pageerror",e=>errors.push(e.message));
p.on("request",r=>{if(!/^(?:file|blob|data):/.test(r.url()))errors.push(r.url().slice(0,40))});
const shot=name=>capture(p,name);
const screen=p.locator("#screen"),box=p.locator("#tryStudio"),get=s=>box.locator(s);
async function open(hash){
  await p.goto("about:blank");
  await p.goto(pathToFileURL(join(root,"build","Prova-micaOS.html")).href+"#"+hash);
  await p.waitForSelector("#screen[data-state]");await p.waitForTimeout(740);
}
async function tap(x,y){
  const b=await screen.boundingBox();
  await p.mouse.click(b.x+x*b.width/466,b.y+y*b.height/466,{delay:75});
  await p.waitForTimeout(180);
}
async function approve(){
  await p.locator('#screen[data-app="-2"]').waitFor();await p.waitForTimeout(760);await tap(315,338);
  await p.locator('#screen[data-app="-2"]').waitFor({state:"detached"});
}
const pin=async()=>(await screen.getAttribute("aria-label")).match(/\d{6}/)[0];
async function phone(){
  await open("pocket");await p.waitForSelector('#pocket[data-mode="2"]');
  await p.fill("#pairCode",await pin());await p.click("#bond button");
  await p.waitForSelector('#pocket[data-mode="3"]');
}
try{
  await p.setViewportSize({width:390,height:844});
  await open("ordena");await get("#arrangeEditor").waitFor();
  await get("#arrangeAdd").click();await get('.deckChoice[data-code="D"]').click();
  await get("#arrangeFaces").click();await get('.deckChoice[data-code="8"]').click();
  await get("#arrangeAdd").click();await get('.deckRow[data-code="8"] .deckPage').click();
  await get("#arrangeTab").evaluate(e=>e.scrollIntoView({block:"start"}));
  await p.waitForTimeout(330);await p.mouse.move(2,2);
  await p.screenshot({path:join(output,"ordena-mobil.png"),animations:"disabled"});
  await p.setViewportSize(viewport);
  await open("mascotes");
  await get("#petsSaved").click();await get("#samples .row").nth(1).locator("button").click();
  await get("#quickSend").click();await approve();
  await get("#status").filter({hasText:/ja viu al rellotge/}).waitFor();await p.waitForTimeout(420);
  await shot("troc-result");
  await open("apps");
  await get("#catalog .row:first-child button").click();await approve();
  await get("#installed button:first-child").click();
  await p.locator('#screen[data-value="0 / 8"]').waitFor();await p.waitForTimeout(480);
  for(let i=0;i<5;i++)await tap(233,264);
  await p.locator('#screen[data-value="5 / 8"]').waitFor();await shot("taller-compta");
  await open("camera");await p.waitForTimeout(600);
  await tap(233,341);await p.locator('#screen[data-value="Wi-Fi"]').waitFor();
  await tap(233,314);await p.waitForFunction(()=>Number(document.querySelector("#screen").dataset.frame)>4);
  await shot("camera-demo");
  await phone();
  for(const key of ["work","location","lead","auto"])await p.check("#"+key);
  await p.waitForTimeout(750);await p.click("#advanceCue");
  await p.locator("#phoneReport").filter({hasText:/Toca l’avís/}).waitFor();
  await shot("demo-cue");
  await phone();
  await p.click("#showAlarms");await p.click("#armBoth");
  await p.locator("#wakePrompt").filter({hasText:"455740"}).waitFor();
  await p.waitForTimeout(740);await tap(315,338);
  await p.click("#wakeOnce");await p.click("#wakeJump");await p.locator("#wakeRing").waitFor();
  await shot("alarmes");
  await open("panell");const frame=p.frameLocator("#preview");
  for(const n of [1,2])await p.click('#ap[data-step="'+n+'"] #proceed');
  await frame.locator("#pin").waitFor();await shot("demo-portal");
  await frame.locator("#pin").fill(await pin());await frame.locator("#login button").click();
  await frame.locator("#panel").waitFor();
  if(!await frame.locator("#change").isChecked())await frame.locator("#change").check();
  await frame.locator("[name=ssid]").fill("Xarxa de mostra");
  await frame.locator("#save").click();await frame.getByText(/Ajustos desats/).waitFor();
  await frame.locator("#wifi").scrollIntoViewIfNeeded();await shot("demo-wifi-done");
  await frame.locator("[data-tab=notes]").click();await frame.locator(".note button").first().click();
  await frame.locator("#audio").waitFor();await shot("demo-listen");
  assert.deepEqual(errors,[]);
}catch(e){
  await p.screenshot({path:join(output,"failure.png")});
  throw e;
}finally{await browser.close()}
