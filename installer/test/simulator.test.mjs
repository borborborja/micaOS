import assert from "node:assert/strict";
import { after, before, test } from "node:test";
import { chromium } from "playwright-core";

const url = new URL("../../build/Prova-micaOS.html",import.meta.url);
let browser;
before(async()=>{browser=await chromium.launch({executablePath:process.env.CHROME_BIN})});
after(async()=>{await browser?.close()});

async function demo(t,width=1280,height=840,mobile=false) {
  const page=await browser.newPage({viewport:{width,height},hasTouch:mobile,isMobile:mobile,offline:true});
  page.setDefaultTimeout(4500);
  const errors=[];
  page.on("pageerror",err=>errors.push(err.message));
  page.on("request",r=>{if(!r.url().startsWith("file:"))errors.push(r.url().slice(0,40))});
  t.after(async()=>{await page.close();assert.deepEqual(errors,[])});
  await page.goto(url.href);
  const canvas=page.locator("canvas");
  const read=async()=>Number(await canvas.getAttribute("data-state"));
  const wait=async(mask,bits=mask)=>{
    try{
      await page.waitForFunction(([m,b])=>(Number(document.querySelector("canvas").dataset.state)&m)===b,[mask,bits]);
    }catch(err){
      assert.fail("state 0x"+(await read()).toString(16)+" mask 0x"+mask.toString(16)+" expected 0x"+bits.toString(16));
    }
  };
  const rect=()=>canvas.boundingBox();
  const finger=async(x,y,release=false)=>{
    const b=await rect();
    await page.mouse.move(b.x+x*b.width/466,b.y+y*b.height/466);
    await page.mouse.down();
    if(release)await page.mouse.up();
  };
  const go=async(n)=>page.locator('[data-route="'+n+'"]').click();
  await wait(256);
  return {page,canvas,read,wait,go,rect,finger};
}
const pause=ms=>new Promise(r=>setTimeout(r,ms));
test("offline watch code renders at native dimensions, supports keyboard and customization",async t=>{
  const {page,canvas,wait}=await demo(t);
  await wait(0xff,132);
  const checksum=()=>canvas.evaluate(c=>{
    const f=c.getContext("2d").getImageData(0,0,466,466).data;
    return f.reduce((n,x,i)=>n+(i%4!==3 && x>80),0);
  });
  assert.ok(await checksum()>5000);
  await page.locator("#name").fill("Som-hi!");
  await page.locator("#name").fill("Mica 🌴");
  assert.ok(await page.locator("#badname").isVisible());
  await page.locator("#name").fill("Llívia");
  assert.ok(await page.locator("#badname").isHidden());
  await page.locator(".colors button").nth(4).click();
  await wait(56,32);
  await page.selectOption("#pixel",{index:0});
  await wait(4,0);
  await page.selectOption("#lang",{index:3});
  await wait(192,192);
  await page.selectOption("#dial",{index:2});
  await wait(3,2);
  await canvas.focus();
  await page.keyboard.press("ArrowLeft");
  await wait(3,3);
  assert.equal(await page.locator("#dial").inputValue(),"Matriu");
  await page.locator("#reset").click();
  await wait(0x1ff,388);
  assert.equal(await page.locator("#name").inputValue(),"Mica");
});
test("real touch recognizer handles swipes, presses, speech and cancel",async t=>{
  const {page,rect,finger,go,wait}=await demo(t);
  const b=await rect();
  await finger(378,237);
  for(let i=0;i<10;i++){
    await page.mouse.move(b.x+(345-31*i)*b.width/466,b.y+237*b.height/466);
    await pause(18);
  }
  await page.mouse.up();
  await wait(3,1);
  await page.selectOption("#dial",{index:0});
  await wait(3,0);
  await finger(233,224,true);
  await wait(31<<20,3<<20);
  await finger(233,365,true);
  await wait(1024);
  await pause(480);
  await finger(233,162);
  await wait(1<<16);
  await pause(200);
  await page.mouse.up();
  await wait(1<<17);
  await finger(166,381,true);
  await wait(1<<26);
  await finger(340,368,true);
  await wait(1<<27);
  await finger(233,367,true);
  await wait(1<<26,0);
  await go(20);
  await wait(256|(3<<16),256);
  await go(32);
  await wait(1<<25);
});
test("buttons, double click, locking, sleep, simulated note, launcher, game",async t=>{
  const {page,go,wait,finger}=await demo(t);
  await go(33);
  await wait(7<<13,2<<13);
  await finger(233,227,true);
  await wait(7<<13,0);
  await page.click("#pwr");
  await wait(4096);
  await page.click("#pwr",{delay:820});
  await wait(4096,0);
  await page.dblclick("#boot",{delay:32});
  await wait(1024);
  await pause(500);
  await page.click("#boot",{delay:200});
  await wait(1<<17);
  await go(1);
  await wait(2048);
  await pause(550);
  await finger(233,316,true);
  await wait(1<<18);
  await finger(233,189,true);
  await page.click("#pwr");
  await wait(1<<18,0);
  await go(21);
  await wait(512);
  await go(7);
  await wait(0xf00,0);
  await go(20);
  await wait(256);
});
test("voice reminder demo requires explicit consent, honours snooze and stop",async t=>{
  const {page,go,wait,finger}=await demo(t);
  const offer=1<<29,ring=1<<30,pending=1<<31;
  await go(41);
  await wait(offer);
  await pause(510);
  await finger(233,390,true);
  await wait(offer|pending|ring,0);
  await go(41);
  await wait(offer);
  await pause(470);
  await finger(233,323,true);
  await wait(offer|pending,pending);
  assert.equal(await page.textContent("#reminder"),"Ves a l’avís");
  await go(41);
  await wait(ring);
  await pause(460);
  await finger(233,284,true);
  await wait(ring|pending,pending);
  await go(41);
  await wait(ring);
  await pause(460);
  await finger(233,357,true);
  await wait(ring|pending,0);
});
for(const width of [320,390,820,910,1440])test("responsive and touchable at "+width+"px",async t=>{
  const {page,rect,wait}=await demo(t,width,width===320?640:860,true);
  assert.equal(await page.evaluate(()=>document.documentElement.scrollWidth),width);
  const b=await rect();
  assert.ok(b.x>=0 && b.x+b.width<=width && b.width>=225 && Math.abs(b.width-b.height)<1);
  await page.touchscreen.tap(b.x+b.width/2,b.y+b.height*.78);
  await wait(1024);
});

