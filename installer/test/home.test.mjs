import {strict as assert} from "node:assert";
import {test} from "node:test";
import {readFile} from "node:fs/promises";
import create from "../../simulator/runtime.js";
import {laboratory} from "../fixtures/live.mjs";
import buttons from "../../sdk/buttons.js";

const epoch=Date.UTC(2026,11,18,11,18)/1000;
const build=path=>new URL("../../build/"+path,import.meta.url);
async function watch(live){
  const g=await create(await readFile(build("simulator/"+(live?"web":"mica")+".wasm")),epoch);
  const tick=ms=>{while(ms>100){g.render(100);ms-=100}g.render(ms)};
  const tap=(x,y,n=70)=>{g.pointer(x,y,1);tick(n);g.pointer(x,y,0);tick(210)};
  const visit=page=>{g.action(page);tick(1040)};
  const text=ptr=>Buffer.from(g.memory.buffer,ptr,21).toString().split("\0")[0];
  const order=()=>text(g.homePreview()),code=()=>String.fromCharCode((g.homeState()>>8)&255);
  const mode=()=>g.homeState()&255;
  const stored=()=>{g.getSettings();return text(g.homeOrder())};
  const restore=(layout,face=0)=>{
    const fields=new Int32Array(g.memory.buffer,g.getSettings(),22);
    fields[2]=face;
    const raw=Buffer.from(g.memory.buffer,g.homeOrder(),21);
    raw.fill(0);raw.write(layout);
    const ok=(g.demoRestore||g.applySettings)(epoch);
    tick(80);return ok;
  };
  tick(500);
  return {g,tap,tick,visit,order,stored,restore,mode,code};
}

