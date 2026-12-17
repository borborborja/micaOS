import assert from "node:assert/strict";
import { readFile, symlink } from "node:fs/promises";
import { basename, join, resolve } from "node:path";
import { test } from "node:test";
import { laboratory } from "../fixtures/live.mjs";

const mode=(p,n)=>p.locator('#screen[data-note="'+n+'"]').waitFor();
const tracks=p=>p.evaluate(()=>window.tracks.map(t=>t.readyState));
const before=async p=>p.addInitScript(()=>{
  window.tracks=[];
  const request=navigator.mediaDevices.getUserMedia.bind(navigator.mediaDevices);
  navigator.mediaDevices.getUserMedia=async constraints=>{
    const stream=await request(constraints);
    window.tracks.push(...stream.getTracks());
    return stream;
  };
});
const open=async p=>{
  await p.click("#nowCard + .quickPaths [data-go='1']");
  await p.locator("#noteAction").waitFor();
  await p.waitForTimeout(500);
};
async function download(page,button){
  const [file]=await Promise.all([page.waitForEvent("download"),page.click(button)]);
  return readFile(await file.path());
}
test("Mac notes · opt in, stop hardware tracks on pause, retain WAV cues, play, delete and never disclose to a bridge",async()=>{
  await laboratory(async({page:p,tap,screen})=>{
    const sent=[];
    p.on("request",r=>{if(r.method()==="POST"&&!r.url().endsWith("/state"))sent.push(new URL(r.url()).pathname)});
    await open(p);assert.deepEqual(await tracks(p),[]);
    await tap(233,316);
    await mode(p,1);assert.deepEqual(await tracks(p),[]);
    await p.click("#noteAction");await mode(p,2);
    await p.waitForFunction(()=>document.querySelector("#noteClock").textContent==="00:01");
    await tap(358,316);await tap(108,316);
    await mode(p,3);assert.deepEqual(await tracks(p),["ended"]);
    const time=await p.textContent("#noteClock");
    await p.waitForTimeout(1140);
    assert.equal(await p.textContent("#noteClock"),time);
    await tap(358,316);await screen("notes-pausa");
    await p.click("#noteAction");await mode(p,2);
    await p.waitForFunction(()=>window.tracks.length===2);
    await p.waitForTimeout(620);await tap(233,316);
    await mode(p,0);assert.deepEqual(await tracks(p),["ended","ended"]);
    await p.locator("#noteDownload").waitFor();
    await screen("notes-wav");
    const wav=await download(p,"#noteDownload"),list=(await download(p,"#noteCues")).toString().trim().split("\n");
    assert.equal(wav.toString("ascii",0,4),"RIFF");assert.equal(wav.readUInt32LE(4),wav.length-8);
    assert.equal(wav.toString("ascii",8,12),"WAVE");assert.equal(wav.readUInt16LE(22),1);
    assert.equal(wav.readUInt32LE(24),24000);assert.equal(wav.readUInt16LE(34),16);
    const n=wav.readUInt32LE(40),cue=n+44;
    assert.ok(n>48000&&wav.subarray(44,cue).some(Boolean));
    assert.equal(wav.toString("ascii",cue,cue+4),"cue ");
    assert.equal(wav.readUInt32LE(cue+8),1);
    assert.equal(list.length,2);
    const position=wav.readUInt32LE(cue+32);
    assert.ok(position>0&&position<n/2);
    assert.equal(list[1],"1,"+Math.round(position/24));
    await tap(108,316);await mode(p,4);await mode(p,0);
    await tap(358,316);assert.ok(await p.isVisible("#noteDownload"));
    await tap(358,316);await p.locator("#noteDownload").waitFor({state:"hidden"});
    assert.deepEqual(sent,[]);
    assert.deepEqual(await p.evaluate(()=>[localStorage.length,Object.keys(sessionStorage)]),[0,["mica-panel"]]);
  },{before});
});

