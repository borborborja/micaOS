#!/usr/bin/env node
// Reproducible captures of the actual watch renderer. Only the circular
// display mask, rim and spacing are added to the guest framebuffers.
"use strict";
const fs=require("node:fs"),path=require("node:path"),assert=require("node:assert/strict");
const {execFileSync}=require("node:child_process");
const create=require("../simulator/runtime.js"),Mica=require("../sdk/mica.js");
process.chdir(path.join(__dirname,".."));
const width=466,tile=496;
function write(name,frames){
  const w=tile*frames.length,p=Buffer.alloc(w*tile*4);
  frames.forEach((frame,index)=>{
    for(let i=0;i<tile*tile;i++){
      const x=i%tile,y=Math.floor(i/tile),dst=(y*w+tile*index+x)*4;
      const r=Math.hypot(x+.5-tile/2,y+.5-tile/2);
      if(r>=tile/2-5)continue;
      if(r>=width/2){
        p.writeUInt32BE(r>tile/2-8?0x365450ff:0x111d1cff,dst);
        continue;
      }
      const src=((y-15)*width+x-15)*4;
      p.writeUInt32BE(frame.readUInt32BE(src),dst);
    }
  });
  const dest="docs/previews/"+name+".png";
  execFileSync("ffmpeg",["-y","-loglevel","error","-f","rawvideo","-pix_fmt","rgba","-s",w+"x"+tile,
    "-i","pipe:0","-frames:v","1","-compression_level","9",dest],{input:p});
  console.log(dest);
}
(async()=>{
  const g=await create(fs.readFileSync("build/simulator/web.wasm"),Date.UTC(2026,8,19,10,8,17)/1000);
  const buffer=p=>{assert(p);return Buffer.from(new Uint8Array(g.memory.buffer,p,width*width*4))};
  const get=(kind,id)=>Mica.compile(fs.readFileSync("designs/"+kind+"s/"+id+".mica"+kind,"utf8"));
  function render(kind,id){
    const sample=get(kind,id);
    new Uint8Array(g.memory.buffer,g.previewBuffer(),sample.size).set(sample.bytes);
    assert(g.previewStart(sample.size,100));
    return (page,ms=0)=>buffer(g.previewFrame(100+ms,page,10*3600+8*60+17,73,2));
  }
  write("esferes-mica2",["meridia","marea","refugi","radar"].map(id=>render("face",id)(0)));
  const bill=render("app","pot"),frames=[bill(0)];
  assert.equal(g.previewTap(233,399,100),0);
  assert.equal(g.previewPage(),1);
  frames.push(bill(-1));
  const timer=render("app","ritme");
  frames.push(timer(0));
  assert.equal(g.previewTap(233,327,100),0);
  assert.equal(g.previewPage(),1);
  frames.push(timer(-1,7200));
  write("apps-mica2",frames);
  const lamp=render("app","llanterna"),modes=[lamp(0)];
  for(const [x,y,ms] of [[233,160,1000],[329,160,2000],[233,365,4000]]){
    assert.equal(g.previewTap(x,y,ms),0);
    modes.push(lamp(-1,ms));
  }
  write("llanterna",modes);
  const tick=n=>{while(n>100){g.render(100);n-=100}return g.render(n)};
  const tap=(x,y)=>{g.pointer(x,y,1);tick(75);g.pointer(x,y,0);tick(110)};
  g.action(9);tick(1600);
  for(let n=0;n<3;n++){
    g.pointer(233,365,1);tick(60);
    for(let y=350;y>100;y-=18){g.pointer(233,y,1);tick(20)}
    g.pointer(233,100,1);tick(60);g.pointer(233,100,0);tick(650);
  }
  const first=buffer(tick(950));
  tap(233,166);tick(1200);
  for(let i=0;i<4;i++)tap(98,332);
  assert.equal(new Int32Array(g.memory.buffer,g.getSettings(),21)[20],9);
  for(let i=0;i<5;i++)tap(98,332);
  assert.equal(new Int32Array(g.memory.buffer,g.getSettings(),21)[20],4);
  write("dreceres",[first,buffer(tick(300))]);
  const demo=await create(fs.readFileSync("build/simulator/mica.wasm"),Date.UTC(2026,8,19,10,8,17)/1000);
  const step=n=>{while(n>64){demo.render(64);n-=64}return demo.render(n)};
  const touch=(x,y)=>{demo.pointer(x,y,1);step(70);demo.pointer(x,y,0);step(120)};
  const panel=n=>{
    const ptr=step(160);
    assert.equal(demo.panelPage(),n);
    return Buffer.from(new Uint8Array(demo.memory.buffer,ptr,width*width*4));
  };
  step(700);
  for(let i=0;i<4;i++){demo.action(32);step(120)}
  demo.action(43);step(1100);
  const panels=[panel(1)];
  touch(233,97);panels.push(panel(3));
  touch(233,202);panels.push(panel(4));
  touch(146,365);touch(233,112);touch(233,286);panels.push(panel(2));
  write("panells",panels);
  demo.action(20);step(1100);
  const shot=()=>Buffer.from(new Uint8Array(demo.memory.buffer,step(160),width*width*4));
  demo.pointer(233,214,1);step(990);demo.pointer(233,214,0);step(850);
  assert.equal(demo.homeState()&255,1);
  const home=[shot()];
  touch(233,340);home.push(shot());touch(311,364);touch(148,274);touch(318,292);
  assert.equal(demo.homeState()&255,2);home.push(shot());
  touch(311,370);touch(299,404);step(880);
  assert.equal((demo.homeState()>>8)&255,"D".charCodeAt(0));
  home.push(shot());write("inici",home);
  demo.action(47);step(1150);touch(233,340);touch(155,102);
  assert.equal((demo.homeState()>>8)&255,56);touch(311,364);touch(299,404);step(950);
  const dials=[shot()];assert.equal(demo.dial(),8);
  demo.action(47);step(1140);touch(233,340);touch(155,102);touch(311,364);touch(299,404);step(955);
  assert.equal(demo.dial(),9);dials.push(shot());
  write("brisa-anells",dials);
})().catch(err=>{console.error(err);process.exitCode=1});
