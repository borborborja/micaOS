import {test} from "node:test";
import assert from "node:assert/strict";
import {createContext,runInContext} from "node:vm";
import {readFile,writeFile} from "node:fs/promises";
import {join} from "node:path";
import {webcrypto,createHash} from "node:crypto";
import {crc32,deflateRawSync} from "node:zlib";
import smooth from "../../tests/smooth.cjs";

const context=createContext({crypto:webcrypto,TextEncoder,TextDecoder,Uint8Array,DataView,Blob,DecompressionStream});
for(const file of ["../sdk/pet","portable-wire","watch-copy","watch-archive"])
  runInContext(await readFile(new URL("../../browser/"+file+".js",import.meta.url),"utf8"),context);
const archive=runInContext("MicaArchive",context);
const checksum=runInContext(await readFile(new URL("../../portal/checksum.js",import.meta.url),"utf8")+"\npanelChecksum",context);
test("Insecure-context AP ZIP checksums interoperate with Pocket SHA-256",()=>{
  for(const length of [0,1,7,55,56,60,63,64,65,112,119,120,128,510,8192,51326,1000000]){
    const data=Buffer.alloc(length+11,39).subarray(11);
    for(let i=0;i<length;i+=7)data[i]=(i*173+67)&255;
    assert.equal(checksum(data),createHash("sha256").update(data).digest("hex"));
  }
});
const state={name:"Prova de Mica",brightness:4,city:"Puigcerdà",order:1,lang:2,pixel:1,shortcut:0,
  doubleApp:"",raise:1,lockMinutes:30,wifi0:{ssid:"Excluded",password:"Excluded"}};
function slot(bytes=Buffer.from([1,0]),id=9){
  const b=Buffer.alloc(24+bytes.length);
  b.write(bytes.length>65535?"MW3":"MW1");b[3]=id;b.writeUInt32LE(bytes.length,4);b.writeUInt32LE(crc32(bytes),16);
  b.writeUInt32LE(crc32(b.subarray(0,20)),20);bytes.copy(b,24);
  return b;
}
const entries=new Map([["slot-09.mw",slot()],["R001.pcm",Buffer.alloc(6412,42)]]);
test("ZIP verifies MPX1 and MPX2 payloads and reads the name from the pet, not MW header registers",async()=>{
  const first=await readFile(new URL("../../mascotes/Xispa.micapet",import.meta.url));
  for(const [name,bytes] of [["Xispa",first],["Sol",smooth()],["Sol",smooth(57,8)]]){
    const stored=slot(bytes,8);
    const blob=await archive.write(state,new Map([["slot-08.mw",stored]]));
    const parsed=await archive.read(blob);
    assert.equal(parsed.titles.get("slot-08.mw"),"Mascota · "+name);
    assert.deepEqual(Buffer.from(parsed.entries.get("slot-08.mw")),stored);
    if(process.env.MICA_TEST_WEB_BACKUPS&&bytes[4]===73)
      await writeFile(join(process.env.MICA_TEST_WEB_BACKUPS,"from-"+name+".zip"),Buffer.from(await blob.arrayBuffer()));
    const multiple=new Map([["slot-08.mw",stored],["slot-14.mw",slot(bytes,14)],["slot-15.mw",slot(bytes,15)]]);
    const three=await archive.read(await archive.write(state,multiple));
    assert.equal(three.titles.get("slot-14.mw"),"Mascota 2 · "+name);
    assert.equal(three.titles.get("slot-15.mw"),"Mascota 3 · "+name);
    for(const [key,value] of multiple)assert.deepEqual(Buffer.from(three.entries.get(key)),value);
    const bad=Buffer.from(bytes);bad[6]=240;
    await assert.rejects(archive.write(state,new Map([["slot-08.mw",slot(bad,8)]])));
    await assert.rejects(archive.write(state,new Map([["slot-07.mw",slot(bytes,7)]])));
  }
});
test("Web ZIP · safe watch values, CRC, menu, audio, Pocket-compatible paths and SHA-256",async()=>{
  const data=await archive.write(state,entries);
  const bytes=Buffer.from(await data.arrayBuffer());
  assert.equal(bytes.includes("Excluded"),false);
  assert.equal(bytes.includes("lockMinutes"),false);
  const parsed=await archive.read(data);
  assert.equal(parsed.state.city,state.city);assert.equal(parsed.state.raise,1);
  assert.deepEqual([...parsed.entries.keys()],[...entries.keys()]);
  for(const [name,b] of parsed.entries)assert.deepEqual(Buffer.from(b),entries.get(name));
  assert.equal(parsed.titles.get("slot-09.mw"),"Menú d’apps");
  if(process.env.MICA_TEST_WEB_BACKUPS)await writeFile(join(process.env.MICA_TEST_WEB_BACKUPS,"from-web.zip"),bytes);
  for(const index of [0,20,30,bytes.indexOf("R001.pcm"),bytes.indexOf(Buffer.alloc(100,42)),bytes.length-5]){
    const wrong=Buffer.from(bytes);wrong[index]^=1;
    await assert.rejects(archive.read(new Blob([wrong])));
  }
  await assert.rejects(archive.read(data.slice(0,data.size-1)));
  await assert.rejects(archive.write(state,new Map([["../R001.pcm",Buffer.of(1,2,3,4)]])));
  await assert.rejects(archive.write(state,new Map([["slot-00.mw",slot(Buffer.from("MHA1private"),0)]])));
  await assert.rejects(archive.write(state,new Map([["settings.json",Buffer.of(1)]])));
  await assert.rejects(archive.write(state,new Map([["R001.mca",Buffer.alloc(100)]])));
});

