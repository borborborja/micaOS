import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { mkdir, symlink } from "node:fs/promises";
import { basename, join } from "node:path";
import { laboratory } from "./live.mjs";

const opts=JSON.parse(readFileSync(0,"utf8"));
assert.match(opts.url,/^ws:\/\/127\.0\.0\.1:\d+$/);
assert.match(opts.tag,/^[a-f0-9]{24}$/);
await laboratory(async({page:p,tab,screen})=>{
  const sent=[];
  p.on("request",r=>{if(r.url().endsWith("/web/summary"))sent.push(r.postDataJSON())});
  await tab("voice");
  await p.selectOption("#engine","agent");
  await p.fill("#gateway",opts.url);
  await p.fill("#conversation",opts.session);
  await p.click("#network summary");await p.fill("#port",opts.port);
  await p.fill("#addr","127.0.0.1");await p.click("#network summary");
  await p.click("#connect");await p.waitForSelector("#connect:enabled",{state:"attached"});
  assert.ok(await p.isVisible("#voiceLive"),await p.textContent("#voiceReport"));
  await tab("start");await p.click("#nowCard + .quickPaths [data-go='1']");
  await p.locator("#noteAction").waitFor();await p.waitForTimeout(500);
  await p.click("#noteAction");
  await p.waitForFunction(()=>document.querySelector("#noteClock").textContent==="00:07");
  await p.click("#noteEnd");await p.click("#noteReview");await p.click("#paperDictate");
  await p.waitForFunction(()=>document.querySelector("#paperText").value||document.querySelector("#paperMessage").classList.contains("bad"));
  const text=await p.inputValue("#paperText");
  assert.match(text,/biblioteca/i,await p.textContent("#paperMessage"));
  await p.fill("#paperText",opts.phrase+" RESERVAT "+text);
  await p.click("#paperAI summary");
  const select=()=>p.locator("#paperText").evaluate((n,len)=>{n.focus();n.setSelectionRange(0,len)},opts.phrase.length);
  await select();p.once("dialog",d=>d.dismiss());await p.click("#paperAsk");
  assert.deepEqual(sent,[]);
  await select();p.once("dialog",d=>d.accept());await p.click("#paperAsk");
  await p.waitForFunction(()=>!document.querySelector("#paperResult").hidden||document.querySelector("#paperMessage").classList.contains("bad"));
  assert.equal(await p.textContent("#paperAnswer"),opts.answer,await p.textContent("#paperMessage"));
  assert.equal(sent.length,1);assert.equal(sent[0].text,opts.phrase);
  await screen("resum-openclaw-lab");
  await tab("voice");
  await p.click("#keyboard summary");
  await p.evaluate(()=>{
    window.opened=[];
    navigator.mediaDevices.getUserMedia=async()=>{opened.push("microphone");throw Error()};
    window.AudioContext=class{constructor(){opened.push("speaker");throw Error()}};
  });
  await p.fill("#query",opts.question);await p.click("#ask");
  await p.waitForFunction(()=>document.querySelector("#answer").textContent||document.querySelector("#voiceReport").classList.contains("bad"));
  assert.equal(await p.textContent("#answer"),opts.reply,await p.textContent("#voiceReport"));
  assert.equal(await p.textContent("#question"),opts.question);
  await p.waitForFunction(()=>document.querySelector("#screen").dataset.voice&64);
  assert.deepEqual(await p.evaluate(()=>window.opened),[]);
  await p.waitForTimeout(500);await screen("pregunta-lab");
  await p.click("#disconnect");await p.locator("#connect").waitFor();
},{timeout:92000,flags:["--use-file-for-fake-audio-capture="+opts.audio],
   model:async base=>{
     await mkdir(join(base,"links"));
     await symlink(opts.paired,join(base,"links",opts.tag));
     await symlink(opts.weights,join(base,basename(opts.weights)));
   }});