test("Mac notes · no auto-resume, PIN and reset safeguards, navigation, pause-stop and lost device",async()=>{
  await laboratory(async({page:p,tap,screen})=>{
    await open(p);
    for(const action of ["blur","lost","stop","home"]){
      if(!await p.isVisible("#noteAction"))await open(p);
      await p.click("#noteAction");await mode(p,2);await p.waitForTimeout(450);
      if(action==="blur")await p.evaluate(()=>window.dispatchEvent(new Event("blur")));
      if(action==="lost")await p.evaluate(()=>window.tracks.at(-1).dispatchEvent(new Event("ended")));
      if(action==="stop"){
        await p.click("#noteAction");await mode(p,3);await p.click("#pwr");
      }
      if(action==="home")await p.click('.controls [data-go="20"]');
      await mode(p,0);
      assert.ok((await tracks(p)).every(t=>t==="ended"));
    }
    await p.waitForTimeout(670);await open(p);
    p.once("dialog",d=>d.dismiss());await p.click("#restart");
    await p.locator("#noteDownload").waitFor();
    await p.setViewportSize({width:320,height:660});
    assert.ok(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
    await screen("notes-320");
    await p.setViewportSize({width:1280,height:820});
    await p.locator("#pwr").hover();await p.mouse.down();await p.waitForTimeout(850);await p.mouse.up();
    await p.waitForFunction(()=>document.querySelector("#screen").dataset.state&4096);
    assert.ok(await p.isHidden("#noteDownload")&&await p.isHidden("#noteAction"));
    assert.deepEqual(await tracks(p),Array(4).fill("ended"));
  },{before});
});

test("Mac notes · denied or late microphone permission never turns into a recording",async()=>{
  await laboratory(async({page:p})=>{
    await open(p);
    await p.click("#noteAction");
    await p.waitForSelector("#watchFeedback.bad");
    assert.match(await p.textContent("#watchFeedback"),/Permet el micròfon/);
    await mode(p,0);
    await p.click("#noteAction");await mode(p,1);
    await p.waitForFunction(()=>!!window.resolvePrompt);
    await p.click("#noteEnd");await p.evaluate(()=>window.resolvePrompt());
    await p.waitForFunction(()=>window.lateTrack?.readyState==="ended");
    await mode(p,0);assert.ok(await p.isHidden("#noteDownload"));
  },{before:p=>p.addInitScript(()=>{
    const request=navigator.mediaDevices.getUserMedia.bind(navigator.mediaDevices);
    let first=true;
    navigator.mediaDevices.getUserMedia=async constraints=>{
      if(first){first=false;throw new DOMException("Test","NotAllowedError")}
      const stream=await request(constraints);
      window.lateTrack=stream.getTracks()[0];
      await new Promise(resolve=>window.resolvePrompt=resolve);
      return stream;
    };
  })});
});
const model=process.env.MICA_PANEL_TEST_MODEL,speech=process.env.MICA_NOTE_WAV;
test("Web note · recorded Catalan audio passes through real local Whisper without an active voice bridge",
    {skip:!model||!speech,timeout:105000},async()=>{
  await laboratory(async({page:p,screen})=>{
    const outgoing=[];
    p.on("request",r=>{if(r.method()==="POST")outgoing.push(new URL(r.url()).pathname)});
    await open(p);await p.click("#noteAction");await mode(p,2);
    await p.waitForFunction(()=>document.querySelector("#noteClock").textContent==="00:07");
    await p.click("#noteEnd");await p.click("#noteReview");
    await p.waitForSelector("#paperDictate:enabled");
    await p.click("#paperDictate");
    await p.waitForFunction(()=>document.querySelector("#paperText").value||document.querySelector("#paperMessage").classList.contains("bad"));
    assert.match(await p.inputValue("#paperText"),/biblioteca/i,await p.textContent("#paperMessage"));
    await screen("dictat-catala");
    assert.ok(outgoing.every(p=>["/state","/web/transcribe","/web/transcript","/web/forget-note"].includes(p)));
    assert.ok(outgoing.includes("/web/transcribe"));
    assert.ok(await p.isDisabled("#paperAsk"));
    assert.match((await download(p,"#paperExport")).toString(),/biblioteca/i);
  },{timeout:76000,flags:["--use-file-for-fake-audio-capture="+resolve(speech)],
     model:async base=>symlink(resolve(model),join(base,basename(model)))});
});

test("Web note · local highlights, review, no automatic sharing, explicit excerpt only, PIN and reset",async()=>{
  await laboratory(async({page:p,tab,screen})=>{
    await open(p);await p.click("#noteAction");await mode(p,2);await p.waitForTimeout(740);
    await p.click("#noteEnd");await p.click("#noteReview");
    const phrase="Cal preparar el guió per divendres.";
    const text=phrase+" La trobada serà a les 10.00 amb un pressupost de 3.000,25 euros. Comentari reservat sobre la resta del projecte.";
    await p.fill("#paperText",text);
    await p.locator("#paperQuotes li").first().waitFor();
    assert.match(await p.textContent("#paperPoints"),/preparar el guió/);
    assert.match(await p.textContent("#paperPoints"),/10\.00 amb un pressupost de 3\.000,25 euros/);
    await tab("start");await p.click("#noteReview");
    assert.equal(await p.inputValue("#paperText"),text);
    const sent=[];
    await p.route("**/state",async route=>{
      const response=await route.fetch(),json=await response.json();
      await route.fulfill({response,json:{...json,generation:"test-note",running:true,
        saved:{engine:"agent",url:"wss://example.invalid",port:"8132",host:"127.0.0.1",session:"agent:main:mica"}}});
    });
    await p.route("**/web/summary",async route=>{
      sent.push(route.request().postDataJSON());
      await route.fulfill({json:{summary:"Guió pendent <b>text pla</b>."}});
    });
    await p.evaluate(()=>window.dispatchEvent(new Event("focus")));
    await p.click("#paperAI summary");await p.waitForSelector("#paperAsk:enabled");
    assert.deepEqual(sent,[]);
    const select=()=>p.locator("#paperText").evaluate((n,len)=>{n.focus();n.setSelectionRange(0,len)},phrase.length);
    await select();p.once("dialog",d=>d.dismiss());await p.click("#paperAsk");
    assert.deepEqual(sent,[]);
    await select();p.once("dialog",d=>d.accept());await p.click("#paperAsk");
    await p.locator("#paperResult").waitFor();
    assert.equal(sent.length,1);assert.equal(sent[0].text,phrase);assert.equal(sent[0].confirm,true);
    assert.deepEqual(Object.keys(sent[0]).sort(),["confirm","id","lang","text"]);
    assert.equal(await p.locator("#paperAnswer b").count(),0);
    assert.match((await download(p,"#paperSaveAnswer")).toString(),/Guió pendent/);
    await screen("resum-revisat");
    p.once("dialog",d=>d.accept());await p.click("#paperErase");
    assert.equal(await p.inputValue("#paperText"),"");assert.ok(await p.isHidden("#paperResult"));
    await tab("start");assert.equal(await p.inputValue("#paperText"),"");
  });
});
const recording=process.env.MICA_PANEL_TEST_NOTE;
test("Web note · import a real Opus watch note, local Whisper, draft recovery and deliberate removal",{skip:!model||!recording,timeout:99000},async()=>{
  await laboratory(async({page:p,tab,screen})=>{
    const outgoing=[];
    p.on("request",r=>{if(r.method()==="POST")outgoing.push(new URL(r.url()).pathname)});
    await tab("voice");
    await p.setInputFiles("#noteSource",{name:"incorrecte.ogg",mimeType:"audio/ogg",buffer:Buffer.from("OggS")});
    await p.locator("#fileStatus.bad").waitFor();
    await p.setInputFiles("#noteSource",recording);
    await p.locator("#fileReview").waitFor();await p.waitForFunction(()=>document.querySelector("#filePlayer").duration>5);
    assert.ok(await p.isHidden("#fileOriginal"));
    assert.deepEqual(outgoing.filter(x=>x!=="/state"),[]);
    await p.click("#paperDictate");
    await p.waitForFunction(()=>document.querySelector("#paperText").value||document.querySelector("#paperMessage").classList.contains("bad"));
    const text=await p.inputValue("#paperText");
    assert.match(text,/biblioteca/i,await p.textContent("#paperMessage"));await screen("importa-ogg");
    await tab("voice");
    p.once("dialog",d=>d.dismiss());
    await p.setInputFiles("#noteSource",recording);await p.waitForTimeout(100);
    await p.click("#fileAgain");assert.equal(await p.inputValue("#paperText"),text);
    p.once("dialog",d=>d.accept());await p.click("#fileDiscard");
    assert.ok(await p.isHidden("#fileAgain"));assert.equal(await p.inputValue("#paperText"),"");
    assert.ok(outgoing.every(s=>["/state","/web/transcribe","/web/transcript","/web/forget-note"].includes(s)));
    assert.ok(!await p.getAttribute("#filePlayer","src"));
  },{timeout:76000,model:async base=>symlink(resolve(model),join(base,basename(model)))});
});
test("Web note · a selected excerpt can become an editable appointment without sharing text or creating it automatically",async()=>{
  await laboratory(async({page:p,screen,tab})=>{
    const sent=[];
    p.on("request",r=>{if(r.method()==="POST"&&!r.url().endsWith("/state"))sent.push(new URL(r.url()).pathname)});
    await open(p);await p.click("#noteAction");await mode(p,2);await p.waitForTimeout(620);
    await p.click("#noteEnd");await p.click("#noteReview");
    const phrase="Revisar el guió",text=phrase+". Després, anotació privada.";
    await p.fill("#paperText",text);
    await p.locator("#paperText").evaluate((n,len)=>{n.focus();n.setSelectionRange(0,len)},phrase.length);
    await p.click("#paperPlan");await p.locator("#eventTitle").waitFor();
    assert.equal(await p.inputValue("#eventTitle"),phrase);assert.equal(await p.locator("#dayList>div").count(),0);
    await p.fill("#eventTitle","Revisar el guió amb l’equip");await screen("prepara-cita");
    await p.click("#dayAdd");await p.locator("#dayList>div").waitFor();
    const ics=(await download(p,".dayActions button:first-child")).toString();
    assert.match(ics,/SUMMARY:Revisar el guió amb l’equip/);assert.doesNotMatch(ics,/privada/);
    await tab("start");await p.click("#noteReview");assert.equal(await p.inputValue("#paperText"),text);
    await tab("start");
    p.once("dialog",d=>d.accept());await p.click("#restart");
    await p.locator("#watchFeedback").filter({hasText:"reiniciat"}).waitFor();
    await open(p);await p.click("#noteReview");assert.equal(await p.inputValue("#paperText"),text);
    await tab("start");await p.click("#manageAgenda");assert.equal(await p.locator("#dayList>div").count(),1);
    assert.deepEqual(sent,[]);
  });
});
