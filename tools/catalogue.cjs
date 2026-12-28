#!/usr/bin/env node
// Produce a static, content-addressed repository for Pocket and the ESP32-S3.
// No server process or private keys. Only the files explicitly listed are read.
"use strict";
const fs=require("node:fs"),path=require("node:path"),zlib=require("node:zlib");
const {createHash}=require("node:crypto");
const {execFileSync}=require("node:child_process");
const sdk=require("../sdk/mica.js");
const root=path.join(__dirname,"..");
const hash=data=>createHash("sha256").update(data).digest("hex");
const crc=data=>zlib.crc32(data).toString(16).padStart(8,"0");
const label=(s,n)=>typeof s==="string" && s===s.trim() && Buffer.byteLength(s)<=n &&
    /^[\x20-\x7eÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·]+$/u.test(s) && !s.includes("|");
function check(value,error){if(!value)throw Error(error)}
function files(dir,ext){
  return fs.readdirSync(path.join(root,dir)).filter(x=>x.endsWith(ext)).sort().map(x=>path.join(root,dir,x));
}
function builtins(){
  const list=["litoral","brasa","bosc","orbita","iris"].map(x=>path.join(root,"extras/aire/aire_"+x+".micaface"));
  return list.concat(files("designs/faces",".micaface"),files("mascotes",".micapet"),
    files("apps",".micaapp"),files("designs/apps",".micaapp"));
}
function describe(file){
  check(fs.statSync(file).size<=65536,"Fitxer massa gran");
  const bytes=fs.readFileSync(file),ext=path.extname(file);
  if(ext===".micapet"){
    check(bytes.subarray(0,4).toString()==="MPX1" && [57,73].includes(bytes[4]) &&
      bytes.length===80+bytes[4]*702 && bytes[5]<=3 && bytes[6]>=1 && bytes[6]<=24 &&
      !bytes[7] && !bytes.subarray(8+bytes[6],32).some(Boolean),"MPX1 invàlid");
    for(let i=80;i<bytes.length;i+=702){
      let occupied=0;
      for(const value of bytes.subarray(i,i+702))occupied+=Number(!!(value&15))+Number(!!(value>>4));
      check(occupied>=8&&occupied<1404,"Fotograma invàlid");
    }
    const title=new TextDecoder("utf-8",{fatal:true}).decode(bytes.subarray(8,8+bytes[6]));
    return {kind:"pet",id:"pet_"+crc(bytes),revision:1,bytes,title,
      subtitle:bytes[4]+" fotogrames",tint:bytes[5],icon:"-",pet:true};
  }
  check([".micaface",".micaapp"].includes(ext),"S’espera .micaface, .micapet o .micaapp");
  const source=new TextDecoder("utf-8",{fatal:true}).decode(bytes);
  if(ext===".micaapp"&&source.startsWith("MICA1|")){
    const [head,first]=source.replaceAll("\r\n","\n").split("\n"),row=head.split("|");
    const [,id,version,color,title,subtitle]=row;
    check(row.length===6 && /^\d{1,5}$/.test(version) && /^[0-4]$/.test(color) &&
      bytes.length<=2048 && !bytes.includes(0) && first?.startsWith("S|"),"MICA1 invàlid");
    if(["casa","tasques","pomodoro"].includes(id)){
      check(bytes.equals(fs.readFileSync(path.join(root,"apps",id+".micaapp"))),"Paquet reservat");
    }
    return {kind:"app",id,revision:Number(version),tint:Number(color),title,subtitle,
      icon:first.split("|")[1].toLowerCase(),bytes};
  }
  const p=sdk.compile(source);
  check(ext===".mica"+p.kind,"Tipus de paquet incorrecte");
  return {...p,bytes:Buffer.from(p.bytes),graphic:true};
}
async function renderer(wasm){
  const sim=await require("../simulator/runtime.js")(fs.readFileSync(wasm),Date.UTC(2026,11,28,22,17)/1000);
  sim.personalize(-1,-1,-1,2);
  for(let i=0;i<12;i++)sim.render(100);
  return item=>{
    let frame,width,height;
    const b=item.bytes;
    if(item.graphic){
      width=height=466;
      new Uint8Array(sim.memory.buffer,sim.previewBuffer(),b.length).set(b);
      check(sim.previewStart(b.length,2000),"El motor ha rebutjat "+item.id);
      const addr=sim.previewFrame(2000,0,(22*60+17)*60,73,2);
      check(addr,"No hi ha previsualització per a "+item.id);
      frame=Buffer.from(new Uint8Array(sim.memory.buffer,addr,width*height*4));
      for(let y=0;y<height;y++)for(let x=0;x<width;x++)
        if((x-232.5)**2+(y-232.5)**2>233**2)frame.writeUInt32BE(0,(y*width+x)*4);
    }else if(item.pet){
      width=36;height=39;frame=Buffer.alloc(width*height*4);
      for(let i=0;i<width*height;i++){
        const color=(b[80+(i>>1)]>>(i%2?0:4))&15;
        if(color){b.copy(frame,4*i,32+3*color,35+3*color);frame[4*i+3]=255}
      }
    }else return null;
    return execFileSync("ffmpeg",["-loglevel","error","-f","rawvideo","-pix_fmt","rgba","-s",width+"x"+height,
      "-i","pipe:0","-frames:v","1","-compression_level","9","-f","image2pipe","-vcodec","png","pipe:1"],{input:frame});
  };
}
async function build(name,dest,inputs,previewDir=null,wasm=null){
  check(label(name,36),"Nom del repositori no vàlid");
  check(inputs.length>=1&&inputs.length<=64,"Calen entre 1 i 64 paquets");
  const render=wasm?await renderer(wasm):null;
  const ids=new Set(),assets=new Map(),rows=["MICA-REPO|1|"+name];
  for(const file of inputs){
    try{
      const p=describe(file);
      const {kind,id,revision,tint,title,icon,bytes}=p,subtitle=p.subtitle||"";
      const key=kind+"-"+id;
      check(/^[a-z][a-z0-9_]{0,11}$/.test(id)&&!ids.has(key),"Identificador no vàlid o repetit");
      ids.add(key);
      check(label(title,kind==="pet"?24:22) && (!subtitle||label(subtitle,30)),"Títol o descripció no vàlids");
      check(revision>=1 && revision<=65535 && Number.isInteger(revision) &&
        Number.isInteger(tint) && tint>=0 && tint<=4 && /^(?:[a-f0-9]{16}|-)$/.test(icon),"Metadades no vàlides");
      check(bytes.length>0 && bytes.length<=(kind==="pet"?51326:12288),"El paquet supera el límit");
      const sha=hash(bytes);
      assets.set(sha+".bin",bytes);
      let pic=render?.(p);
      if(!pic&&previewDir){
        const pathName=path.join(previewDir,key+".png");
        if(fs.existsSync(pathName)){
          check(fs.statSync(pathName).size<=98304,"Miniatura massa gran");
          pic=fs.readFileSync(pathName);
        }
      }
      if(pic){
        check(pic.length<=98304 && pic.length>=33 && pic.subarray(0,8).toString("hex")==="89504e470d0a1a0a" &&
          pic.readUInt32BE(16)>=1 && pic.readUInt32BE(16)<=466 && pic.readUInt32BE(20)>=1 &&
          pic.readUInt32BE(20)<=466,"Cal un PNG de fins a 466 × 466 i 96 KiB");
        assets.set(hash(pic)+".png",pic);
      }
      rows.push([kind,id,revision,bytes.length,crc(bytes),sha,tint,title,subtitle,icon,pic?hash(pic):"-"].join("|"));
    }catch(error){throw Error(file+" · "+error.message)}
  }
  const index=rows.join("\n")+"\n";
  check(Buffer.byteLength(index)<=20480,"Índex massa gran");
  fs.mkdirSync(path.join(dest,"data"),{recursive:true});
  for(const [key,value] of assets)fs.writeFileSync(path.join(dest,"data",key),value);
  fs.writeFileSync(path.join(dest,"index.micarepo"),index);
  return {index,assets};
}
module.exports={build,describe,builtins,crc};
if(require.main===module){
  const argv=process.argv.slice(2);
  let name,dest,inputs,wasm=null,preview=null;
  if(argv[0]==="--builtin"){
    name="micaOS";dest=argv[1]||path.join(root,"catalogue");inputs=builtins();
    wasm=path.join(root,"build/simulator/web.wasm");
  }else{
    if(argv[0]==="--previews"){argv.shift();preview=argv.shift()}
    [name,dest,...inputs]=argv;
  }
  if(!dest||!inputs.length){
    console.error('Ús: node tools/catalogue.cjs [--previews carpeta] "Nom" sortida fitxer...');process.exitCode=2;
  }else build(name,dest,inputs,preview,wasm).then(({index})=>{
    console.log(name,inputs.length,"paquets ·",Buffer.byteLength(index),"B ·",path.join(dest,"index.micarepo"));
  }).catch(e=>{console.error(e.message);process.exitCode=1});
}
