import assert from "node:assert/strict";
import { test } from "node:test";
import { laboratory } from "../fixtures/live.mjs";

const silent=async p=>{
  await p.addInitScript(()=>{
    window.opened=[];
    navigator.mediaDevices.getUserMedia=async()=>{opened.push("microphone");throw Error()};
    window.AudioContext=class{constructor(){opened.push("speaker");throw Error()}};
  });
};
const selectAgent=async(p,tab)=>{
  await tab("voice");
  assert.ok(!await p.isVisible("#keyboard"));
  await p.route("**/state",async route=>{
    const response=await route.fetch(),json=await response.json();
    await route.fulfill({response,json:{...json,generation:"test-quiet",running:true,
      saved:{engine:"agent",url:"wss://example.invalid",port:"8132",host:"127.0.0.1",session:"agent:main:mica"}}});
  });
  await p.evaluate(()=>window.dispatchEvent(new Event("focus")));
  await p.click("#keyboard summary");
  assert.ok(await p.isDisabled("#ask"));
};
test("Mica Web · quiet text to the active agent, watch reader, no input devices, explicit appointment draft",async()=>{
  await laboratory(async({page:p,tab,screen})=>{
    const sent=[],question="Què em recomanes?",first="Revisar el guió";
    const answer=first+" abans de divendres.\nSegona línia amb <b>text pla</b>. "+"à".repeat(1150);
    await selectAgent(p,tab);
    await p.route("**/web/question",async route=>{
      sent.push(route.request().postDataJSON());
      await route.fulfill({json:{answer}});
    });
    await p.fill("#query"," ");assert.ok(await p.isDisabled("#ask"));
    await p.fill("#query",question);await p.press("#query","Enter");assert.deepEqual(sent,[]);
    await p.click("#ask");
    await p.waitForFunction(()=>document.querySelector("#answer").textContent||document.querySelector("#voiceReport").classList.contains("bad"));
    assert.equal(await p.textContent("#answer"),answer,await p.textContent("#voiceReport"));
    assert.equal(await p.textContent("#question"),question);
    assert.equal(await p.locator("#answer b").count(),0);
    await p.waitForFunction(()=>document.querySelector("#screen").dataset.voice&64);
    await p.waitForFunction(()=>document.querySelector("#screen").dataset.state&(1<<26));
    assert.equal(sent.length,1);assert.equal(sent[0].text,question);
    assert.equal(sent[0].confirm,true);assert.equal(sent[0].lang,"ca");
    assert.equal(await p.inputValue("#query"),"");
    assert.deepEqual(await p.evaluate(()=>window.opened),[]);
    assert.equal(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),true);
    await p.click("#replyPlan");
    assert.match(await p.textContent("#voiceReport"),/Selecciona/);
    await p.locator("#answer").evaluate((el,n)=>{
      const r=document.createRange(),s=getSelection();r.setStart(el.firstChild,0);r.setEnd(el.firstChild,n);s.removeAllRanges();s.addRange(r);
    },first.length);
    await p.click("#replyPlan");
    await p.locator("#eventTitle").waitFor();
    assert.equal(await p.inputValue("#eventTitle"),first);assert.equal(await p.locator("#dayList>div").count(),0);
    await tab("voice");await p.click("#forgetTurn");
    assert.equal(await p.textContent("#answer"),"");assert.ok(await p.isHidden("#captions"));
    await p.click("#keyboard summary");await p.fill("#query","ESBORRA AQUEST ESBORRANY");
    await p.locator("#pwr").hover();await p.mouse.down();await p.waitForTimeout(1000);await p.mouse.up();
    await p.waitForFunction(()=>document.querySelector("#screen").dataset.state&4096);
    assert.equal(await p.inputValue("#query"),"");assert.ok(await p.isDisabled("#ask"));
    assert.equal(sent.length,1);
  },{before:silent,timeout:8500});
});
test("Mica Web · stopping a keyboard turn rejects stale replies and never retries a submission",async()=>{
  await laboratory(async({page:p,tab})=>{
    await selectAgent(p,tab);
    let resolve,requested;
    const pending=new Promise(r=>resolve=r),started=new Promise(r=>requested=r);
    const sent=[],ended=[];
    await p.route("**/web/question",async route=>{
      sent.push(route.request().postDataJSON());requested();await pending;
      await route.fulfill({json:{answer:"Aquesta resposta ha caducat."}}).catch(()=>{});
    });
    await p.route("**/web/end",async route=>{ended.push(route.request().postDataJSON());await route.fulfill({json:{ok:true}})});
    await p.fill("#query","Pregunta de prova");
    try{
      await p.click("#ask");await Promise.race([started,p.waitForTimeout(3000)]);
      assert.equal(sent.length,1);assert.ok(await p.isDisabled("#ask"));
      await p.click("#end");
    }finally{resolve()}
    await p.waitForTimeout(400);
    assert.deepEqual(ended,[{id:sent[0].id}]);
    assert.deepEqual(await p.evaluate(()=>window.opened),[]);
    assert.equal(await p.textContent("#answer"),"");
    assert.equal(sent.length,1);
  },{before:silent,timeout:8500});
});
