// Real watch rendering, calendar navigation and atomic calendar transfers.
const assert=require("node:assert/strict");
const fs=require("node:fs");
const {execFileSync}=require("node:child_process");
const create=require("../simulator/runtime.js");
const day=86400,anchor=Date.UTC(2026,11,17)/1000;
async function check(client){
  const g=await create(fs.readFileSync("build/simulator/"+client+".wasm"),anchor+9*3600);
  const step=n=>{let src;for(let i=0;i<n;++i)src=g.render(55);return src};
  const tap=(x,y)=>{g.pointer(x,y,1);step(2);g.pointer(x,y,0);step(6)};
  const swipe=(x,y,a,b)=>{g.pointer(x,y,1);step(2);for(let i=1;i<=9;i++){g.pointer(x+(a-x)*i/9,y+(b-y)*i/9,1);g.render(21)}g.pointer(a,b,0);step(5)};
  function capture(name){
    if(client!=="web"||!process.argv.includes("--render"))return;
    const ptr=step(2);
    const bits=new Uint8Array(g.memory.buffer,ptr,466*466*4).slice();
    for(let i=0;i<bits.length;i+=4)if(Math.hypot((i/4)%466-232.5,Math.floor(i/4/466)-232.5)>233)bits[i+3]=0;
    execFileSync("ffmpeg",["-loglevel","error","-y","-f","rawvideo","-pix_fmt","rgba","-s","466x466","-i","pipe:0","-frames:v","1","build/previews/calendar-"+name+".png"],{input:bits});
  }
  function send(line,ok=true){
    const packet=Buffer.from(line);
    assert(packet.length<=172);
    const region=new Uint8Array(g.memory.buffer,g.frameAddress(),180);
    region.fill(0);region.set(packet);assert.equal(g.sendFrame(),+ok,line);
  }
  const header=(id,n,short=0)=>"C*"+[id,n,10,anchor-20*day,anchor+45*day,short].join(",");
  const event=(id,i,from,to,title,flags=0,place="")=>"E+"+[id,i,from,to,flags].join(",")+"\t"+title+"\t"+place;
  step(15);send("C");
  const rows=[
    [-13,12,13,0,"Biblioteca"],[-8,14,16,2,"Disseny"],[-4,10,12,4,"Assaig"],
    [0,8,9,2,"Esmorzar"],[0,10,11,0,"Reunió d’equip","Estudi · Girona"],
    [0,13,14,2,"Dinar amb la Júlia"],[0,17,18,4,"Visita al taller"],[0,19,21,6,"Concert"],
    [1,9,10,8,"Cafè amb en Pol"],[3,0,24,3,"Festa major"],[6,11,12,10,"Tren"],[8,0,24,5,"Nadal"],
    [15,0,24,7,"Cap d’any"],[23,23,26,10,"Cinefòrum"]
  ];
  send(header(111,rows.length));
  rows.forEach(([delta,h,e,c,name,place],i)=>send(event(111,i,anchor+delta*day+h*3600,anchor+delta*day+e*3600,name,c,place)));
  assert.equal(g.calendarSize(),0);send("C=111");
  assert.equal(g.calendarSize(),rows.length);assert.equal(g.dayCount(),4);
  send(header(112,97),false);
  send(header(113,1));send("C=113",false);
  send(header(114,1));send(event(114,0,anchor,anchor+3500,"Truncat",16),false);
  send(header(115,1));send(event(115,0,anchor-30*day,anchor-29*day,"Fora"),false);
  send(header(116,2));send(event(116,0,anchor,anchor+3600,"Correcte"));
  send(event(116,1,anchor-3600,anchor,"Desordenat"),false);send("C=116",false);
  assert.equal(g.calendarSize(),rows.length);
  g.action(48);step(18);
  assert.equal(g.calendarView(),0);assert.equal(g.calendarDay(),anchor/day);capture("month");
  tap(358,69);assert.equal(g.calendarDay(),anchor/day+31);capture("january");
  swipe(131,248,367,244);assert.equal(g.calendarDay(),anchor/day);
  tap(190,123);assert.equal(g.calendarView(),1);capture("week");
  tap(282,199);assert.equal(g.calendarDay(),anchor/day+1);tap(233,68);
  tap(275,123);assert.equal(g.calendarView(),2);capture("day");
  tap(231,259);assert.equal(g.calendarView(),4);capture("detail");
  tap(357,68);tap(230,382);assert.equal(g.calendarView(),2);
  swipe(231,294,231,173);capture("later");
  tap(363,123);assert.equal(g.calendarView(),3);capture("list");
  tap(234,405);capture("more");
  tap(103,120);assert.equal(g.calendarView(),0);
  tap(233,260);assert.equal(g.calendarView(),2);assert.equal(g.calendarDay(),anchor/day);
  tap(234,188);assert.equal(g.calendarView(),4);
  send("C");step(4);assert.equal(g.calendarSize(),0);assert.equal(g.calendarView(),2);capture("empty");
  send(header(120,96,1));
  for(let i=0;i<96;i++)send(event(120,i,anchor+10*3600+1500*i,anchor+11*3600+1500*i,"Trobada número "+i,2*(i%8)));
  send("C=120");assert.equal(g.calendarSize(),96);assert.equal(g.dayCount(),10);
  tap(103,123);capture("partial");
  send("C+177,1");send(event(177,0,anchor+10*3600,anchor+11*3600,"Calendari anterior"));send("C=177");
  assert.equal(g.calendarSize(),1);
  send("C");assert.equal(g.calendarSize(),0);
  console.log(client+" · month, week, day, list, detail, year change, swipes, 96 occurrences, 24 h, legacy, revoke and partial batches OK");
}
(async()=>{for(const name of ["web","mica"])await check(name)})().catch(err=>{console.error(err);process.exitCode=1});
