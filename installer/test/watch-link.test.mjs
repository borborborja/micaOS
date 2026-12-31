// Real browser UI and isolated Web Bluetooth chooser, with an in-memory
// USB port for framing. No host peripherals, cloud services or real files.
import {test} from "node:test";
import assert from "node:assert/strict";
import {readFile} from "node:fs/promises";
import {fileURLToPath} from "node:url";
import {crc32} from "node:zlib";
import {chromium} from "playwright-core";
import {central} from "../fixtures/gatt.mjs";

const app=new URL(process.env.MICA_SITE_TEST==="1"?"../../build/site/Mica-Web.html":"../../build/Mica-Web.html",import.meta.url);
const source=await readFile(app,"utf8");
const digest=source.match(/const BOARD_HASH="([a-f0-9]*)"/)[1];
const word=n=>{const b=Buffer.alloc(4);b.writeUInt32LE(n);return b};
async function setup(t,cable,language=""){
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined,args:['--enable-blink-features=WebBluetooth']});
  const p=await browser.newPage({viewport:{width:375,height:812}});
  const errors=[];p.setDefaultTimeout(7500);
  p.on("pageerror",err=>errors.push(err.message));
  p.on("request",r=>{if(/^https?:/.test(r.url()))errors.push(r.url().slice(0,40))});
  t.after(async()=>{await browser.close();assert.deepEqual(errors,[])});
  const board={hash:digest,history:[],flags:[],saved:{},refuse:false,commands:[],clips:[]};
  const item=JSON.stringify({name:"Rellotge",raise:1,aod:1,idle:1,dark:0,volume:62,brightness:5,
    lang:2,zone:1,speech:2,city:"",shortcut:0,triple:11,hold:13,order:1,lockMinutes:30,ssid:"excluded",wifi0:{password:"excluded"}});
  let files,mode,writing,seq,received,id;
  function packet(bytes){
    if(bytes[0]===37){
      const response=Buffer.alloc(69);
      bytes.copy(response,0,0,6);response.writeUInt32LE(17,6);
      response[18]=1;response[19]=1;response[64]=26;response.writeInt32LE(-1,65);return response;
    }
    const op=String.fromCharCode(bytes[1]),payload=bytes.subarray(10);
    const reply=(status=0,data=Buffer.alloc(0))=>Buffer.concat([bytes.subarray(0,10),Buffer.of(status),data]);
    if(bytes[0]!==126||bytes.length>(cable?266:172))errors.push("Invalid frame");
    board.history.push(op);
    if(op==="V")return reply(0,Buffer.concat([word(900015),word(board.beta||9),Buffer.of(1)]));
    if(op==="G"||op==="P"){
      mode=op;seq=0;id=bytes.readUInt32LE(2);board.flags.push(payload[0]);
    }
    if(id!==bytes.readUInt32LE(2)||bytes.readUInt32LE(6)!==seq++)errors.push("Session mismatch "+op);
    switch(op){
      case "G":
        files=[["settings.json",Buffer.from(item)]];
        if(payload[0]===1)files.push(["R001.pcm",Buffer.alloc(360,22)],...board.clips);
        return reply(1);
      case "P":return reply(1);
      case "?":return reply(board.refuse?2:0);
      case "I":
        if(!files.length)return reply(6);
        received=Buffer.alloc(0);
        return reply(0,Buffer.concat([word(files[0][1].length),Buffer.from(files[0][0])]));
      case "R":{
        const part=files[0][1].subarray(received.length,received.length+(cable?1024:160));
        received=Buffer.concat([received,part]);return reply(0,part);
      }
      case "W":writing=payload;received=Buffer.alloc(0);return reply();
      case "D":received=Buffer.concat([received,payload]);return reply();
      case "F":
        if(mode==="G")files.shift();
        else{
          if(received.length!==writing.readUInt32LE(0)||crc32(received)!==writing.readUInt32LE(4))errors.push("Bad write");
          board.saved[writing.subarray(8).toString()]=received;
        }
        return reply(0,word(crc32(received)));
      case "E":case "X":return reply();
      default:errors.push("Unexpected "+op);return reply(5);
    }
  }
  if(cable){
    const inbox=[];
    let payload,token,checksum,length,apps=[];
    const hex=bytes=>crc32(bytes).toString(16).padStart(8,"0");
    const studio=q=>{
      let parts=[],ack=[];
      for(const line of q.split("\n")){
        const m=/^mica w(\d+)([+=])(.+)$/.exec(line);
        assert(m&&Number(m[1])===parts.length);
        parts.push(Buffer.from(m[3],"base64"));
        if(m[2]!== "=")continue;
        const bytes=Buffer.concat(parts),data=bytes.toString("latin1");
        parts=[];ack.push("MICA WEB OK");
        const key=data.slice(2,10),send=row=>inbox.push("MICA WEB @"+key+row);
        assert(/^@.[0-9a-f]{8}/.test(data));
        if(data[1]==="?"){
          send("H|0|854324|9000|7400|4200000|"+apps.length+"|0|0|1|0|3");
          apps.forEach(send);send("=");
        }else if(data[1]==="K"){
          const row="K|4|0||0|-,-,-,-";
          send(row+"|"+hex(Buffer.from(row)));send("=");
        }else if(data[1]==="+"){
          assert.equal(data[10],"A");
          token=key;payload=Buffer.alloc(0);length=parseInt(data.slice(11,15),16);checksum=data.slice(15);
        }else if(data[1]===":"){
          assert.equal(key,token);assert.equal(parseInt(data.slice(10,14),16),payload.length);
          payload=Buffer.concat([payload,bytes.subarray(14)]);
        }else if(data[1]==="="){
          assert.equal(key,token);assert.equal(length,payload.length);assert.equal(checksum,hex(payload));
          board.app=payload;
          apps=["A|0|llengua|1|"+length+"|"+checksum+"|Paraules|4"];
          send("?");send("+");
        }else errors.push("Unknown Studio operation "+data[1]);
      }
      assert.equal(parts.length,0);
      board.window=Math.max(board.window||0,ack.length);
      return ack.join("\n");
    };
    await p.exposeFunction("serial",async(q,v)=>{
      board.commands.push(q);
      if(q==="mica status")return "MICA "+(board.version||v)+" ready clock=1 wifi=0 ai=0 lock="+Number(!!board.locked)+" battery=67 flash=33554432 ram=8388608 rec=1 ota=0 nvs=1 radio=0";
      if(q==="mica image")return "MICA IMAGE "+board.hash;
      if(q==="mica w")return "MICA WEB 1";
      if(q==="mica wv")return "MICA WEB "+(board.limit||4);
      if(q==="mica w?")return inbox.shift()||"MICA WEB -";
      if(q==="mica w!")return "MICA WEB OK";
      if(q.startsWith("mica w0"))return studio(q);
      if(q==="mica begin"){board.config="";return "MICA READY"}
      if(q.startsWith("mica +")){board.config+=q.slice(6);return "MICA CHUNK "+board.config.length}
      if(q==="mica end")return "MICA SAVED";
      if(!q.startsWith("mica b")){errors.push(q);return "MICA ERR unknown"}
      const data=Buffer.concat(q.split("\n").map(line=>Buffer.from(line.slice(9),"base64")));
      return "MICA BK "+packet(data).toString("base64");
    });
    await p.addInitScript(()=>{
      let port;
      window.usage={requested:0,opened:0,closed:0};
      window.unplug=()=>port.dispatchEvent(new Event("disconnect"));
      Object.defineProperty(navigator,"serial",{value:{async requestPort(){
        window.usage.requested++;
        if(!port||window.swap)port=Object.assign(new EventTarget(),{
          async setSignals(){},async close(){window.usage.closed++},
          async open(){
            window.usage.opened++;
            let stream;
            this.readable=new ReadableStream({start(c){stream=c}});
            this.writable=new WritableStream({async write(bytes){
              const reply=await window.serial(new TextDecoder().decode(bytes).trim(),document.getElementById("build").textContent);
              const data=new TextEncoder().encode(reply+"\r\n");
              stream.enqueue(data.slice(0,8));stream.enqueue(data.slice(8));
            }});
          }
        });
        return port;
      }}});
    });
  }else{
    board.gatt=await central(p,async(op,bytes)=>{
      if(op!=="write")return 0;
      const command=bytes.toString();
      if(command==="H?")await board.gatt.notify(Buffer.from("H1002:Rellotge"));
      else if(/^@I[a-f0-9]{8}$/.test(command)){
        const key="@"+command.slice(2);
        await board.gatt.notify(Buffer.from(key+"I|1|"+board.version+"|1|0|1|67|"+board.hash));
        await board.gatt.notify(Buffer.from(key+"="));
      }else await board.gatt.notify(packet(bytes));
      return 0;
    });
  }
  await p.goto(app.href+(language?"?lang="+language:""));
  await p.locator("body.direct #transports").waitFor();
  board.version=await p.locator("#version").textContent();
  const action=async key=>{await p.click("#pkNav [data-tab=start]");await p.click("[data-action="+key+"]")};
  const read=id=>p.click("#"+id+" ."+(cable?"linkUSB":"linkBLE"));
  return {p,board,action,read};
}
async function download(p,id){
  const pending=p.waitForEvent("download");
  await p.click("#"+id);return readFile(await (await pending).path());
}
for(const cable of [true,false])test((cable?"USB":"Bluetooth")+" · wrist permissions, real destination, selective restore and disconnect",
  {skip:!digest&&"Compile the watch first"},async t=>{
  const {p,action,board,read}=await setup(t,cable);
  await action("backup");
  await p.check("#grabFiles");await read("readFromWatch");
  await p.locator("#copyZIP").waitFor();
  assert.deepEqual(board.flags,[1]);assert.equal(await p.locator("#copyJSON").count(),1);
  const json=JSON.parse(await download(p,"copyJSON"));
  assert.equal(json.watch.name,"Rellotge");assert.doesNotMatch(JSON.stringify(json),/excluded|lockMinutes/);
  const zip=await download(p,"copyZIP");
  await p.setInputFiles("#copyFile",{name:"Mica.zip",mimeType:"application/zip",buffer:zip});
  await p.check('#copyReview input[value="R001.pcm"]');
  assert.equal(await p.locator("#copyReview input:checked").count(),1);
  p.once("dialog",d=>d.accept());await p.click("#copyApply");
  await p.getByText("Ajustos restaurats al rellotge.",{exact:true}).waitFor();
  assert.deepEqual(board.flags,[1,1]);
  assert.deepEqual(board.saved,{"R001.pcm":Buffer.alloc(360,22)});
  await action("display");
  if(cable)await p.click("#settingsDevice");
  await read("watchSettingsLinks");
  await p.locator('#watchOptions input[name="raise"]').uncheck();
  assert.equal(await p.locator('#watchOptions input[name="city"]').count(),0);
  p.once("dialog",d=>d.accept());await p.click("#savePhysical");
  await p.locator("#linkNotice").filter({hasText:"Ajustos confirmats"}).waitFor();
  assert.deepEqual(JSON.parse(board.saved["settings.json"]),{raise:0});
  assert.deepEqual(board.flags,[1,1,0,0]);
  board.refuse=true;
  await p.check('#watchOptions input[name="raise"]');
  p.once("dialog",d=>d.accept());await p.click("#savePhysical");
  await p.locator("#linkNotice").filter({hasText:"rebutjat"}).waitFor();
  assert.deepEqual(JSON.parse(board.saved["settings.json"]),{raise:0});
  if(cable){
    await p.evaluate(()=>{window.swap=true});
    p.once("dialog",d=>d.accept());await p.click("#savePhysical");
    await p.locator("#linkNotice").filter({hasText:"El port ha canviat"}).waitFor();
    assert.equal(board.flags.length,5);
  }else{
    await p.locator("#watchOptions button").filter({hasText:"Desfés"}).click();
    await p.click("#pkNav [data-tab=start]");
    await p.check("#keepWeb");
    await p.click("#bleTab");assert(await p.isChecked("#keepWeb"));
    await action("diagnosis");
    const report=JSON.parse(await download(p,"webLogs"));
    assert.equal(report.log.events[0].event,"Error de micròfon");assert.equal(report.log.events[0].value,-1);
    board.refuse=false;
    await action("backup");await read("readFromWatch");
    await p.getByText("Mica física · Rellotge",{exact:true}).waitFor();
    await board.gatt.drop();
    await p.locator("#linkNotice").filter({hasText:"perdut"}).waitFor();
    assert.equal(await p.locator("#copyJSON").count(),0);
    assert(!await p.isChecked("#keepWeb"));
  }
  assert.equal(await p.locator('#name').inputValue(),"Mica");
});
const canUpdate=source.includes('"release": "MFkw')||source.includes('"pocket": "MFkw');
for(const [beta,hash] of [
  [8,"4c1d85fbdf5a8793064b294ff858aed928c094131eacbdbb0b20534c2c312faf"],
  [9,"20bedc44aad5878acb72c7c5e60b9b26420c06c1a9044ad37e198c0a47e6be76"],
  [10,"c2bce6226176f428a4a8e2e043df43a39d1b2d6fc9ff1c886386bc25b18e254b"],
  [11,"9e4999391fa9a5715d603bcc8ab458c1b26561272038af6d3dfcab3bc1a1d527"],
  [12,"33fbd2449606679caaaac87ce3e85e412889a7b4058b7a6d9b3de7151a382bb1"],
  [13,"f6e68c9df01788756d611b7b5716dd639d4da02f9cfd9563680a165730ff630d"],
  [14,"c6866ad3c4243eeb24e435c99491d055047f679b9958697e63b0b31371bb6084"],
  [15,"3a6079315fd4b570ec3fc44e53361d83c812d2d60797184b0e4f3a2b1580e09d"],
  [16,"5cce4ecf8a890e1e2c540ee5e12c3293df632d7212467998710961fc9418e41f"],
  [17,"14d64bb7b560b3591b5624aaa9daf921e5159891fb9578e7f583886ae208ba1a"],
  [18,"69abfa6091ce923b19d96aa1e6c533783e941834883e3057153bd6e5b6553db4"],
  [19,"4bc0bd03d0be3324709de5fb02a9479d6c3a19f68bb9d266d9d93f07101791ec"],
  [20,"3768e8470b6a1c8e978ef243fb27c7ae2e671bf1b103e3447f17d0d4e207a1ac"]
])for(const cable of [true,false])test((cable?"USB":"Bluetooth")+" · signed Pocket beta "+beta+" is only accepted for updates",
  {skip:!canUpdate&&"Requires a populated OTA key"},async t=>{
  const {p,board,action}=await setup(t,cable);
  board.version="0.9.0-rc15";board.hash=hash;board.beta=beta;
  await action("update");
  await p.click(cable?"#fwUSB":"#fwBLE");
  await p.locator("#fwTransfer").filter({hasText:"beta "+beta}).waitFor();
  assert.deepEqual(board.history,["V"]);
  if(!cable)await p.locator("#fwBLE").filter({hasText:"Connecta"}).waitFor();
  if(cable){
    await action("backup");await p.click("#readFromWatch .linkUSB");
    await p.locator("#linkNotice").filter({hasText:"no coincideix"}).waitFor();
    assert.deepEqual(board.history,["V"]);
  }
});

