import {createInterface} from "node:readline";
import {strict as assert} from "node:assert";
import {laboratory} from "./live.mjs";
import {voicePeripheral} from "./wrist-voice.mjs";
let wrist;
const control=createInterface({input:process.stdin}),reader=control[Symbol.asyncIterator]();
const opts=JSON.parse((await reader.next()).value);
assert.match(opts.url,/^ws:\/\/127\.0\.0\.1:\d+$/);
try{
  await laboratory(async({page,tab,tap,screen})=>{
    const report=()=>page.textContent("#voiceReport");
    let audioCalls=0,liveRequests=0,leak=false;
    page.on("request",r=>{
      if(r.url().endsWith("/web/voice"))liveRequests++;
      if(r.url().endsWith("/web/input")&&r.postDataJSON().kind==="M")audioCalls++;
      if(r.url().includes(opts.token)||r.postData()?.includes(opts.token))leak=true;
    });
    const check=fn=>page.evaluate(fn);
    const start=async()=>{
      await page.click("#connect");await page.waitForFunction(()=>!document.querySelector("#connect").disabled);
    };
    await tab("voice");
    const detect=page.waitForResponse(r=>r.url().endsWith("/web/detect"));
    await page.click("#detect");
    assert(!(await (await detect).text()).includes(opts.token));
    assert.equal(await page.inputValue("#gateway"),opts.url);
    assert.equal(await page.inputValue("#gwKey"),"");
    await page.locator("#network summary").click();await page.fill("#port",String(opts.port));
    await page.locator("#network summary").click();
    await page.locator("#realtime summary").click();
    await page.fill("#provider","openai");await page.fill("#talk_voice","coral");await page.fill("#talk_model","gpt-realtime");
    await page.fill("#silence_ms","640");await page.fill("#vad_threshold","0.47");
    await page.click("#catalog");
    await page.waitForFunction(()=>!document.querySelector("#catalog").disabled);
    if((await report()).includes("Aprova micaOS")){
      console.log("PAIR-LAB");assert.equal((await reader.next()).value,"ok");
      await page.click("#catalog");await page.waitForFunction(()=>!document.querySelector("#catalog").disabled);
    }
    assert((await page.textContent("#catalogInfo")).includes("openai"),"Gateway catalog · "+await report());
    await page.locator("#realtime summary").click();
    await start();
    assert(await page.isVisible("#voiceLive"),"start · "+await report());
    await page.waitForTimeout(720);
    assert.equal(await check(()=>window.micTests.opened),0);
    for(const mode of [0,1]){
      await page.click('[data-reply="'+mode+'"]');
      const before=await check(()=>window.micTests.plays);
      const n=audioCalls;
      const first=page.waitForRequest(r=>r.url().endsWith("/web/input")&&r.postDataJSON().kind==="M",{timeout:12000});
      if(mode)await tap(233,153,1100);
      else await page.click("#speak");
      await first;
      await page.waitForFunction(()=>document.querySelector("#inUse").hidden&&
        document.querySelector("#voiceReport").textContent.length>0,undefined,{timeout:16500});
      assert.equal(await page.textContent("#question"),"Bon dia!",await report());
      assert.equal(await page.textContent("#answer"),"Hola, Mica!",await report());
      assert(audioCalls>n);assert.equal(await check(()=>window.micTests.tracks.every(t=>t.readyState==="ended")),true);
      assert.equal((await check(()=>window.micTests.plays))>before,mode===0);
      assert((await check(()=>Number(document.querySelector("#screen").dataset.voice)))&64);
      await screen(mode?"text":"voice-live");
      await page.waitForTimeout(450);
    }
    assert.equal(liveRequests,2);assert.equal(leak,false);
    // Start from the face for every gesture. In an open conversation BOOT
    // deliberately remains a push-to-talk control.
    for(const gesture of ["shortcut","triple","hold","face"]){
      await tab("settings");
      const details=page.locator("#buttonOptions");
      if(!await details.evaluate(d=>d.open))await details.locator("summary").click();
      await page.selectOption("#shortcut","4");
      await page.selectOption("#triple","4");
      await page.selectOption("#hold","4");
      await page.click("#apply");
      await page.locator("#view").filter({hasText:"Esfera"}).waitFor();
      await tab("voice");
      await page.waitForTimeout(460);
      const n=audioCalls,opened=await check(()=>window.micTests.opened);
      const first=page.waitForRequest(r=>r.url().endsWith("/web/input")&&r.postDataJSON().kind==="M",{timeout:12500});
      const boot=page.locator("#boot");
      console.log("ARM-BOOT");assert.equal((await reader.next()).value,"ok");
      if(gesture==="face")await tap(153,375);
      else if(gesture==="hold"){
        const b=await boot.boundingBox();
        await page.mouse.move(b.x+b.width/2,b.y+b.height/2);
        await page.mouse.down();
      }else await boot.click({clickCount:gesture==="triple"?3:2,delay:58});
      await first;
      // Give the fake microphone time to produce a full utterance.
      await page.waitForTimeout(600);
      const sent=page.waitForRequest(r=>r.url().endsWith("/web/input")&&r.postDataJSON().kind==="F",{timeout:6000});
      if(gesture==="face")await tap(233,389);
      else if(gesture==="hold")await page.mouse.up();
      else await boot.click({delay:80});
      await sent;
      assert(await check(()=>window.micTests.tracks.every(t=>t.readyState==="ended")));
      console.log("SEND-BOOT");
      await page.waitForFunction(()=>document.querySelector("#inUse").hidden&&
        document.querySelector("#voiceReport").textContent.length>0,undefined,{timeout:16500});
      assert.equal(await page.textContent("#answer"),"Hola, Mica!",gesture+" · "+await report());
      assert.equal(await check(()=>window.micTests.opened),opened+1);
      assert(audioCalls>n);assert(await check(()=>window.micTests.tracks.every(t=>t.readyState==="ended")));
      console.log("Mica Web · "+(gesture==="face"?"face microphone":"BOOT "+gesture)+" · one synthetic mic turn, answer and input closed");
    }
    assert.equal(liveRequests,6);assert.equal(leak,false);
    await page.evaluate(()=>window.micTests.deny=true);
    await page.click("#speak");await page.locator("#voiceReport").filter({hasText:/Permet el micròfon/}).waitFor();
    assert.equal(liveRequests,6);
    await wrist.exercise(tab);assert.equal(liveRequests,8);assert.equal(leak,false);
    await tab("voice");await page.click("#disconnect");await page.locator("#connect").waitFor();
    console.log("Mica Web · Chromium, fake Mac microphone, real OpenClaw relay + local provider, captions, spoken and text-only responses OK");
  },{
    mac:{url:opts.url,token:opts.token},timeout:35000,
    before:async page=>{
      wrist=await voicePeripheral(page);
      await page.addInitScript(()=>{
      const stats=window.micTests={tracks:[],opened:0,plays:0,deny:false};
      const get=navigator.mediaDevices.getUserMedia.bind(navigator.mediaDevices);
      navigator.mediaDevices.getUserMedia=async constraints=>{
        stats.opened++;
        if(stats.deny)throw new DOMException("denied","NotAllowedError");
        if(constraints.video||!constraints.audio)throw Error("unexpected capture");
        const media=await get(constraints);
        stats.tracks.push(...media.getAudioTracks());return media;
      };
      const start=AudioBufferSourceNode.prototype.start;
      AudioBufferSourceNode.prototype.start=function(...args){
        if(this.buffer.sampleRate!==24000)throw Error("Wrong speaker rate");
        stats.plays++;
        return start.apply(this,args);
      };
    })}
  });
}finally{control.close();process.stdin.unref();await wrist?.close()}