test("temporary network and portal share settings and notes with the WASM watch offline",async t=>{
  const {page,canvas,go,wait,finger}=await demo(t);
  const stage=n=>page.locator('#ap[data-step="'+n+'"]').waitFor({state:"visible"});
  await go(6);await stage(1);await pause(400);
  await finger(233,303,true);await stage(2);
  await finger(233,185,true);await stage(3);
  await page.locator('#ap[data-step="3"]').waitFor();
  const frame=page.frameLocator("#preview");
  const pin=(await canvas.getAttribute("aria-label")).match(/\d{6}/)[0];
  await frame.locator("#pin").fill(pin);
  await frame.locator("#login button").click();
  await frame.locator("#panel").waitFor();
  assert.ok(await frame.locator("#bridge").isDisabled());
  assert.ok(await frame.locator("[name=password]").isDisabled());
  await frame.locator("[name=name]").fill("Corall");
  await frame.locator("[name=color]").selectOption({index:3});
  await frame.locator("[name=face]").selectOption({index:2});
  await frame.locator("#save").click();
  await frame.getByText(/Ajustos desats/).waitFor();
  await frame.locator("[data-tab=notes]").click();
  assert.equal(await frame.locator(".note").count(),1);
  const [download]=await Promise.all([page.waitForEvent("download"),frame.getByText("OGG",{exact:true}).click()]);
  assert.equal(download.suggestedFilename(),"R1.ogg");
  assert.equal(await download.failure(),null);
  page.once("dialog",d=>d.accept());
  await frame.locator(".note .danger").click();
  await frame.locator(".note").waitFor({state:"detached"});
  await frame.locator("[data-tab=system]").click();
  assert.ok(await frame.locator("#package").isDisabled());
  await frame.locator("#update").click();await stage(4);
  await finger(148,337,true);await stage(3);
  assert.match(await frame.locator("#digest").innerText(),/cancel·lada/);
  await frame.locator("#update").click();await stage(4);
  await finger(318,337,true);await stage(3);
  assert.match(await frame.locator("#digest").innerText(),/simulada/);
  await page.locator("#quit").click();
  await wait(0x1ff,0x19e);
  assert.equal(await page.locator("#name").inputValue(),"Corall");
  await go(6);await stage(2);await page.locator("#proceed").click();await stage(3);
  assert.notEqual((await canvas.getAttribute("aria-label")).match(/\d{6}/)[0],pin);
  await frame.locator("#pin").fill(pin);await frame.locator("#login button").click();
  await frame.getByText("PIN incorrecte").waitFor();
});
test("closed portal can reopen after five failed pins on narrow touch displays",async t=>{
  const {page,canvas,go}=await demo(t,320,640,true);
  await go(6);
  for(const s of [1,2])await page.locator('#ap[data-step="'+s+'"] #proceed').click();
  await page.locator('#ap[data-step="3"]').waitFor();
  const frame=page.frameLocator("#preview");
  const pin=(await canvas.getAttribute("aria-label")).match(/\d{6}/)[0];
  for(let n=0;n<5;n++){
    await frame.locator("#pin").fill(pin==="000000"?"000001":"000000");
    await frame.locator("#login button").click();
    if(n<4){
      await frame.locator("#login button:enabled").waitFor();
      assert.equal(await frame.locator("#pin").inputValue(),"");
    }
  }
  await page.locator('#ap[data-step="5"] #proceed').click();
  await page.locator('#ap[data-step="2"] #proceed').click();
  await page.locator('#ap[data-step="3"]').waitFor();
  const next=(await canvas.getAttribute("aria-label")).match(/\d{6}/)[0];
  assert.notEqual(next,pin);
  await frame.locator("#pin").fill(next);
  await frame.locator("#login button").click();await frame.locator("#panel").waitFor();
  for(const doc of [page,frame])assert.ok(await doc.locator("body").evaluate(b=>b.scrollWidth<=b.ownerDocument.documentElement.clientWidth));
});