// Same ZIP layout as java.util.zip.ZipOutputStream with a data descriptor.
// Generate with zlib and the Node binary API independently of the web writer.
function compressed(items){
  const local=[],central=[];let off=0;
  for(const [path,b] of items){
    const data=deflateRawSync(b,{level:1}),len=Buffer.byteLength(path);
    const h=Buffer.alloc(30+len),d=Buffer.alloc(16),c=Buffer.alloc(46+len);
    h.writeUInt32LE(0x04034b50);h[4]=20;h.writeUInt16LE(0x808,6);h[8]=8;h[26]=len;h.write(path,30);
    d.writeUInt32LE(0x08074b50);d.writeUInt32LE(crc32(b),4);d.writeUInt32LE(data.length,8);d.writeUInt32LE(b.length,12);
    c.writeUInt32LE(0x02014b50);c[4]=20;h.copy(c,6,4,30);d.copy(c,16,4);
    c.writeUInt32LE(off,42);c.write(path,46);off+=h.length+data.length+16;
    local.push(h,data,d);central.push(c);
  }
  const end=Buffer.alloc(22),all=Buffer.concat(central);
  end.writeUInt32LE(0x06054b50);end[8]=end[10]=items.length;end.writeUInt32LE(all.length,12);end.writeUInt32LE(off,16);
  return new Blob([...local,all,end]);
}
test("Pocket ZIP · only watch entries are extracted and verified against the manifest",async()=>{
  const watch=["mica/R002.pcm",Buffer.alloc(8192,66)],phone=["pocket/notes/42.ogg",Buffer.alloc(1004,11)];
  const files=[];
  for(const [path,b] of [watch,phone]){
    const sha256=Buffer.from(await webcrypto.subtle.digest("SHA-256",b)).toString("hex");
    files.push({path,sha256,size:b.length});
  }
  const zip=(items=[watch,phone])=>compressed([["config.json",Buffer.from(JSON.stringify({
    format:"mica-backup",version:1,created:1,watch:state,pocket:{},files
  }))],...items]);
  const {entries:opened}=await archive.read(zip());
  assert.deepEqual([...opened.keys()],["R002.pcm"]);
  assert.deepEqual(Buffer.from(opened.get("R002.pcm")),watch[1]);
  await assert.rejects(archive.read(zip([phone,phone])));
  await assert.rejects(archive.read(zip([phone,["mica/../R002.pcm",watch[1]]])));
  await assert.rejects(archive.read(zip([watch])));
  await assert.rejects(archive.read(zip([[watch[0],Buffer.alloc(8192,65)],phone])));
  files[0].sha256="0".repeat(64);await assert.rejects(archive.read(zip()));
});
