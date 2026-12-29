import {createServer} from "node:net";
import {once} from "node:events";
import {readFile} from "node:fs/promises";
import {createInterface} from "node:readline";
import {strict as assert} from "node:assert";
import {laboratory} from "./live.mjs";
import {central} from "./gatt.mjs";
import {provision,labRoutes,wireless,archive,installApp} from "./transfer.mjs";

const bus=createServer(),connection=once(bus,"connection");
bus.listen(process.argv[2]);await once(bus,"listening");console.log("READY");
const [peer]=await connection,stdin=[];
for await(const chunk of process.stdin)stdin.push(chunk);
const {digest,link}=JSON.parse(Buffer.concat(stdin));
const standalone=process.env.MICA_STATIC_LAB==="1"?digest:null;
let gatt,pending,links=0,writes=0,config=0,fragments=0,validated=false,notifications=Promise.resolve();
const channel=createInterface({input:peer});
channel.on("line",line=>{
  if(line.startsWith("A")){
    assert(pending);const fn=pending;pending=null;fn(Number(line.slice(1)));return;
  }
  assert.match(line,/^N[0-9a-f]{2,364}$/);
  const bytes=Buffer.from(line.slice(1),"hex");
  const raw=bytes.toString();
  assert(!raw.includes(link.token)&&!raw.includes("ExampleOnly")&&!raw.includes("micaOStest.localOnly"));
  notifications=notifications.then(()=>gatt.notify(bytes));
});
async function exchange(value){
  assert(!pending);
  const result=new Promise(done=>{pending=done});
  peer.write(value+"\n");
  return result;
}
const send=bytes=>exchange("W"+bytes.toString("hex"));
try{
  await laboratory(async({page,tap,screen,tab})=>{
    await provision({page,tap,tab,staged:standalone?link:null});
    await tab("ble");
    const report=async re=>{
      try{await page.locator("#bleReport").filter({hasText:re}).waitFor({timeout:26000})}
      catch(e){
        console.error("Stage",await page.textContent("#bleReport"),"GATT",gatt.history.slice(-7));throw e;
      }
    };
    await page.click("#connectBLE");await report(/Connexió establerta/);
    assert(validated&&gatt.history.includes("selected")&&gatt.history.includes("discovery"));
    assert.equal(config,0);assert.equal(links,0);
    await screen("ble-linked");
    await tab("agenda");
    const start=new Date(Date.now()+1200000).toISOString().replace(/[-:]/g,"").slice(0,15)+"Z";
    const events=["BEGIN:VCALENDAR","VERSION:2.0","BEGIN:VEVENT","UID:sample","DTSTART:"+start,
      "DURATION:PT30M","RRULE:FREQ=WEEKLY;COUNT=3","SUMMARY:Classe de prova","LOCATION:DO_NOT_SEND",
      "END:VEVENT","END:VCALENDAR"].join("\r\n");
    await page.setInputFiles("#mcFile",{name:"classe.ics",mimeType:"text/calendar",buffer:Buffer.from(events)});
    await page.locator("#mcStatus").filter({hasText:/3 cites/}).waitFor();
    page.once("dialog",d=>d.accept());await page.click("#mcSync");
    await page.locator("#mcSyncText").filter({hasText:/confirmat per Bluetooth/}).waitFor();
    assert.equal(await exchange("calendar"),0);
    page.once("dialog",d=>d.accept());await page.click("#mcClear");
    await page.locator("#mcSyncText").filter({hasText:/retirat/}).waitFor();
    assert.equal(await exchange("calendar-clear"),0);await tab("ble");
    console.log("Web Bluetooth · calendar read back on Xtensa, 3 recurring events, private location omitted, explicit withdrawal OK");
    await page.click("#watchFiles summary");
    await page.click("#listFiles");await page.locator("#watchFileStatus").filter({hasText:/Comparteix les notes/}).waitFor();
    assert.equal(await page.locator("#clipPicker option").count(),0);
    assert.equal(await exchange("consent"),0);
    await page.click("#listFiles");await page.locator("#clipPicker").waitFor();
    assert.match(await page.textContent("#clipPicker"),/Reunió/);
    await page.click("#readFileBLE");await page.locator("#fileReview").waitFor();
    const save=async id=>{
      const [file]=await Promise.all([page.waitForEvent("download"),page.click("#"+id)]);
      return readFile(await file.path());
    };
    const ogg=await save("fileOriginal");
    assert.equal(ogg.toString("ascii",0,4),"OggS");assert(ogg.length>2000&&ogg.includes("OpusHead"));
    assert.match((await save("fileMarks")).toString(),/^marca,mil·lisegons\n1,\d+\n$/);
    await page.waitForFunction(()=>document.querySelector("#filePlayer").duration>.9);
    await screen("ble-opus");
    assert.equal(await exchange("revoke"),0);
    await tab("ble");assert.equal(await page.locator("#clipPicker option").count(),0);
    console.log("Web Bluetooth · recording on emulated hardware, explicit watch access, Ogg Opus and cue export OK");
    await page.click("#quickBLE summary");await page.click("#bleTime");await report(/sincronitzat/);
    await page.click("#bleWear");await report(/mateixa esfera/);
    await page.click("#quickBLE summary");await page.click("#cloneBLE summary");
    await page.uncheck("#bt-copy-face10");
    for(const key of ["wifi","house","bridge","tasks"]){
      const option=page.locator("#bt-copy-"+key);
      assert(!await option.isChecked());await option.check();
    }
    await page.click("#reviewBLE");await report(/Encara no s’ha escrit/);
    assert.equal(config,0);assert.equal(links,0);
    await page.click("#cancelBLE");await report(/Revisió cancel·lada/);
    assert.equal(config,0);assert.equal(links,0);
    await page.click("#reviewBLE");await report(/Encara no s’ha escrit/);
    await screen("ble-review");
    await page.click("#writeBLE");
    await page.locator("#reviewBLE").waitFor({timeout:135000});
    assert.match(await page.textContent("#bleReport"),/Configuració rebuda/);
    assert.equal(links,standalone?0:1);assert.equal(config,2);assert(fragments>=325);
    await page.click("#cloneBLE summary");await page.click("#quickBLE summary");
    page.once("dialog",d=>d.accept());await page.click("#bleWear");await report(/Aparença verificada/);
    assert.equal(await page.textContent("#bleName"),"Mica lluna");
    await page.click("#bleWifi");
    await page.locator("#studio #connection").filter({hasText:/per a apps/}).waitFor();
    await wireless({page,box:page.locator("#studio #wifiRemote"),screen,kind:"ble"});
    await tab("backup");await page.click("#webBackupAuto");
    await archive({page,box:page.locator("#studio #backupRemote"),screen,kind:"ble"});
    await tab("ble");
    await page.click("#quickBLE summary");await page.click("#bleKeys");
    const box=page.locator("#studio");
    const connected=box.locator("#connection");
    await connected.filter({hasText:/per a apps/}).waitFor();
    assert.equal(await page.getAttribute("#toWrist","aria-pressed"),"true");
    const keys=box.locator("#physicalKeys");
    await keys.waitFor();
    assert.equal(await box.locator("#key-shortcut").inputValue(),"app.pot");
    assert.equal(await box.locator("#key-hold").inputValue(),"4");
    await box.locator("#key-triple").selectOption("12");
    assert.equal(await box.locator("#key-swipes").evaluate(e=>e.selectedIndex),2);
    await box.locator("#key-swipes").selectOption({index:1});
    await box.locator("#key-shortcut").selectOption("app.llanterna");
    await box.locator("#keySave").click();
    await box.locator("#status").filter({hasText:/Dreceres de BOOT verificades/}).waitFor();
    assert.equal(await box.locator("#key-triple").inputValue(),"12");
    assert.equal(await box.locator("#key-shortcut").inputValue(),"app.llanterna");
    assert.equal(await box.locator("#key-swipes").evaluate(e=>e.selectedIndex),1);
    assert.equal(config,3);
    await tab("ble");await page.click("#bleArrange");
    await box.locator("#arrangeEditor").waitFor();
    assert.equal(await page.getAttribute("#toWrist","aria-pressed"),"true");
    const deck=()=>box.locator(".deckRow").evaluateAll(rows=>rows.map(row=>row.dataset.code).join(""));
    const saveHome=async expected=>{
      assert.equal(await deck(),expected);
      await box.locator("#arrangeSync").click();
      await box.locator("#status").filter({hasText:"Inici sincronitzat i verificat"}).waitFor();
      assert.equal(await deck(),expected);
      assert.equal(await page.getAttribute("#screen","data-pages"),"0H125D3");
    };
    assert.equal(await deck(),"0H124D3");
    assert.match(await box.locator('.deckRow[data-code="4"]').textContent(),/Meridià/);
    await box.locator('.deckRow[data-code="D"] .deckHide').click();
    await box.locator('.deckRow[data-code="H"] .deckHide').click();
    await box.locator("#arrangeAdd").click();await box.locator("#arrangeWidgets").click();
    await box.locator('.deckChoice[data-code="W"]').click();await box.locator("#arrangeAdd").click();
    await box.locator('.deckRow[data-code="W"] .deckGrip').press("Home");
    await saveHome("W01243");
    await box.locator("#arrangeAdd").click();await box.locator('.deckChoice[data-code="H"]').click();
    await box.locator("#arrangeAdd").click();
    const first=box.locator('.deckRow[data-code="W"]'),grip=box.locator('.deckRow[data-code="4"] .deckGrip');
    await grip.dragTo(first,{targetPosition:{x:60,y:9}});
    assert.equal(await deck(),"4W0123H");
    // Drop the link before applying. The watch must keep W01243 and the
    // client may recover the draft only after identifying the same device.
    await notifications;await exchange("disconnect");await gatt.drop();
    await report(/esborrany de l’inici/);
    await tab("start");assert.match(await page.textContent("#arrangeWrist"),/continuar l’esborrany/);
    await page.click("#arrangeHome");await page.locator("#pendingWrist").waitFor();
    page.once("dialog",prompt=>prompt.dismiss());
    await page.click("#discardWrist");assert(await page.isVisible("#pendingWrist"));
    validated=false;await gatt.services();
    await page.click("#connectBLE");await report(/Connexió establerta/);
    assert(validated && gatt.history.filter(event=>event==="selected").length===2);
    await tab("start");await page.click("#arrangeHome");
    await box.locator("#arrangeEditor").waitFor();
    assert.equal(await page.getAttribute("#toWrist","aria-pressed"),"true");
    assert(!await box.locator("#arrangeSync").isDisabled());
    await saveHome("4W0123H");await screen("ble-home");
    await box.locator("#appsTab").click();
    const contents=box.locator("#installed"),capacity=box.locator("#capacity");
    assert.match(await contents.textContent(),/Gots d’aigua/);
    await screen("ble-workshop");
    await box.locator('[aria-label="Gestiona · Tasques"]').click();
    await box.locator("#taskRows").filter({hasText:"Pa i cafè"}).waitFor();
    await box.locator("#taskDone").click();
    await box.locator("#taskRows").filter({hasText:"Regar"}).waitFor();
    await box.locator('[aria-label="Reobre · Regar"]').click();
    await box.locator("#taskSave").click();
    await box.locator("#status").filter({hasText:/desada i verificada/}).waitFor();
    await box.locator("#taskExit").click();
    await box.locator("#taskEditor").waitFor({state:"hidden"});
    // Exiting the task editor starts a new GATT inventory read.
    await box.locator("#apps:not([inert])").waitFor();
    // Returning through the navigation must keep the active workshop target.
    await tab("settings");await tab("studio");
    await connected.filter({hasText:/per a apps/}).waitFor();
    assert.equal(await page.getAttribute("#toWrist","aria-pressed"),"true");
    const prompt=page.waitForEvent("dialog",{timeout:3500});
    const switching=page.click("#toVirtual");
    const dialog=await prompt;
    assert.match(dialog.message(),/Canvia el destí/);
    await dialog.dismiss();await switching;
    assert.equal(await page.getAttribute("#toWrist","aria-pressed"),"true");
    await installApp({page,tab},"compta");
    await tab("apps");
    await capacity.filter({hasText:"6 / 8"}).waitFor();
    await contents.locator(".danger").last().click();
    await capacity.filter({hasText:"5 / 8"}).waitFor();
    await page.click("#connectDevice");
    await page.click("#quickBLE summary");
    page.once("dialog",d=>d.accept());await page.click("#bleRead");await report(/Aparença copiada/);
    assert.equal(await page.locator("#face").evaluate(e=>e.selectedIndex),5);
    await notifications;
    await exchange("disconnect");await gatt.drop();
    await report(/perdut/);assert(await page.isVisible("#connectBLE"));
    console.log("Web Bluetooth · CDP chooser, encrypted-write guard, subscription,",writes,"acknowledged writes,",
      fragments,"Studio fragments, no link before review, physical workshop, draft on reconnect, readback and disconnect OK");
  },{standalone,timeout:17000,before:async page=>{
    if(!standalone)await labRoutes(page,digest,link,()=>links++);
    gatt=await central(page,async(op,bytes)=>{
      if(op==="connect"||op==="subscribe")return exchange(op);
      if(!validated){
        assert.equal(bytes.toString(),"H?");
        // An unauthenticated write must be rejected before emulating the PIN.
        assert.notEqual(await send(bytes),0);assert.equal(await exchange("secure"),0);validated=true;
      }
      writes++;
      if(bytes[0]===64&&bytes[1]===43&&bytes[10]===66)config++;
      if(bytes[0]===64&&bytes[1]===58)fragments++;
      const code=await send(bytes);
      if(code&&bytes[0]!==76)console.error("GATT command rejected",bytes[0],bytes[1],code);
      return code;
    });
  }});
}finally{channel.close();peer.destroy();bus.close()}
