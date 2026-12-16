import {test} from "node:test";
import {strict as assert} from "node:assert";
import {spawn} from "node:child_process";
import {createInterface} from "node:readline";
import {mkdtemp,rm,symlink,readFile} from "node:fs/promises";
import {tmpdir} from "node:os";
import {join,resolve} from "node:path";
import {fileURLToPath} from "node:url";
import {createServer} from "node:net";
import {createServer as httpServer} from "node:http";
import {chromium} from "playwright-core";
import {setupSerial} from "./usb-fixture.mjs";

const root=fileURLToPath(new URL("../../",import.meta.url));
test("Local bridge panel starts real TLS and pairs the USB installer without a key file",
 {skip:!process.env.MICA_PANEL_TEST_MODEL,timeout:100000}, async t=>{
  const home=await mkdtemp(join(tmpdir(),"mica-panel-"));
  await symlink(resolve(process.env.MICA_PANEL_TEST_MODEL),join(home,"ggml-base.bin"));
  const port=await new Promise(resolve=>{
    const mock=createServer();mock.listen(0,"127.0.0.1",()=>{const p=mock.address().port;mock.close(()=>resolve(p));});
  });
  let local=process.env.MICA_TEST_OLLAMA;
  if (!local) {
    const ollama=httpServer((req,res)=>{
      if(req.method!=="GET"||req.url!=="/api/tags"){res.writeHead(404);res.end();return}
      res.setHeader("Content-Type","application/json");
      res.end(JSON.stringify({models:[
        {name:"qwen3:4b-instruct",size:2500000000,capabilities:["completion"]},
        {name:"missing-fixture",size:112,remote_host:"https://example.invalid"},
        {name:"private-cloud",size:190,capabilities:["completion"]}
      ]}));
    });
    await new Promise(resolve=>ollama.listen(0,"127.0.0.1",resolve));
    t.after(()=>ollama.close());
    local="http://127.0.0.1:"+ollama.address().port+"/v1/chat/completions";
  }
  const native=process.env.MICA_PANEL_BINARY;
  const args=native ? [] : [join(root,"tools/openclaw/panel.py")];
  const ctl=spawn(native||process.env.PYTHON||join(root,"build/openclaw-tests/bin/python"),
   [...args,"--no-browser","--home",home,"--installer",join(root,"build/Installa-micaOS.html")],{stdio:["ignore","pipe","pipe"]});
  const exit=new Promise(resolve=>ctl.once("exit",resolve));
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined});
  try{
    let url;
    const lines=createInterface({input:ctl.stdout});
    lines.on("line",()=>{});
    for await(const line of lines){if(line.startsWith("http://127.0.0.1:")){url=new URL(line);break;}}
    assert.ok(url);
    const page=await browser.newPage({viewport:{width:1250,height:840}});
    page.setDefaultTimeout(35000);
    const leaks=[],errors=[];
    page.on("pageerror",e=>errors.push(e.message));
    page.on("request",r=>{if(!r.url().startsWith(url.origin+"/"))leaks.push(new URL(r.url()).hostname)});
    await setupSerial(page,"valid");
    await page.goto(url.href);
    await page.waitForFunction(()=>document.querySelector("#host").value);
    assert.equal(new URL(page.url()).hash,"");
    await page.locator("#host").fill("127.0.0.1");
    await page.locator("#port").fill(String(port));
    await page.getByText("El pont",{exact:false}).first().evaluate(h=>h.blur());
    await page.screenshot({path:join(root,"build/previews/bridge.png"),fullPage:true});
    await page.locator("#engine").selectOption("commands");
    assert.ok(!await page.locator("#secretRow").isVisible() && !await page.locator("#modelRow").isVisible());
    if(await page.locator("#probe").isVisible()){
      await page.locator("#probe summary").click();
      await page.locator("#sample").click();
      await page.locator("#clip").waitFor({state:"visible"});
      assert.match(await page.locator("#heard").textContent(),/Ordre reconeguda/);
      await page.waitForFunction(()=>document.querySelector("#clip").duration>0.5);
      await page.screenshot({path:join(root,"build/previews/bridge-voice.png"),fullPage:true});
    }
    await page.locator("#start").click();
    await page.locator("#active").waitFor({state:"visible"});
    await page.locator("#stop").click();
    await page.locator("#settings").waitFor({state:"visible"});
    await page.locator("#engine").selectOption("local");
    await page.locator("#url").fill(local);
    await page.locator("#checkModel").click();
    await page.locator("#available").waitFor({state:"visible"});
    assert.equal(await page.locator("#available").inputValue(),"qwen3:4b-instruct");
    assert.equal(await page.locator("#obtain").isVisible(),false);
    await page.locator("#model").fill("missing-fixture");
    await page.locator("#start").click();
    await page.getByText("Aquest model no figura",{exact:false}).waitFor();
    await page.locator("#model").fill("qwen3:4b-instruct");
    await page.setViewportSize({width:346,height:810});
    assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
    await page.locator("#start").click();
    await page.locator("#active").waitFor({state:"visible"});
    await page.locator("#bookBox summary").first().click();
    await page.locator("#bookOpen").click();
    await page.locator("#bookS").fill("Llet i plàtans");
    await page.locator("#bookM").fill("Exemple sintètic");
    await page.locator("#bookE").fill("Fira de la ciència");
    await page.locator("#bookSave").click();
    await page.getByText("Llibreta desada.",{exact:true}).waitFor();
    await page.locator("#bookS").fill("");
    await page.locator("#bookOpen").click();
    await page.waitForFunction(()=>document.querySelector("#bookS").value==="Llet i plàtans");
    assert.equal(await page.locator("#bookShare").isChecked(),false);
    assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
    await page.locator("#book details summary").click();
    await page.locator("#eventWhen").fill("2027-01-03T11:00");
    const ical=page.waitForEvent("download");
    await page.locator("#eventExport").click();
    const event=await ical;
    assert.ok((await readFile(await event.path(),"utf8")).includes("SUMMARY:Fira de la ciència"));
    await page.locator("#bookBox summary").first().click();
    await page.locator("#pair").click();
    await page.locator("#paired").waitFor({state:"visible"});
    assert.equal(new URL(page.url()).hash,"#config");
    assert.equal(await page.locator("#bridge").evaluate(x=>x.files.length),0);
    await page.locator("#ssid").fill("Xarxa sintètica");
    await page.locator("#pair").click();
    await page.waitForFunction(()=>window.log?.closed);
    const keys=await page.evaluate(()=>Object.keys(window.log.data).sort());
    assert.deepEqual(keys,["bridge","password","ssid","utc"]);
    assert.ok(await page.evaluate(()=>log.data.bridge.host==="127.0.0.1" &&
       log.data.bridge.ca.startsWith("-----BEGIN CERTIFICATE-----") && log.data.bridge.token.length===43));
    assert.deepEqual(leaks,[]);assert.deepEqual(errors,[]);
    const saved=JSON.parse(await readFile(join(home,"selection.json"),"utf8"));
    assert.deepEqual(Object.keys(saved).sort(),["engine","host","model","port","session","url","voice"]);
    await page.goto(url.origin+"/");
    await page.locator("#stop").click();
    await page.locator("#settings").waitFor({state:"visible"});
  }finally{
    await browser.close();
    ctl.kill("SIGINT");await exit;
    await rm(home,{recursive:true,force:true});
  }
});
