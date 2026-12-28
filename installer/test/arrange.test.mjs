import {strict as assert} from "node:assert";
import {test} from "node:test";
import {chromium} from "playwright-core";
import {laboratory} from "../fixtures/live.mjs";

const order=page=>page.locator(".deckRow").evaluateAll(rows=>rows.map(r=>r.dataset.code).join(""));
const row=code=>'.deckRow[data-code="'+code+'"]';
const choice=code=>'.deckChoice[data-code="'+code+'"]';
const current=(page,pages,code)=>page.locator('#screen[data-editor="0"][data-pages="'+pages+'"][data-current="'+code+'"]').waitFor();
const synced=page=>page.locator("#status").filter({hasText:"Inici sincronitzat i verificat"}).waitFor();
async function drag(page,from,to,{touch=false,after=false,cancel=false}={}){
  const origin=page.locator(from);
  if(!to)await origin.evaluate(e=>e.scrollIntoView({block:"center"}));
  else{
    const head=await origin.boundingBox(),tail=await page.locator(to).boundingBox();
    const top=Math.min(head.y,tail.y),end=Math.max(head.y+head.height,tail.y+tail.height);
    await page.evaluate(y=>scrollBy(0,y),Math.round((top+end-page.viewportSize().height+60)/2));
  }
  const rect=await origin.boundingBox();
  const x=rect.x+rect.width/2,y=rect.y+rect.height/2;
  const session=touch?await page.context().newCDPSession(page):null;
  const point=async(type,x,y)=>{
    if(session)await session.send("Input.dispatchTouchEvent",{type:"touch"+type,touchPoints:["End","Cancel"].includes(type)?[]:[{x,y,id:2}]});
    else if(type==="Start"){await page.mouse.move(x,y);await page.mouse.down()}
    else if(type==="End")await page.mouse.up();
    else await page.mouse.move(x,y);
  };
  await point("Start",x,y);await point("Move",x+13,y+11);
  await page.locator(".deckGhost").waitFor();
  const target=await page.locator(to||"#arrangeBin").boundingBox();
  const tx=target.x+target.width/2,ty=target.y+target.height*(to?(after ? .78 : .22):.5);
  for(let i=1;i<=5;i++)await point("Move",x+(tx-x)*i/5,y+(ty-y)*i/5);
  if(!to)await page.locator("#arrangeBin.over").waitFor();
  // A stationary finger before release lets the drop finish without a fling.
  // Otherwise Chromium can consume the next tap just to stop momentum.
  if(touch&&!cancel)await page.waitForTimeout(120);
  await point(cancel?"Cancel":"End");await session?.detach();
  await page.locator(".deckGhost").waitFor({state:"detached"});
}
test("Mica Web · drag both types into, within and out of home, active dial, cancel and simultaneous native editor",async()=>{
  await laboratory(async({page,tap,screen,tab})=>{
    await tab("settings");await page.fill("#name","Rouret");await tab("start");
    await page.click("#arrangeHome");
    await page.locator("#arrangeEditor").waitFor();
    assert.equal(await order(page),"0123");
    await page.click("#arrangeAdd");
    await drag(page,choice("D"),row("1"));
    assert.equal(await order(page),"0D123");
    await page.click("#arrangeFaces");
    await drag(page,choice(8),row(0));
    assert.equal(await order(page),"80D123");
    await page.click("#arrangeAdd");
    await page.click(row(8)+" .deckPage");
    await drag(page,row(0)+" .deckGrip",row(2),{after:true});
    assert.equal(await order(page),"8D1203");
    await drag(page,row(1)+" .deckGrip",null);
    assert.equal(await order(page),"8D203");
    await page.locator(row("D")+" .deckGrip").press("End");
    assert.equal(await order(page),"8203D");
    await drag(page,row("D")+" .deckGrip",null);
    assert.equal(await order(page),"8203");
    await current(page,"0123","0");
    await page.click("#arrangeUndo");assert.equal(await order(page),"0123");
    await page.click("#arrangeAdd");await page.click("#arrangeWidgets");await page.click(choice("W"));
    await page.click("#arrangeFaces");await page.click(choice(9));await page.click("#arrangeAdd");
    await page.click(row(9)+" .deckPage");
    await drag(page,row(9)+" .deckGrip",row(0));
    assert.equal(await order(page),"90123W");
    await page.click("#arrangeSync");await synced(page);
    await current(page,"90123W","9");
    await screen("rc10-arrange");
    await page.click(".connection #sync");await page.waitForSelector("#arrange:not([inert])");
    assert.equal(await order(page),"90123W");
    // Open the native editor on the virtual watch while the desktop stays
    // in the Workshop. Let the watch save a new widget at the current dial.
    const addToday=async()=>{
      await tap(233,216,1200);await page.locator('#screen[data-editor="1"]').waitFor();await page.waitForTimeout(720);
      await tap(233,340);await tap(311,364);await tap(299,404);
    };
    await addToday();await current(page,"9D0123W","D");
    await page.locator(row("D")).waitFor();
    assert.equal(await order(page),"9D0123W");
    assert(await page.isDisabled("#arrangeSync"));
    // A competing edit must not erase the local draft.
    await page.click(row(0)+" .deckHide");
    await tap(233,47);await current(page,"9D0123W","9");
    await addToday();await current(page,"9AD0123W","A");
    await page.locator("#arrangeConflict").waitFor();
    assert.equal(await order(page),"9D123W");assert(await page.isDisabled("#arrangeSync"));
    await page.click("#arrangeReload");await page.locator(row("A")).waitFor();
    assert.equal(await order(page),"9AD0123W");
    await tab("settings");assert.equal(await page.inputValue("#name"),"Rouret");
    await page.click("#apply");await page.locator("#settingsInfo").filter({hasText:/aplicats/}).waitFor();
    assert.equal(await page.locator("#face").evaluate(e=>e.selectedOptions[0].textContent),"Anells");
    await tab("start");await page.click("#arrangeHome");await page.locator(row("A")).waitFor();
    for(const n of [9,0,1,2])await page.click(row(n)+" .deckHide");
    assert.equal(await order(page),"AD3W");assert(await page.isDisabled(row(3)+" .deckHide"));
    assert.equal(await page.getAttribute(row(3)+" .deckPage","aria-pressed"),"true");
    await page.click("#arrangeSync");await synced(page);await current(page,"AD3W","3");
    await page.click("#restart");await current(page,"AD3W","3");
  });
});

