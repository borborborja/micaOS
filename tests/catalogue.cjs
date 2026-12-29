"use strict";

const assert=require("node:assert/strict");
const fs=require("node:fs"),os=require("node:os"),path=require("node:path");
const crypto=require("node:crypto");
const {build,builtins,crc}=require("../tools/catalogue.cjs");
const smooth=require("./smooth.cjs");
const hash=b=>crypto.createHash("sha256").update(b).digest("hex");
const root=path.join(__dirname,".."),catalogue=path.join(root,"catalogue");
const read=name=>fs.readFileSync(path.join(root,name),"utf8");

async function check(temp){
  const files=builtins();
  const index=read("catalogue/index.micarepo");
  const rows=index.trimEnd().split("\n").slice(1).map(row=>row.split("|"));
  assert.equal(files.length,rows.length);
  assert(Buffer.byteLength(index)<=20480);
  const thumbs=path.join(temp,"previews");
  fs.mkdirSync(thumbs);
  const assets=new Set();
  for(const fields of rows){
    const [kind,id,,size,checksum,digest,,,,,picture]=fields;
    assert.equal(fields.length,11);
    assert.match(digest,/^[0-9a-f]{64}$/);
    const filename=digest+".bin";
    const binary=fs.readFileSync(path.join(catalogue,"data",filename));
    assert.equal(hash(binary),digest);
    assert.equal(crc(binary),checksum);
    assert.equal(binary.length,Number(size));
    assets.add(filename);
    if(picture!=="-"){
      assert.match(picture,/^[0-9a-f]{64}$/);
      const file=picture+".png";
      const image=fs.readFileSync(path.join(catalogue,"data",file));
      assert.equal(hash(image),picture);
      assert.equal(image.readUInt32BE(12),0x49484452);
      fs.writeFileSync(path.join(thumbs,kind+"-"+id+".png"),image);
      assets.add(file);
    }
  }
  assert.deepEqual(new Set(fs.readdirSync(path.join(catalogue,"data"))),assets);
  const out=path.join(temp,"repo");
  const built=await build("micaOS",out,files,thumbs);
  assert.equal(built.index,index,"Regenerate the public index from the current sources");
  assert.deepEqual(new Set(built.assets.keys()),assets);
  const subset=await build("Taller de prova",path.join(temp,"extra"),[files[0],files.at(-1)]);
  assert.equal(subset.assets.size,2);
  assert.match(subset.index,/^MICA-REPO\|1\|Taller de prova\nface\|aire_litoral\|/);
  await assert.rejects(build("Extra",out,[files[0],files[0]]),/repetit/);
  await assert.rejects(build("Prova|Error",out,files),/Nom/);
  await assert.rejects(build("Extra",out,[]),/64/);
  await assert.rejects(build("Extra",out,Array(65).fill(files[0])),/64/);
  const bad=path.join(temp,"bad.micapet");
  for(const pet of [smooth(),smooth(57,8)]){
    fs.writeFileSync(bad,pet);
    const result=await build("Sol",out,[bad]);
    assert.match(result.index,new RegExp("pet\\|pet_"+crc(pet)+"\\|1\\|"+pet.length+"\\|"));
    const first=224+pet[4]*2;
    for(const offset of [7,225,first+6]){
      const damaged=Buffer.from(pet);damaged[offset]=0;
      fs.writeFileSync(bad,damaged);
      await assert.rejects(build("Extra",out,[bad]),/malmesa/);
    }
  }
  fs.writeFileSync(bad,Buffer.alloc(51326));
  await assert.rejects(build("Extra",out,[bad]),/MPX1/);
  fs.writeFileSync(path.join(thumbs,"face-aire_litoral.png"),"no image");
  await assert.rejects(build("Extra",out,[files[0]],thumbs),/PNG/);
  const android=read("companion/android/src/cat/micaos/pocket/Repositories.java");
  const watch=read("HaloWatch/src/catalogue_index.h");
  const url=android.match(/String BUILTIN="([^"]+)"/)[1];
  assert(/^https:\/\/[^?#]+\/catalogue\/index\.micarepo$/.test(url) && watch.includes('"'+url+'"'));
  console.log("Public index, thumbnails, payloads, SDK recompilation and minimal repository OK");
}
const temp=fs.mkdtempSync(path.join(os.tmpdir(),"mica-catalogue-"));
check(temp).catch(error=>{console.error(error);process.exitCode=1})
  .finally(()=>fs.rmSync(temp,{recursive:true,force:true}));
