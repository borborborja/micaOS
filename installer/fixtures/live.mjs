import {chromium} from "playwright-core";
import {strict as assert} from "node:assert";
import {spawn} from "node:child_process";
import {createInterface} from "node:readline";
import {mkdir,mkdtemp,rm,writeFile,readFile} from "node:fs/promises";
import {join,resolve} from "node:path";
import {tmpdir} from "node:os";
import {fileURLToPath,pathToFileURL} from "node:url";
export const root=fileURLToPath(new URL("../../",import.meta.url));
export async function laboratory(fn,{before,mac,standalone,flags=[],model,timeout=14000,viewport={width:1400,height:940}}={}){
  const home=await mkdtemp(join(tmpdir(),"mica-web-"));
  const native=process.env.MICA_PANEL_BINARY;
  const args=native?[]:["-B",join(root,"tools/openclaw/panel.py")];
  const base=join(home,"panel");
  await mkdir(base);
  if(mac){
    await mkdir(join(home,".openclaw"));
    await writeFile(join(home,".openclaw","openclaw.json"),JSON.stringify({gateway:{mode:"remote",remote:mac}}),{mode:0o600});
  }
  if(model)await model(base);
  const errors=[],leaks=[];
  let proc,exit,address;
  if(standalone){
    // Exercise the file:// controller without starting the loopback helper.
    // The test firmware in QEMU uses its own (instrumented) image digest.
    const html=await readFile(join(root,"build/Installa-micaOS.html"),"utf8");
    assert(/^[a-f0-9]{64}$/.test(standalone)&&/const BOARD_HASH="[a-f0-9]{64}"/.test(html));
    const file=join(home,"Installa-micaOS.html");
    await writeFile(file,html.replace(/const BOARD_HASH="[a-f0-9]{64}"/,'const BOARD_HASH="'+standalone+'"'));
    address=pathToFileURL(file);
    address.hash="gestiona";
  }else{
    proc=spawn(native||process.env.MICA_WEB_PYTHON||join(root,"build/openclaw-tests/bin/python"),
    [...args,"--no-browser","--web","--home",base,"--installer",join(root,"build/Installa-micaOS.html")],
    {stdio:["ignore","pipe","pipe"],cwd:root,env:{...process.env,HOME:home,OPENCLAW_HOME:home}});
  exit=new Promise(ok=>proc.once("exit",ok));
  const read=createInterface({input:proc.stdout});
  address=new Promise(resolve=>{
    read.on("line",s=>{if(s.startsWith("http://127.0.0.1:"))resolve(new URL(s))});
    proc.once("exit",()=>resolve(null));
  });
  proc.stderr.on("data",msg=>{if(msg.includes("Traceback"))errors.push("Python exception")});
  }
  let browser,page;
  try{
    browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined,args:[
      "--use-fake-device-for-media-stream","--use-fake-ui-for-media-stream",
      // Chromium exposes Web Bluetooth as experimental on Linux.
      // Keep the flag on the test browser. CDP supplies the isolated adapter.
      "--enable-blink-features=WebBluetooth",...flags]});
    const url=await address;assert(url&&(standalone?url.protocol==="file:":url.pathname==="/mica"));
    page=await browser.newPage({viewport});
    page.setDefaultTimeout(timeout);
    page.on("pageerror",e=>errors.push(e.message.slice(0,170)));
    page.on("console",m=>{if(m.type()==="error"&&/Content Security Policy|viola.*directive/.test(m.text()))errors.push("CSP violation")});
    page.on("request",r=>{
      const allowed=standalone?r.url().split("#")[0]===url.href.split("#")[0]:r.url().startsWith(url.origin+"/");
      if(!allowed&&!r.url().startsWith("blob:"+url.origin+"/"))leaks.push(new URL(r.url()).protocol);
    });
    if(before)await before(page,url);
    await page.goto(url.href);
    await page.waitForFunction(()=>document.querySelector("#screen").dataset.state||!document.querySelector("#issue").hidden||false);
    assert.equal(await page.textContent("#issue"),"");
    const tab=async id=>{
      if(["studio","home","apps","catalogue","backup","arrange"].includes(id)){
        await page.locator("#pkNav [data-tab=start]").click();
        return page.locator(id==="home"?"#pkHouse":"#pkBoard [data-action="+(id==="studio"?"workshop":id)+"]").click();
      }
      if(id==="transfer"){
        await page.locator("#connectDevice").click();
        return page.locator('#transports [data-tab="transfer"]').click();
      }
      return page.locator('nav [data-tab="'+id+'"],header [data-tab="'+id+'"]').first().click();
    };
    const tap=async(x,y,ms=90)=>{
      const b=await page.locator("#screen").boundingBox();
      await page.mouse.move(b.x+x*b.width/466,b.y+y*b.height/466);
      await page.mouse.down();await page.waitForTimeout(ms);await page.mouse.up();await page.waitForTimeout(140);
    };
    const screen=async name=>page.screenshot({path:join(root,"build/previews/web-"+name+".png"),fullPage:true});
    const ready=async()=>page.waitForFunction(()=>document.querySelector("#screen").dataset.state);
    await fn({page,tab,tap,screen,ready,base,url,browser,errors,leaks});
    assert.deepEqual(errors,[]);assert.deepEqual(leaks,[]);
  }catch(e){
    if(errors.length)console.error(errors);
    if(page&&!page.isClosed())await page.screenshot({path:join(root,"build/previews/web-test-failure.png"),fullPage:true}).catch(()=>{});
    throw e;
  }finally{
    await browser?.close();
    if(proc){proc.kill("SIGTERM");await exit}
    await rm(home,{recursive:true,force:true});
  }
}