for(const live of [false,true]){
  const title=live?"Mica Web":"File";
  test(title+" · home editor, both directions, no accidental voice or capture, save and cancel",async()=>{
    const {g,tap,tick,visit,order,stored,mode,code}=await watch(live);
    assert.equal(order(),"0123");assert.equal(stored(),"");
    tap(233,216,560);assert.equal(mode(),0);
    tap(233,216,1100);tick(560);
    assert.equal(mode(),1);assert.equal(code(),"0");
    tap(233,340);assert.equal(mode(),4);tap(383,198);assert.equal(code(),"W");
    tap(311,364);assert.equal(order(),"0W123");assert.equal(stored(),"");
    tap(148,274);assert.equal(mode(),2);visit(34);assert.equal(order(),"01W23");
    tap(311,370);tap(233,340);tap(155,102);assert.equal(mode(),3);
    assert.equal(code(),"8");tap(383,198);assert.equal(code(),"9");
    tap(311,364);assert.equal(order(),"01W923");
    tap(299,404);tick(820);assert.equal(stored(),"01W923");
    assert.equal(mode(),0);assert.equal(g.dial(),9);
    visit(35);assert.equal(code(),"W");assert.equal(g.dial(),9);assert.ok(g.state()&256);
    visit(35);assert.equal(code(),"1");assert.equal(g.dial(),1);
    visit(34);assert.equal(code(),"W");
    tap(233,232,990);tick(600);assert.equal(mode(),1);assert.equal(code(),"W");
    tap(318,274);assert.equal(order(),"01923");
    tap(167,404);tick(760);assert.equal(stored(),"01W923");assert.equal(code(),"W");
    visit(47);tap(318,274);tap(299,404);tick(820);
    assert.equal(stored(),"01923");assert.equal(code(),"9");
    assert.equal(g.noteState(),0);assert.ok(!(g.state()&1024));
  });
  test(title+" · visible clock required, uninstalled slots, passive widgets, swipe routing and privacy",async()=>{
    const {g,tap,tick,visit,order,stored,restore,mode,code}=await watch(live);
    assert.equal(restore("0DWALRBV"),1);
    for(const bad of ["D","0W0","0v","4W0","4","0P","T0","0DWALRBV0","01\n","0123456789DWALRBVH!"]){
      assert.equal(restore(bad),0,bad);assert.equal(stored(),"0DWALRBV");
    }
    visit(47);tap(318,274);assert.equal(order(),"0DWALRBV");
    tap(167,404);tick(920);
    for(const id of "DWALRBV"){
      visit(34);assert.equal(code(),id);assert.equal(g.noteState(),0);
      assert.equal(g.dayPage(),-1);assert.equal(g.panelPage(),0);
      assert.ok(g.state()&256);assert.ok(!(g.state()&1024));
    }
    visit(46);assert.equal(g.panelPage(),1);visit(37);
    assert.equal(code(),"V");
    tap(233,46);assert.equal(code(),"0");
    visit(34);tap(233,371);tick(780);assert.equal(g.dayPage(),0);
    visit(20);assert.equal(code(),"0");
    visit(47);tap(148,274);tap(318,292);assert.equal(order(),"D0WALRBV");
    g.key(1,1);tick(1300);
    assert.ok(g.state()&4096);assert.equal(mode(),0);assert.equal(order(),"");
    assert.equal(stored(),"0DWALRBV");
    visit(47);assert.equal(mode(),0);
  });
}
test("Home order grammar · optional faces use one digit, distinct from Studio slots",()=>{
  for(const good of ["","0","DW9","0123456789DWALRBVH","0123456789DWALRBVHPT"])assert.ok(buttons.validPages(good));
  for(const bad of [false,null,0,"DWW","DD0","0\n","0!","DW","0 ","\0"])assert.ok(!buttons.validPages(bad));
  for(let id=0;id<10;id++)assert.equal(buttons.customFace(id),[4,5,6,7].includes(id));
});
test("Chrome · one home editor on phone and desktop, long hold, shortcut, signed-in profile and restart",async()=>{
  await laboratory(async({page,tab,tap,screen,browser,errors})=>{
    const agree=async(p,id,pages,code)=>p.waitForSelector('#screen[data-editor="'+id+'"][data-pages="'+pages+'"][data-current="'+code+'"]');
    await agree(page,0,"0123","0");
    assert.equal(await page.locator("#bezel canvas:visible").count(),1);
    await page.click("#editHome");await agree(page,1,"0123","0");await page.waitForTimeout(740);
    await screen("rc9-editor");
    await tap(233,340);await agree(page,4,"0123","D");
    await tap(311,364);await agree(page,1,"0D123","D");
    await tap(148,274);await tap(318,292);await agree(page,2,"01D23","D");
    await tap(311,370);await tap(299,404);await agree(page,0,"01D23","D");
    await page.locator("#view").filter({hasText:"Giny · Avui"}).waitFor();
    await tap(233,47);await agree(page,0,"01D23","0");
    await tap(233,215,1200);await agree(page,1,"01D23","0");await page.waitForTimeout(740);
    await tap(233,340);await tap(155,102);await tap(311,364);
    await agree(page,1,"081D23","8");await tap(299,404);await agree(page,0,"081D23","8");
    await tab("settings");assert.equal(await page.locator("#face").evaluate(e=>e.selectedOptions[0].textContent),"Brisa");
    await tab("profile");const secret="Prova del rellotge";
    await page.fill("#phrase",secret);await page.fill("#repeat",secret);await page.click("#persist");
    await page.locator("#profileReport").filter({hasText:"desat al Mac"}).waitFor();
    await page.click("#lock");await page.locator("#welcomeBack").waitFor();
    await agree(page,0,"0123","0");
    await page.click("#welcomeBack");await page.fill("#phrase",secret);await page.click("#persist");
    await agree(page,0,"081D23","8");
    await page.click("#restart");await agree(page,0,"081D23","8");
    const file=await browser.newPage({offline:true,viewport:{width:360,height:800},hasTouch:true,isMobile:true});
    file.setDefaultTimeout(7500);file.on("pageerror",err=>errors.push(err.message));
    file.on("request",r=>{if(!/^(?:file|blob|data):/.test(r.url()))errors.push(r.url().slice(0,40))});
    await file.goto(build("Prova-micaOS.html#inici").href);
    await agree(file,1,"0123","0");await file.waitForTimeout(760);
    assert.equal(await file.locator("#bezel canvas:visible").count(),1);
    assert.ok(await file.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
    const touch=async(x,y)=>{
      const r=await file.locator("#screen").boundingBox();
      await file.touchscreen.tap(r.x+r.width*x/466,r.y+r.height*y/466);
      await file.waitForTimeout(230);
    };
    await touch(233,340);await agree(file,4,"0123","D");await touch(311,364);
    await touch(299,404);await agree(file,0,"0D123","D");
    await file.tap("#editHome");await agree(file,1,"0D123","D");await file.waitForTimeout(730);
    await file.screenshot({path:new URL("../../build/previews/rc9-mobile.png",import.meta.url).pathname,fullPage:true});
    await touch(318,274);await touch(299,404);await agree(file,0,"0123","1");
    assert.equal(await file.locator("#bezel canvas:visible").count(),1);await file.close();
  });
});
