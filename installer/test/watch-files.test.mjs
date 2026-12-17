import assert from "node:assert/strict";
import {test} from "node:test";
import {createHash} from "node:crypto";
import {readFile} from "node:fs/promises";
import {laboratory} from "../fixtures/live.mjs";
import {central} from "../fixtures/gatt.mjs";

const supported=process.platform==="darwin"||process.env.MICA_WEB_BLUETOOTH_TEST==="1";
const opus=process.env.MICA_PANEL_TEST_NOTE;
const find=(p,id,pattern)=>p.locator("#"+id).filter({hasText:pattern}).waitFor();
const download=async(p,id)=>{
  const [file]=await Promise.all([p.waitForEvent("download"),p.click("#"+id)]);
  return readFile(await file.path());
};
function stereo(){
  const data=Buffer.alloc(44+4*24000);
  data.write("RIFF");data.writeUInt32LE(data.length-8,4);data.write("WAVEfmt ",8);
  data.writeUInt32LE(16,16);data.writeUInt16LE(1,20);data.writeUInt16LE(2,22);
  data.writeUInt32LE(24000,24);data.writeUInt32LE(96000,28);data.writeUInt16LE(4,32);data.writeUInt16LE(16,34);
  data.write("data",36);data.writeUInt32LE(data.length-44,40);
  return data;
}
function encode(data,marks=false){
  let seq=0,v=-1;
  for(const n of data){
    v^=n;
    for(let i=0;i<8;i++)v=(v>>>1)^((v&1)?0xedb88320:0);
  }
  const packets=[Buffer.from(marks?"Gogg":"Gwav")];
  const push=(type,body)=>packets.push(Buffer.concat([Buffer.from([type.charCodeAt(0),seq++&255]),body]));
  if(marks)for(const ms of [220,800,2300])push("M",Buffer.from(ms+"\n"));
  for(let i=0;i<data.length;i+=172)push("O",data.subarray(i,i+172));
  packets.push(Buffer.from("Z"+data.length+","+((~v)>>>0).toString(16).padStart(8,"0")));
  return packets;
}
async function paired(check,kind="wav"){
  const digest=createHash("sha256").update(await readFile(new URL("../../build/firmware/HaloWatch.ino.bin",import.meta.url))).digest("hex");
  let gatt,version,accept=false,frames;
  const bytes=kind==="ogg"?await readFile(opus):stereo(),sent=[];
  const base=encode(bytes,kind==="ogg");
  const list=["L120,170000000,0,1800000001",kind==="ogg"?"L54,164000,1,0":"L54,24000,4,0","L."].map(s=>Buffer.from(s));
  await laboratory(async({page:p,tab,screen})=>{
    version=await p.textContent("#version");
    await tab("ble");await p.click("#connectBLE");await find(p,"bleReport",/Connexió establerta/);
    await p.click("#watchFiles summary");
    assert.deepEqual(sent,[]);
    const query=async()=>{
      await p.click("#listFiles");await p.locator("#listFiles:enabled").waitFor();
    };
    await query();await find(p,"watchFileStatus",/Comparteix les notes/);
    assert.ok(await p.isHidden("#clipPicker"));
    accept=true;await query();
    assert.equal(await p.locator("#clipPicker option").count(),2);
    await p.selectOption("#clipPicker","54");
    await check({p,screen,tab,sent,bytes,base,read:async packets=>{
      frames=packets;await p.click("#readFileBLE");
    }});
  },{before:async page=>{
    gatt=await central(page,async(op,packet)=>{
      if(op!=="write")return 0;
      const command=packet.toString();
      if(command==="H?")await gatt.notify(Buffer.from("H1002:Mica"));
      else if(/^@I[a-f0-9]{8}$/.test(command)){
        const id="@"+command.slice(2);
        await gatt.notify(Buffer.from(id+"I|1|"+version+"|1|0|1|67|"+digest));await gatt.notify(Buffer.from(id+"="));
      }else{
        sent.push(command);
        if(!accept)return 8;
        const batch=command==="L"?list:command==="G54"?frames:[];
        await page.evaluate(b=>b.forEach(x=>window.remoteNotification(x)),batch.map(row=>row.toString("base64")));
      }
      return 0;
    });
  }});
}
for(const kind of ["wav","ogg"]){
  test("Bluetooth notes · user permission, checked "+kind+", playback, original, marks and privacy",{skip:!supported||kind==="ogg"&&!opus},async()=>{
    await paired(async({p,tab,bytes,read,screen,sent,base})=>{
      const requests=[];p.on("request",r=>{if(r.method()==="POST")requests.push(new URL(r.url()).pathname)});
      await read(base);await p.locator("#fileReview").waitFor();await find(p,"paperTag",/Canell.*R054/);
      assert.ok(await p.isHidden("#watchFiles"));
      assert.deepEqual(await download(p,"fileOriginal"),bytes);
      await p.waitForFunction(()=>document.querySelector("#filePlayer").duration>0);
      if(kind==="ogg"){
        assert.equal((await download(p,"fileMarks")).toString(),"marca,mil·lisegons\n1,220\n2,800\n3,2300\n");
        await screen("notes-bluetooth");
      }else assert(await p.isHidden("#fileMarks"));
      assert.deepEqual(requests.filter(q=>q!=="/state"),[]);
      assert.deepEqual(sent,["L","L","G54"]);
      await tab("ble");
      assert.equal(await p.locator("#clipPicker option").count(),0);
    },kind);
  });
}
for(const fault of ["crc","loss","stop","denied"]){
  test("Bluetooth notes · discard partial audio on "+fault,{skip:!supported},async()=>{
    await paired(async({p,read,sent,base})=>{
      const broken=base.slice(0,4);
      if(fault==="crc")broken.push(...base.slice(4,-1),Buffer.from("Z96044,00000000"));
      if(fault==="loss")broken.push(base[5]);
      if(fault==="denied")broken.push(Buffer.from("Xtransfer"));
      await read(broken);
      if(fault==="stop")await p.click("#stopFile");
      if(fault==="denied")await find(p,"watchFileStatus",/Comparteix les notes/);
      else await p.locator("#connectBLE").waitFor();
      assert(await p.isHidden("#fileReview")&&await p.isHidden("#fileAgain"));
      assert.equal(await p.locator("#clipPicker option").count(),0);
      assert.deepEqual(sent,["L","L","G54"]);
    });
  });
}