test("phone demo pairs, keeps two events in sync, revokes and declines a call from the watch",async t=>{
  const {page,canvas,go,wait,finger}=await demo(t);
  await go(42);
  await page.locator('#pocket[data-mode="2"]').waitFor();
  const pin=(await canvas.getAttribute("aria-label")).match(/\d{6}/)[0];
  const submit=async s=>{await page.locator("#pairCode").fill(s);await page.locator("#bond button").click()};
  await submit("000000");
  assert.match(await page.locator("#phoneReport").innerText(),/no coincideix/);
  await submit(pin);
  await page.locator('#pocket[data-mode="3"]').waitFor();
  await pause(450);
  assert.ok(!await page.locator("#auto").isChecked());
  await page.locator("#work").check();
  await page.locator("#location").check();
  await page.locator("#auto").check();
  await pause(910);
  assert.match(await page.locator("#phoneReport").innerText(),/sincronitzat una cita/);
  const old=await page.locator("#workAt").textContent();
  const time=async()=>canvas.evaluate(c=>c.getContext("2d").getImageData(68,88,330,32).data.reduce((a,x,i)=>a+(i%4===0?x:0),0));
  const sum=await time();
  await page.locator("#move").click();
  await pause(920);
  assert.notEqual(await page.locator("#workAt").textContent(),old);
  assert.notEqual(await time(),sum);
  await page.locator("#home").check();
  assert.match(await page.locator("#phoneReport").innerText(),/Dues cites/);
  await page.locator("#home").uncheck();await page.locator("#work").uncheck();
  assert.match(await page.locator("#phoneReport").innerText(),/retirada/);
  await pause(700);
  await page.locator("#sendText").click();
  await wait(1<<25);await wait(256);
  await page.locator("#details").check();
  await page.locator("#sendCall").click();
  await pause(900);await finger(233,372,true);
  await wait(1<<25,0);
  assert.match(await page.locator("#phoneReport").innerText(),/rebutjada/);
  await page.locator("#byePhone").click();
  await page.locator('#pocket[data-mode="0"]').waitFor();
  await page.locator("#backHome").click();await wait(256);
});
test("phone pairing and mobile controls stay within 320px",async t=>{
  const {page,canvas,go}=await demo(t,320,640,true);
  await go(42);await page.locator("#bond").waitFor();
  const pin=(await canvas.getAttribute("aria-label")).match(/\d{6}/)[0];
  await page.locator("#pairCode").fill(pin);
  await page.locator("#bond button").tap();await page.locator("#linked").waitFor();
  assert.ok(await page.locator("body").evaluate(b=>b.scrollWidth<=b.ownerDocument.documentElement.clientWidth));
});