for(const cable of [true,false])for(const unknown of ["version","hash"])
  test((cable?"USB":"Bluetooth")+" · refuse an unrecognised beta "+unknown+" before the OTA handshake",
  {skip:!canUpdate&&"Requires a populated OTA key"},async t=>{
    const {p,board,action}=await setup(t,cable);
    board.version=unknown==="version"?"0.9.0-rc14":"0.9.0-rc15";
    board.hash=unknown==="hash"?"f".repeat(64):"3768e8470b6a1c8e978ef243fb27c7ae2e671bf1b103e3447f17d0d4e207a1ac";
    await action("update");
    await p.click(cable?"#fwUSB":"#fwBLE");
    await p.locator("#fwTransfer").filter({hasText:"no coincideix"}).waitFor();
    assert.deepEqual(board.history,[]);
  });

const usbOnly={skip:!digest&&"Compile the watch first"};
for(const [language,cancel,summary,first,connected] of [
  ["es","Cancelar revisión","Aplica los ajustes de","Sincroniza la hora del ordenador.","sigue conectada"],
  ["en","Cancel review","Apply settings for","Sync the time with your computer.","still connected"]
])test("USB session · "+language+" localises the review and keeps the profile name literal",
  {skip:process.env.MICA_SITE_TEST!=="1"&&"Needs the signed website bundle"},async t=>{
    const {p,board}=await setup(t,true,language);
    const name="Desa $& {0}";
    await p.click("#pkNav [data-tab=settings]");
    await p.fill("#name",name);await p.click("#apply");
    await p.click("#pkNav [data-tab=start]");
    await pairUSB(p);await p.click("#usbTab");
    await p.click("#inspect");await p.locator("#transfer").waitFor();
    assert.equal(await p.textContent("#cancelUSB"),cancel);
    assert.equal(await p.textContent("#review li:first-child"),first);
    assert((await p.textContent("#review")).includes(summary+" "+name));
    await p.click("#cancelUSB");
    assert((await p.textContent("#usbReport")).includes(connected));
    assert(!board.commands.includes("mica begin"));
    await p.click("#disconnectUSB");
  });
