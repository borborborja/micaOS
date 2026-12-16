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
