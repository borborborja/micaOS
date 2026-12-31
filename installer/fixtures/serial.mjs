import {provision,labRoutes,wireless,archive} from "./transfer.mjs";
import {createServer} from "node:net";
import {once} from "node:events";
import {strict as assert} from "node:assert";
import {laboratory} from "./live.mjs";

// A test-only cable. The guest runs its real console, configuration decoder,
// SHA-256, Studio exchanges, LittleFS and NVS. Tests never request a host port.
const cable=createServer();
const connection=once(cable,"connection");
cable.listen(process.argv[2]);await once(cable,"listening");console.log("READY");
const [peer]=await connection,stdin=[];
for await(const chunk of process.stdin)stdin.push(chunk);
const {digest,link}=JSON.parse(Buffer.concat(stdin));
const standalone=process.env.MICA_STATIC_LAB==="1"?digest:null;
let commandCount=0,config=0,approvals=0,mode="bad-hash",links=0;
try{
  await laboratory(async({page,tap,screen,tab})=>{
    await provision({page,tap,tab,staged:standalone?link:null});
    const select=async()=>{
      await tab("transfer");await page.uncheck("#copy-face10");await page.check("#copy-wifi");await page.check("#copy-house");await page.check("#copy-bridge");
      assert(!await page.isChecked("#copy-tasks"));await page.check("#copy-tasks");
    };
    await select();
    const review=async()=>{
      await page.click("#inspect");
      await page.waitForFunction(()=>!document.querySelector("#review").hidden||document.querySelector("#usbReport").classList.contains("bad"));
    };
    await review();
    assert.match(await page.textContent("#usbReport"),/empremta/);
    assert.equal(config,0);assert.equal(links,0);
    mode="good";
    await review();assert(await page.isVisible("#review"),await page.textContent("#usbReport"));
    assert.equal(config,0);assert.equal(links,0);
    await screen("usb-review");await page.click("#cancelUSB");await page.locator("#inspect").waitFor();
    assert.equal(config,0);assert.equal(links,0);
    await page.click("#connectUSB");
    await page.locator("#pkMode").filter({hasText:"USB"}).waitFor();
    const choices=await page.evaluate(()=>window.portsChosen);
    await tab("catalogue");
    await page.locator("#store:not([inert]) #shop-app").waitFor();
    assert.equal(await page.getAttribute("#toWrist","aria-pressed"),"true");
    await select();
    await review();assert(await page.isVisible("#review"),await page.textContent("#usbReport"));
    await page.click("#transfer");
    await page.locator("#inspect").waitFor({timeout:118000});
    const result=await page.textContent("#usbReport");
    assert.match(result,/Configuració rebuda/);
    assert.equal(await page.evaluate(()=>window.portsChosen),choices);
    assert.equal(config,2);assert.equal(approvals,9);assert.equal(links,standalone?0:1);
    console.log("Serial console ·",commandCount,"writes, modified digest refused, preview cancelled, nine approved updates including Pomodoro, Tasques, opt-in list, MICA2 app, remapped face and BOOT readback OK");
    await screen("usb-done");
    await page.click("#disconnectUSB");
    await page.locator("#connectUSB:enabled").waitFor();
    await page.click("#usbNetworks summary");
    await wireless({page,box:page.locator("#usbWifiBody"),screen,kind:"usb"});
    await archive({page,box:page.locator("#usbBackup"),screen,kind:"usb"});
    await page.click("#leaveWifiUSB");
    await page.locator("#leaveWifiUSB").waitFor({state:"hidden"});
    assert.equal(approvals,15);
    assert.equal(await page.locator("#usbWifiBody .wnName").count(),0);
  },{standalone,timeout:17000,before:async page=>{
    if(!standalone)await labRoutes(page,digest,link,()=>links++);
    await page.exposeFunction("writeMicaConsole",async raw=>{
      const limit=raw.startsWith("mica w0")?4*277:512;
      assert(raw.endsWith("\n")&&raw.length<=limit&&raw.trim().split("\n").every(s=>s.length<=63&&s.startsWith("mica ")));
      commandCount++;
      if(raw==="mica begin\n")config++;
      if(!peer.write(raw))await once(peer,"drain");
    });
    let pending="";
    // UART and socket chunks are allowed to split a UTF-8 glyph.
    peer.setEncoding("utf8");
    peer.on("data",chunk=>{
      pending+=chunk;
      const lines=pending.split("\n");pending=lines.pop();
      for(const row of lines){
        if(!row.trim())continue;
        if(/^MICA WEB @[0-9a-f]{8}\?/.test(row))approvals++;
        const value=mode==="bad-hash"&&row.startsWith("MICA IMAGE ")?"MICA IMAGE "+"0".repeat(64):row;
        page.evaluate(s=>window.readMicaConsole(s),value+"\n").catch(()=>{});
      }
    });
    await page.addInitScript(()=>{
      let dest;
      window.readMicaConsole=msg=>{
        const bytes=new TextEncoder().encode(msg);
        const cut=bytes.findIndex(x=>x>=128)+1;
        if(cut)dest?.enqueue(bytes.slice(0,cut));
        dest?.enqueue(bytes.slice(cut));
      };
      const port={
        async open(){
          this.readable=new ReadableStream({start(c){dest=c},cancel(){dest=null}});
          this.writable=new WritableStream({write(b){return window.writeMicaConsole(new TextDecoder().decode(b))}});
        },
        async close(){dest=null},
        async setSignals(){}
      };
      window.portsChosen=0;
      Object.defineProperty(navigator,"serial",{value:{requestPort:async()=>{window.portsChosen++;return port}}});
    });
  }});
}finally{peer.destroy();cable.close()}
