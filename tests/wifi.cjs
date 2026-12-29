// Real watch rendering, Wi-Fi discovery, entry, priorities, pause and deletion.
const assert=require("node:assert/strict");
const fs=require("node:fs");
const {execFileSync}=require("node:child_process");
const create=require("../simulator/runtime.js");
const anchor=Date.UTC(2026,11,17)/1000;
async function check(client,power){
  const g=await create(fs.readFileSync("build/simulator/"+client+".wasm"),anchor+9*3600);
  const step=n=>{let src;for(let i=0;i<n;++i)src=g.render(55);return src};
  const tap=(x,y)=>{g.pointer(x,y,1);step(2);g.pointer(x,y,0);step(6)};
  const swipe=(x,y,a,b)=>{g.pointer(x,y,1);step(2);for(let i=1;i<=9;i++){g.pointer(x+(a-x)*i/9,y+(b-y)*i/9,1);g.render(21)}g.pointer(a,b,0);step(5)};
  function capture(name){
    if(client!=="web"||!process.argv.includes("--render"))return;
    const ptr=step(2);
    const bits=new Uint8Array(g.memory.buffer,ptr,466*466*4).slice();
    for(let i=0;i<bits.length;i+=4)if(Math.hypot((i/4)%466-232.5,Math.floor(i/4/466)-232.5)>233)bits[i+3]=0;
    execFileSync("ffmpeg",["-loglevel","error","-y","-f","rawvideo","-pix_fmt","rgba","-s","466x466","-i","pipe:0","-frames:v","1","build/previews/wifi-"+name+".png"],{input:bits});
  }
  const page=n=>assert.equal(g.wifiPage(),n,client+" expected page "+n+" got "+g.wifiPage());
  const ssid=i=>Buffer.from(g.memory.buffer,g.wifiSSID(i),33).toString().split("\0")[0];
  const next=()=>{step(3);if(g.wifiPage()===5)tap(233,312);step(8)};
  if(power){
    step(15);g.action(51);step(17);capture("connections");
    tap(233,405);capture("dock-off");assert.equal(g.dockSetting(),50);
    tap(233,139);capture("dock");assert.equal(g.dockSetting(),128+50);
    tap(127,221);assert.equal(g.dockSetting(),128+45);
    for(let i=0;i<12;i++)tap(339,221);
    capture("dock-full");assert.equal(g.dockSetting(),128+100);
    tap(233,139);assert.equal(g.dockSetting(),100);
    tap(233,390);capture("connections-back");
    return;
  }
  step(15);g.action(49);step(17);
  capture("status");page(1);assert.equal(g.wifiCount(),1);
  tap(233,287);capture("consent");next();capture("scan");page(7);
  swipe(320,218,101,176);page(7);
  swipe(105,193,338,164);page(7);
  tap(233,216);capture("key");page(9);
  tap(321,397);page(9);tap(145,397);tap(145,397);capture("digits");
  for(let i=0;i<8;i++)tap(88+i%6*58,135+Math.floor(i/6)*52);
  tap(233,397);tap(321,397);page(9);tap(146,187);tap(321,397);next();page(12);
  capture("tested");
  assert.equal(g.wifiCount(),2);assert.equal(ssid(0),"Mòbil de prova");assert(g.wifiSecure(0));
  tap(233,362);page(1);tap(233,224);capture("list");page(2);
  tap(233,149);page(3);capture("detail");
  tap(233,116);page(15);capture("trust");tap(233,145);page(1);assert.equal(g.wifiTrust(0),2);
  tap(233,224);tap(233,149);page(3);capture("trusted");tap(233,389);tap(233,216);page(3);tap(233,181);next();page(12);
  assert.equal(ssid(1),"Mòbil de prova");assert.equal(g.wifiTrust(1),2);tap(233,362);
  tap(233,164);step(3);assert.equal(g.wifiEnabled(),0);page(1);
  capture("paused");tap(233,164);step(3);assert.equal(g.wifiEnabled(),1);
  tap(233,224);tap(233,216);tap(233,317);page(4);capture("forget");tap(151,332);page(1);
  assert.equal(g.wifiCount(),2);
  tap(233,224);tap(233,216);tap(233,317);tap(315,332);step(3);page(1);assert.equal(g.wifiCount(),1);
  tap(233,287);next();tap(233,283);page(10);capture("open");tap(315,332);next();page(12);
  assert.equal(g.wifiCount(),2);assert.equal(ssid(0),"Biblioteca");assert.equal(g.wifiSecure(0),0);
  tap(233,362);tap(233,224);tap(233,149);page(3);tap(233,116);page(3);assert.equal(g.wifiTrust(0),0); // Open Wi-Fi cannot be trusted.
  tap(233,389);tap(233,410);tap(233,287);next();tap(233,354);page(8);
  tap(88,135);tap(146,135);tap(321,397);page(14);tap(233,271);page(10);tap(315,332);next();page(12);
  assert.equal(ssid(0),"ab");assert.equal(g.wifiCount(),3);tap(233,362);
  g.action(37);step(16);page(0);
  console.log(client+" · Wi-Fi, nearby networks, key length, priority, pause, test, open networks, manual SSID and deletion OK");
}
(async()=>{for(const name of ["web","mica"]){await check(name,true);await check(name,false)}})().catch(err=>{console.error(err);process.exitCode=1});