async function pairUSB(p){
  await p.click("#usbTab");await p.click("#connectUSB");
  await p.locator("#pkMode").filter({hasText:"USB"}).waitFor();
}
test("USB session · one choice, clock, backups, settings, unplug and fresh consent",usbOnly,async t=>{
  const {p,board,action,read}=await setup(t,true);
  await pairUSB(p);
  assert.deepEqual(board.commands,["mica status","mica image","mica w"]);
  assert.match(await p.textContent("#pkMeta"),/67 %/);
  assert.equal(await p.isVisible("#endSession"),true);
  await p.check("#keepWeb");
  await p.click("#bleTab");assert(await p.isDisabled("#connectBLE"));
  await p.click("#usbTab");assert(await p.isChecked("#keepWeb"));
  await p.click("#syncUSB");
  await p.locator("#cableReport").filter({hasText:"Hora sincronitzada i verificada"}).waitFor();
  assert.deepEqual(Object.keys(JSON.parse(Buffer.from(board.config,"base64"))),["utc"]);
  await action("backup");await read("readFromWatch");
  await p.locator("#copyJSON").waitFor();
  const copy=JSON.parse(await download(p,"copyJSON"));
  assert.equal(copy.watch.name,"Rellotge");assert.doesNotMatch(JSON.stringify(copy),/excluded|lockMinutes/);
  await action("display");await read("watchSettingsLinks");
  await p.uncheck('#watchOptions input[name="raise"]');
  p.once("dialog",d=>d.accept());await p.click("#savePhysical");
  await p.locator("#linkNotice").filter({hasText:"Ajustos confirmats"}).waitFor();
  assert.deepEqual(JSON.parse(board.saved["settings.json"]),{raise:0});
  assert.deepEqual(await p.evaluate(()=>window.usage),{requested:1,opened:1,closed:0});
  await p.check('#watchOptions input[name="raise"]');
  await p.evaluate(()=>window.unplug());
  await p.locator("#linkNotice").filter({hasText:"perdut"}).waitFor();
  assert.equal(await p.locator("#savePhysical").count(),0);
  assert.equal(await p.isChecked("#keepWeb"),false);
  assert.equal(await p.isVisible("#endSession"),false);
  assert.deepEqual(await p.evaluate(()=>window.usage),{requested:1,opened:1,closed:1});
  await p.click("#pkNav [data-tab=start]");
  await p.evaluate(()=>{window.swap=true});
  await pairUSB(p);await p.click("#endSession");
  await p.waitForFunction(()=>window.usage.closed===2);
  assert.equal(board.commands.at(-1),"mica w");
  assert.deepEqual(board.flags,[0,0,0]);
});
test("USB session · cancel and expiry discard only the review, with no second chooser or write",usbOnly,async t=>{
  const {p,board}=await setup(t,true);
  await pairUSB(p);await p.click("#usbTab");
  assert.equal(await p.textContent("#cableReport"),"Connexió USB verificada.");
  assert(!await p.isVisible("#usbReviewHelp"));
  const review=async()=>{
    await p.click("#inspect");await p.locator("#transfer").waitFor();
    assert(!await p.isVisible("#cableReport"));
    assert(await p.isDisabled("#syncUSB"));
    assert(await p.isDisabled("#disconnectUSB"));
    assert.equal(await p.textContent("#cancelUSB"),"Cancel·la la revisió");
  };
  await review();await p.click("#cancelUSB");
  await p.locator("#usbReport").filter({hasText:"continua connectada"}).waitFor();
  assert(!await p.isVisible("#transfer"));
  await p.clock.install();
  await review();await p.clock.fastForward(120001);
  await p.locator("#usbReport").filter({hasText:"Torna a revisar els canvis"}).waitFor();
  assert.equal(await p.locator("#review li").count(),0);
  assert(!board.commands.includes("mica begin"));
  assert.deepEqual(await p.evaluate(()=>window.usage),{requested:1,opened:1,closed:0});
  await p.click("#syncUSB");
  await p.locator("#cableReport").filter({hasText:"Hora sincronitzada i verificada"}).waitFor();
  assert(!await p.isVisible("#usbReport"));
  await p.click("#disconnectUSB");
  await p.waitForFunction(()=>window.usage.closed===1);
  assert(await p.isVisible("#usbReviewHelp"));
});
test("USB session · unplug while reviewing cancels the plan before selecting another port",usbOnly,async t=>{
  const {p,board}=await setup(t,true);
  await pairUSB(p);await p.click("#usbTab");
  await p.click("#inspect");
  await p.locator("#transfer").waitFor();
  await p.evaluate(()=>window.unplug());
  await p.waitForFunction(()=>window.usage.closed===1);
  assert(!await p.isVisible("#transfer"));
  assert(!await p.isVisible("#usbReport"));
  assert.equal(await p.locator("#review li").count(),0);
  await p.evaluate(()=>{window.swap=true});
  await pairUSB(p);await p.click("#usbTab");
  assert(!await p.isVisible("#transfer"));
  assert(!await p.isVisible("#usbReport"));
  assert(!board.commands.includes("mica begin"));
  await p.click("#disconnectUSB");
  await p.waitForFunction(()=>window.usage.closed===2);
});
test("USB · one-time diagnostic read contains no simulator profile or event log",usbOnly,async t=>{
  const {p,board,action}=await setup(t,true);
  await action("diagnosis");
  const report=JSON.parse(await download(p,"webLogsCable"));
  assert.equal(report.link,"usb");assert.equal(report.log,null);
  assert.equal(report.watch.version,board.version);assert.equal(report.watch.battery,67);
  assert.equal(Object.hasOwn(report.watch,"ssid"),false);
  assert.deepEqual(board.commands,["mica status","mica image","mica w"]);
  assert.deepEqual(await p.evaluate(()=>window.usage),{requested:1,opened:1,closed:1});
});
test("USB · the exact installed release is identified before any OTA write",
  {skip:process.env.MICA_SITE_TEST!=="1"&&"Needs the signed website bundle"},async t=>{
  const {p,board,action}=await setup(t,true);
  await pairUSB(p);await action("update");
  await p.setInputFiles("#fwFile",fileURLToPath(new URL("latest.mica",app)));
  await p.locator("#fwReview").filter({hasText:"ja té aquesta versió"}).waitFor();
  assert(await p.isDisabled("#fwUSB"));
  assert.deepEqual(board.commands,["mica status","mica image","mica w"]);
  await p.evaluate(()=>window.unplug());
  await p.waitForFunction(()=>window.usage.closed===1);
  assert(await p.isEnabled("#fwUSB"));
  assert.doesNotMatch(await p.textContent("#fwReview"),/ja té aquesta versió/);
});
for(const denial of ["locked","wrong image"])test("USB session · no changes when "+denial,usbOnly,async t=>{
  const {p,board}=await setup(t,true);
  if(denial==="locked")board.locked=true;else board.hash="1".repeat(64);
  await p.click("#usbTab");await p.click("#connectUSB");
  await p.locator("#cableReport.bad").waitFor();
  await p.waitForFunction(()=>window.usage.closed===1);
  assert.deepEqual(board.commands,board.locked?["mica status"]:["mica status","mica image"]);
  assert(!await p.isVisible("#endSession"));assert(await p.isEnabled("#connectUSB"));
});
for(const limit of [1,4])test("USB session · catalogue delivery and BOOT app assignment, window "+limit,usbOnly,async t=>{
  const {p,board,action,read}=await setup(t,true);
  board.limit=limit;
  await pairUSB(p);await action("catalogue");
  await p.locator("#store:not([inert]) #shop-app").waitFor();
  assert.equal(await p.getAttribute("#toWrist","aria-pressed"),"true");
  const buffer=await readFile(new URL("../../apps/llengua.micaapp",import.meta.url));
  await p.setInputFiles("#shopFile",{buffer,name:"llengua.micaapp",mimeType:"application/octet-stream"});
  await p.click("#shopInstall");
  await p.locator("#shopInstall").filter({hasText:"Instal·lada"}).waitFor();
  assert.deepEqual(board.app,buffer);
  assert.equal(board.window,limit);
  await action("buttons");await read("watchSettingsLinks");
  await p.selectOption('#watchOptions [name="shortcut"]',"app.llengua");
  p.once("dialog",d=>d.accept());await p.click("#savePhysical");
  await p.locator("#linkNotice").filter({hasText:"Ajustos confirmats"}).waitFor();
  assert.deepEqual(JSON.parse(board.saved["settings.json"]),{shortcut:16,doubleApp:"llengua"});
  assert.deepEqual(await p.evaluate(()=>window.usage),{requested:1,opened:1,closed:0});
});
test("USB session · WAV, compact voice packets and marks stay in the tab",usbOnly,async t=>{
  const {p,board}=await setup(t,true);
  const clip=Buffer.alloc(16+53*41);
  clip.write("MICA");clip.set([1,2,41,20],4);clip[16+41*2]=1;
  board.clips=[["R009.mca",clip],["R032.mca",Buffer.of(1,2)],["slot-00.mw",Buffer.of(1,2)]];
  await pairUSB(p);await p.click("#pkNav [data-tab=notes]");
  await p.click("#readCableNotes");await p.locator("#cableRecordings button").first().waitFor();
  assert.match(await p.textContent("#cableNotesInfo"),/obrir · 1/);
  assert.equal(await p.locator("#cableRecordings button").count(),2);
  await p.locator("#cableRecordings button").filter({hasText:"R009"}).click();
  const ogg=await download(p,"fileOriginal");
  assert.equal(ogg.toString("ascii",0,4),"OggS");
  assert.equal(ogg.toString("ascii",28,36),"OpusHead");
  assert.equal(ogg.length,97+41*53+2*27);
  assert.equal(ogg.readUInt32LE(97+27+41*50+6),53*960);
  assert.match((await download(p,"fileMarks")).toString(),/1,40/);
  await p.click("#pkNav [data-tab=notes]");
  await p.locator("#cableRecordings button").filter({hasText:"R001"}).click();
  const wav=await download(p,"fileOriginal");
  assert.equal(wav.readUInt32LE(24),24000);assert.equal(wav.readUInt16LE(22),2);
  assert.deepEqual(wav.subarray(44),Buffer.alloc(360,22));
  await p.click("#pkNav [data-tab=start]");assert.equal(await p.locator("#cableRecordings button").count(),0);
  assert.deepEqual(board.flags,[1]);
});
