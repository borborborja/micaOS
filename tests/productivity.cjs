// Real renderer and gesture dispatch on both variants of the portable watch.
const fs=require("node:fs"),assert=require("node:assert/strict"),{execFileSync}=require("node:child_process");
const create=require("../simulator/runtime.js");
const epoch=Date.UTC(2026,11,17,11,15)/1000;
async function check(client){
  const g=await create(fs.readFileSync("build/simulator/"+client+".wasm"),epoch);
  const bytes=(ptr,length)=>Buffer.from(g.memory.buffer,ptr,length);
  const read=(ptr,n=48)=>bytes(ptr,n).toString().split("\0")[0];
  const value=()=>read(g.shopValue()),title=()=>read(g.shopTitle(),23);
  const record=slot=>bytes(g.webFile(slot)+24,g.webSize(slot)-24);
  const list=()=>record(1).toString().split("\n").slice(1,-1).map(s=>({title:s.slice(42),done:s[32]==="1",priority:+s[33],date:s.slice(34,42)}));
  const tick=ms=>{while(ms>100){g.render(100);ms-=100}return g.render(ms)};
  const tap=(x,y)=>{g.pointer(x,y,1);tick(91);g.pointer(x,y,0);tick(230)};
  const go=page=>{g.action(page);tick(1420)};
  const widget=()=>String.fromCharCode((g.homeState()>>8)&255);
  function capture(name){
    if(client!=="web"||!process.argv.includes("--render"))return;
    const image=Uint8Array.from(bytes(tick(33),466*466*4));
    for(let i=0;i<image.length;i+=4)if(Math.hypot((i/4)%466-232.5,Math.floor(i/4/466)-232.5)>233)image[i+3]=0;
    fs.mkdirSync("build/previews",{recursive:true});
    execFileSync("ffmpeg",["-loglevel","error","-y","-f","rawvideo","-pix_fmt","rgba","-s","466x466","-i","pipe:0","-frames:v","1","build/previews/"+name+".png"],{input:image});
  }
  for(const [slot,id] of ["pomodoro","tasques"].entries()){
    const data=fs.readFileSync("apps/"+id+".micaapp");
    bytes(g.webBuffer(),data.length).set(data);assert(g.webPackage(slot,data.length));
  }
  assert(g.webMount());tick(700);
  g.getSettings();const pages=bytes(g.homeOrder(),21);
  pages.fill(0);pages.write("0PT1");
  assert((g.demoRestore||g.applySettings)(epoch));tick(150);
  go(11);assert.equal(g.shopPage(),0);
  assert.equal(title(),"Pomodoro");assert.equal(value(),"25:00");
  capture("pomodoro");
  tap(233,286);tick(2200);assert.equal(value(),"24:58");
  tap(233,286);const stopped=value();tick(1800);assert.equal(value(),stopped);
  go(20);go(34);assert.equal(widget(),"P");capture("pomodoro-widget");
  tap(309,371);tick(1100);tap(154,371);tick(880);assert.equal(g.shopPage(),0);
  assert(value()<stopped);tap(155,359);capture("pomodoro-options");
  tap(233,271);tap(311,324);assert.equal(value(),"25:00");
  tap(155,359);tap(233,129);capture("pomodoro-settings");
  tap(372,111);tap(311,377);assert.equal(value(),"26:00");
  tap(311,359);tap(311,324);assert.equal(value(),"05:00");
  tap(311,359);tap(311,324);assert.equal(value(),"26:00");
  go(20);go(12);assert.equal(g.shopPage(),1);
  capture("tasques-empty");
  const type=(name)=>{
    for(const ch of name){
      let index="abcdefghijklmnopqrstuvwxyz.-' ".indexOf(ch);
      if(index<0){
        tap(145,397);tap(145,397);tap(145,397);
        index="àáèéìíïòóùúüçñÀÁÈÉÌÍÏÒÓÙÚÜÇÑ· ".indexOf(ch);
        assert(index>=0);
        tap(88+58*(index%6),135+52*Math.floor(index/6));tap(145,397);
      }else tap(88+58*(index%6),135+52*Math.floor(index/6));
    }
  };
  function add(name,details=false){
    tap(233,388);type(name);if(details)capture("tasques-type");tap(321,397);
    if(details){
      tap(147,204);tap(355,110);capture("tasques-date");tap(311,369);tap(319,204);capture("tasques-detail");
    }
    tap(311,357);tick(330);
    assert.equal(list().at(-1)?.title,name);
  }
  add("trucar a la júlia",true);add("comprar pa");add("regar les plantes");
  assert.equal(list()[0].date,"20261218");assert.equal(list()[0].priority,1);
  capture("tasques");
  add("fer cafè");tap(354,388);capture("tasques-next");tap(112,388);
  go(20);go(34);go(34);assert.equal(widget(),"T");capture("tasques-widget");
  tap(309,371);assert(list()[0].done);tick(520);
  tap(154,371);tick(880);assert.equal(g.shopPage(),1);
  tap(315,95);capture("tasques-done");tap(89,161);assert(!list()[0].done);
  tap(151,95);tap(265,161);tap(233,111);type(" avui");tap(321,397);tap(311,357);
  assert.equal(list()[0].title,"trucar a la júlia avui");
  tap(265,161);tap(319,275);capture("tasques-remove");tap(155,340);tap(319,275);tap(311,340);
  assert.equal(list().length,3);assert.equal(list()[0].title,"comprar pa");
  go(20);go(11);assert.equal(value(),"26:00");
  assert.equal(record(0).toString("ascii",0,4),"MPO1");
  console.log(client+" · Pomodoro controls, pause and widget, task keyboard with accents, dates, priority, pagination, both widget actions, edit, reopen and remove OK");
}
(async()=>{for(const name of ["web","mica"])await check(name)})().catch(err=>{console.error(err);process.exitCode=1});
