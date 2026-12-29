import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { readFile } from "node:fs/promises";
import { test } from "node:test";
import { chromium } from "playwright-core";

const app = new URL("../../build/Mica-Web.html", import.meta.url);

test("Mica Web checks USB without writing and sends only the clock after a fresh check",
    { skip: !existsSync(app) && "Run tools/browser.py first" }, async t => {
  const digest = (await readFile(app, "utf8")).match(/const BOARD_HASH="([a-f0-9]*)"/)[1];
  const browser = await chromium.launch({executablePath: process.env.CHROME_BIN || undefined});
  t.after(() => browser.close());
  const page = await browser.newPage();
  const errors = [];
  page.on("pageerror", e => errors.push(e.message));
  await page.addInitScript(hash => {
    window.board = {radio:4, lock:0, clock:0, writes:[], closed:0, hash, extra:""};
    Object.defineProperty(navigator, "serial", {value: {
      async requestPort() {
        let reply;
        const b = window.board;
        return {
          async open(){}, async setSignals(){}, async close(){b.closed++},
          readable:new ReadableStream({start(c){reply = c}}),
          writable:new WritableStream({write(bytes){
            const q = new TextDecoder().decode(bytes).trim();
            b.writes.push(q);
            const version = document.getElementById("build").textContent;
            const status = "MICA "+version+" ready clock="+b.clock+" wifi=0 ai=0 lock="+b.lock+
              " battery=-1 flash=33554432 ram=8388608 rec=1 ota=0 nvs=1 radio="+b.radio+b.extra;
            const line = {"mica status":status, "mica image":"MICA IMAGE "+b.hash, "mica w":"MICA WEB 1",
              "mica begin":"MICA READY", "mica end":"MICA SAVED"}[q] ||
              (q.startsWith("mica +")?"MICA CHUNK "+(q.length-6):"MICA ERR unknown");
            if(q==="mica end")b.clock=1;
            reply.enqueue(new TextEncoder().encode(line+"\n"));
          }})
        };
      }
    }});
  }, digest);
  await page.goto(app.href+"#usb");
  page.setDefaultTimeout(6000);
  const check = async (changes={}, id="checkLinkUSB")=>{
    const count = await page.evaluate(c=>Object.assign(board,c,{writes:[]}).closed,changes);
    await page.click("#"+id);
    await page.waitForFunction(c=>board.closed>c,count);
    return page.evaluate(()=>board.writes);
  };
  const button = page.locator("#timeOnlyUSB");
  const report = page.locator("#linkReportUSB");
  assert.deepEqual(await check(),["mica status"]);
  assert.match(await page.locator("#linkAdviceUSB").innerText(),/Bluetooth actiu/);
  assert.equal(await button.isVisible(),false);
  assert.deepEqual(await check({radio:0,lock:1}),["mica status"]);
  assert.equal(await button.isVisible(),false);
  assert.deepEqual(await check({lock:0,extra:" lock=1"}),["mica status"]);
  assert.match(await report.innerText(),/incompleta/);
  assert.deepEqual(await check({extra:""}),["mica status"]);
  if(digest){
    assert.equal(await button.isVisible(),true);
    assert.deepEqual(await check({radio:4},"timeOnlyUSB"),["mica status"]);
    await check({radio:0});
    assert.deepEqual(await check({hash:"1".repeat(64)},"timeOnlyUSB"),["mica status","mica image"]);
    await check({hash:digest});
    const writes = await check({},"timeOnlyUSB");
    assert.deepEqual(writes.slice(0,4),["mica status","mica image","mica w","mica begin"]);
    assert.deepEqual(writes.slice(5),["mica end","mica status"]);
    const settings = JSON.parse(Buffer.from(writes[4].slice(6),"base64").toString());
    assert.deepEqual(Object.keys(settings),["utc"]);
    assert.ok(Math.abs(Date.now()/1000-settings.utc)<10);
    assert.match(await report.innerText(),/verificada/);
  }
  assert.deepEqual(errors,[]);
});