test("Offline Workshop · touch drag, cancelled pointer, last dial and no network at 320–390 px",async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined});
  const errors=[];
  try{
    const page=await browser.newPage({offline:true,isMobile:true,hasTouch:true,viewport:{width:360,height:800}});
    page.on("pageerror",err=>errors.push(err.message));
    page.on("request",r=>{if(!/^(?:file|blob|data):/.test(r.url()))errors.push(r.url().slice(0,40))});
    page.setDefaultTimeout(7500);
    await page.goto(new URL("../../build/Prova-micaOS.html#ordena",import.meta.url).href);
    await page.locator("#arrangeEditor").waitFor();
    await page.tap("#arrangeAdd");
    await drag(page,choice("B"),row(1),{touch:true});
    assert.equal(await order(page),"0B123");
    await page.tap("#arrangeFaces");
    await drag(page,choice(8),row(0),{touch:true});
    assert.equal(await order(page),"80B123");
    await page.tap("#arrangeAdd");
    await drag(page,row("B")+" .deckGrip",row(1),{touch:true,after:true,cancel:true});
    assert.equal(await order(page),"80B123");
    await drag(page,row("B")+" .deckGrip",row(1),{touch:true,after:true});
    assert.equal(await order(page),"801B23");
    await drag(page,row(1)+" .deckGrip",null,{touch:true});
    assert.equal(await order(page),"80B23");
    await page.tap(row(8)+" .deckPage");
    await page.locator(row(8)+' .deckPage[aria-pressed="true"]').waitFor();
    await page.tap("#arrangeSync");
    await synced(page);await current(page,"80B23","8");
    for(const width of [320,360,390]){
      await page.setViewportSize({width,height:800});
      await page.locator("#arrangeTitle").evaluate(e=>e.scrollIntoView());
      assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
      if(width===360)await page.screenshot({path:new URL("../../build/previews/rc10-arrange-mobile.png",import.meta.url).pathname});
    }
    await page.tap(row("B")+" .deckGrip");await page.tap(".deckMove button:last-child");
    assert.equal(await order(page),"8023B");
    await page.tap("#arrangeUndo");assert.equal(await order(page),"80B23");
    await page.tap("#leaveStudio");await page.tap("#arrangeHome");
    await page.locator("#arrange:not([inert])").waitFor();assert.equal(await order(page),"80B23");
    await page.tap(row(2)+" .deckHide");
    await page.tap("#leaveStudio");await page.tap("#profileLink");
    const phrase="exemple-privat";
    await page.fill("#phrase",phrase);await page.fill("#repeat",phrase);await page.tap("#export");
    await page.locator("#profileReport").filter({hasText:"Ordena l’inici"}).waitFor();
    assert.deepEqual(errors,[]);
  }catch(e){
    await browser.contexts()[0]?.pages()[0]?.screenshot({path:"build/deck-touch-error.png"}).catch(()=>{});
    throw e;
  }finally{await browser.close()}
});
test("Pocket transport · independent readback, stale drafts, changed slot, malformed replies, reconnect and RC9",async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined});
  const page=await browser.newPage({offline:true});
  page.setDefaultTimeout(5000);
  const errors=[];page.on("pageerror",e=>errors.push(e.message));
  try{
    await page.goto(new URL("../../build/Prova-micaOS.html",import.meta.url).href);
    await page.waitForSelector("#screen[data-state]");
    // Bind the packaged Workshop to a deliberately faulty peer. No private
    // API from the WebView, operating system or Bluetooth adapter is used.
    await page.evaluate(()=>{
      const fixture=window.peer={controller:null,inserted:"a0000001",orders:[],status:"ok",face:"0",pages:"",legacy:false};
      const root=document.createElement("section");root.id="fixture";document.querySelector("main").hidden=true;document.body.append(root);
      function crc(value){
        let sum=-1;
        for(const byte of new TextEncoder().encode(value)){
          sum^=byte;
          for(let i=0;i<8;i++)sum=(sum>>>1)^((sum&1)?0xedb88320:0);
        }
        return ((~sum)>>>0).toString(16).padStart(8,"0");
      }
      const queue=[],decode=new TextDecoder();
      function send(bytes){
        const s=decode.decode(bytes),id=s.slice(2,10),lines=(...items)=>queue.push(...items.map(item=>"@"+id+item));
        if(s[1]==="?")lines("H|0|120000|4000|4000|400000|0|0|0|1|0","F|10|marea|1|528|"+fixture.inserted+"|Marea|0|0","=");
        else if(s[1]==="I")lines("I|1|0.9.0-rc"+(fixture.legacy?"9":"10")+"|0|0|1|75|"+"a".repeat(64),"=");
        else if(s[1]==="K" && s.endsWith("2"))lines("K|2|0||11||4||"+fixture.face+"|0","=");
        else if(s[1]==="K" && s.endsWith("4")){
          if(fixture.legacy)throw Error("Unsupported K4");
          const body=["K","4",fixture.face,fixture.pages,"0",fixture.inserted+",-,-,-"].join("|");
          lines(body+"|"+(fixture.status==="crc"?"ffffffff":crc(body)),"=");
        }else if(s[1]==="+"){
          if(s[10]!=="L")throw Error("Unexpected operation");
          fixture.nonce=id;
        }else if(s[1]===":"){
          if(fixture.nonce!==id)throw Error("Missing nonce");
          fixture.orders.push(s.slice(14));
        }else if(s[1]==="="){
          if(fixture.status==="stale"){
            fixture.face="1";fixture.pages="12340";lines("!stale");
          }else{
            if(fixture.status==="ok"){
              const [,stamp,face,pages]=fixture.orders.at(-1).split("|");
              if(stamp!==crc(["K","4",fixture.face,fixture.pages,"0",fixture.inserted+",-,-,-"].join("|")))
                throw Error("Wrong stamp");
              fixture.pages=pages;fixture.face=face;
            }
            lines("?","+");
          }
        }else if(s[1]!=="X")throw Error("Invalid operation");
      }
      fixture.controller=makeWorkshop(root,{keys:true,online:true,tab:"arrange",send,read:()=>queue.splice(0),wait:2});
    });
    const idle=()=>page.locator("#arrange:not([inert])").waitFor();
    const mode=status=>page.evaluate(status=>window.peer.status=status,status);
    const count=()=>page.evaluate(()=>window.peer.orders.length);
    await page.locator("#arrangeEditor").waitFor();
    assert.equal(await order(page),"01234");
    await page.click(row(3)+" .deckHide");
    await mode("false-ack");await page.click("#arrangeSync");await idle();
    assert.match(await page.textContent("#status"),/no coincideix/);
    assert(!await page.isDisabled("#arrangeSync"));assert.equal(await count(),1);
    await mode("stale");await page.click("#arrangeSync");await page.locator("#arrangeConflict").waitFor();
    assert.equal(await order(page),"0124");assert(await page.isDisabled("#arrangeSync"));
    await page.click("#arrangeKeep");
    assert.equal(await count(),2);assert.equal(await page.getAttribute(row(1)+" .deckPage","aria-pressed"),"true");
    await mode("ok");await page.click("#arrangeSync");await synced(page);
    assert.equal(await page.evaluate(()=>window.peer.pages),"0124");
    await page.click(row(2)+" .deckHide");await page.evaluate(()=>window.peer.inserted="a0000002");
    await page.click(".connection #sync");await page.locator("#arrangeConflict").waitFor();
    assert(!await page.isVisible("#arrangeKeep"));assert(await page.isDisabled("#arrangeSync"));
    await page.click("#arrangeReload");await idle();assert.equal(await order(page),"0124");
    await mode("crc");await page.click(".connection #sync");await idle();
    assert(!await page.isVisible("#arrangeEditor"));
    await mode("ok");await page.evaluate(()=>window.peer.pages="00124");
    await page.click(".connection #sync");await idle();assert(!await page.isVisible("#arrangeEditor"));
    await page.evaluate(()=>{window.peer.pages="214";window.peer.controller.connect(false)});
    await page.evaluate(()=>window.peer.controller.connect(true));await idle();assert.equal(await order(page),"214");
    await page.click(row(1)+" .deckHide");
    await page.evaluate(()=>window.peer.controller.connect(false,true));
    assert.equal(await page.evaluate(()=>window.peer.controller.dirtyHome),true);
    await page.evaluate(()=>window.peer.controller.connect(true,true));await idle();
    assert.equal(await order(page),"24");assert.equal(await count(),3);
    await page.evaluate(()=>{window.peer.controller.connect(false,true);window.peer.legacy=true;window.peer.controller.connect(true,false)});
    assert.equal(await page.evaluate(()=>window.peer.controller.dirtyHome),false);
    await page.locator("#arrangeEmpty").filter({hasText:"RC10"}).waitFor();
    assert.equal(await count(),3);assert.deepEqual(errors,[]);
  }finally{await browser.close()}
});
test("Offline Workshop · drag across several mobile viewports to both ends of a long carousel",async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN});
  try{
    const page=await browser.newPage({offline:true,isMobile:true,hasTouch:true,viewport:{width:360,height:640}});
    page.setDefaultTimeout(7500);
    const errors=[];
    page.on("pageerror",err=>errors.push(err.message));
    await page.goto(new URL("../../build/Prova-micaOS.html#ordena",import.meta.url).href);
    await page.locator("#arrangeEditor").waitFor();
    await page.tap("#arrangeAdd");
    for(const code of "DWALRBV")await page.tap(choice(code));
    await page.tap("#arrangeFaces");
    await page.tap(choice(8));await page.tap(choice(9));
    await page.tap("#arrangeAdd");
    const initial="0123DWALRBV89";
    assert.equal(await order(page),initial);
    const cdp=await page.context().newCDPSession(page);
    const move=async dest=>{
      const grip=page.locator(row(0)+" .deckGrip");
      await grip.evaluate(e=>e.scrollIntoView({block:"center"}));
      const b=await grip.boundingBox();
      const x=b.x+b.width/2,y=b.y+b.height/2;
      const touch=(type,y)=>cdp.send("Input.dispatchTouchEvent",{type:"touch"+type,touchPoints:type==="End"?[]:[{x,y,id:9}]});
      await touch("Start",y);await touch("Move",y+13);
      await page.locator(".deckGhost").waitFor();
      const last=dest===9;
      await touch("Move",last?624:17);
      const target=page.locator(row(dest));
      await target.evaluate((row,last)=>new Promise((resolve,reject)=>{
        const timeout=setTimeout(()=>reject(Error("Auto-scroll failed")),4400);
        const check=()=>{
          const rect=row.getBoundingClientRect();
          if(last?rect.bottom<innerHeight-65:rect.top>65){clearTimeout(timeout);resolve();return}
          requestAnimationFrame(check);
        };
        check();
      }),last);
      const r=await target.boundingBox();
      await touch("Move",r.y+r.height*(last ? .9 : .1));
      await page.locator(last?".deckAfter":".deckBefore").waitFor();
      await touch("End");
      await page.locator(".deckGhost").waitFor({state:"detached"});
    };
    await move(9);
    assert.equal(await order(page),initial.slice(1)+"0");
    await move(1);
    assert.equal(await order(page),initial);
    await cdp.detach();
    await page.tap("#arrangeSync");await synced(page);
    await current(page,initial,"0");
    assert.deepEqual(errors,[]);
  }finally{await browser.close()}
});