test("appointment cue opens the event, rescheduling withdraws it, calendar opt-out removes the copy",async t=>{
  const {page,canvas,go,wait,finger}=await demo(t,1280,920);
  await go(42);
  await page.locator('#pocket[data-mode="2"]').waitFor();
  const pin=(await canvas.getAttribute("aria-label")).match(/\d{6}/)[0];
  await page.fill("#pairCode",pin);await page.click("#bond button");
  await page.locator('#pocket[data-mode="3"]').waitFor();
  await page.check("#work");await page.check("#location");await page.check("#lead");await page.check("#auto");
  await pause(750);await page.click("#advanceCue");await wait((1<<25)|256);
  assert.match(await page.locator("#phoneReport").innerText(),/Toca l’avís/);
  await pause(650);await finger(233,364,true);await wait(256,0);
  await pause(650);
  const old=await page.locator("#workAt").textContent();
  await page.click("#move");await wait(1<<25,0);
  assert.notEqual(await page.locator("#workAt").textContent(),old);
  await pause(750);await page.click("#advanceCue");await wait((1<<25)|256);
  await page.uncheck("#work");await wait(1<<25,0);
  assert.ok(await page.locator("#advanceCue").isHidden());
});

test("finish on the phone closes the temporary hotspot and the watch can switch to Bluetooth",async t=>{
  const {page,canvas,go,finger}=await demo(t,390,840,true);
  await go(6);
  for(const s of [1,2])await page.locator('#ap[data-step="'+s+'"] #proceed').click();
  await page.locator('#ap[data-step="3"]').waitFor();
  const frame=page.frameLocator("#preview");
  await frame.locator("#pin").fill((await canvas.getAttribute("aria-label")).match(/\d{6}/)[0]);
  await frame.locator("#login button").click();
  await frame.locator("#scan").click();
  await frame.locator("#networks").selectOption({index:1});
  await frame.locator("#save").click();await frame.getByText(/Ajustos desats/).waitFor();
  page.once("dialog",d=>d.accept());await frame.locator("#finish").click();
  await page.locator('#ap[data-step="5"]').waitFor();await pause(450);
  assert.ok(await page.locator("#mockBrowser").isHidden());
  await canvas.scrollIntoViewIfNeeded();
  await finger(233,348,true);await page.locator("#ap").waitFor({state:"hidden"});
});
