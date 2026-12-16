"use strict";
const assert=require("node:assert/strict"),fs=require("node:fs"),path=require("node:path"),os=require("node:os");
const {spawnSync}=require("node:child_process");
const {compile,info,read,maxBytes}=require("../sdk/mica.js");
const source=name=>read(fs.readFileSync("designs/"+name,"utf8"));
const sample=source("faces/meridia.micaface"),app=source("apps/pot.micaapp");
const face={format:"MICA2",kind:"face",id:"a",title:"A",version:1,subtitle:"B",layers:[{type:"text",text:"{time}"}]};
const bad=(value,pattern)=>assert.throws(()=>compile(value),pattern);
const wrong=(props,pattern)=>bad({...face,...props},pattern);
const layer=(props,pattern)=>wrong({layers:[{...face.layers[0],...props}]},pattern);
const formula=(code,pattern)=>layer({x:code},pattern);
const edit=(fn,pattern)=>{const copy=JSON.parse(JSON.stringify(app));fn(copy);bad(copy,pattern)};
const raw=JSON.stringify(face);
bad(raw.replace('"id":','"\\u0069d":"b","id":'),/repetida/);
bad(raw.replace('"type":','"type":"image","type":'),/repetida/);
bad(" ".repeat(65537)+raw,/64 KiB/);
bad("[".repeat(21)+"]".repeat(21),/nivells/);
bad('{"__proto__":{},"format":"MICA2","kind":"face"}',/desconegut/);
for(const id of ["../","0bad","_key","constructor","casa","thirteenchars","\u0000"])wrong({id});
for(const title of [" leading","bad|name","x{","🙂","é".repeat(12),""])wrong({title});
for(const version of [-1,0,1.3,65536])wrong({version});
for(const icon of ["0000000000000000","fff","z".repeat(16)])wrong({icon});
wrong({script:"foo()"},/desconegut/);wrong({permissions:["mic"]},/desconegut/);
wrong({screens:[]});wrong({refresh:"frame"});wrong({palette:{accent:"#000000"}});wrong({vars:{x:1}});
for(const style of [{font:"system"},{align:0},{fill:"pink"},{scale:"evil()"},{opacity:101},{width:-5}])
  wrong({styles:{bad:style}},/styles.bad/);
wrong({ambient:[{type:"rect",w:466,h:466}]},/repòs/);
wrong({ambient:Array(11).fill(face.layers[0])});
wrong({layers:Array(49).fill(face.layers[0])});
wrong({layers:Array(3).fill({type:"ticks",r:230,length:4,count:60})},/marques/);
wrong({layers:[{type:"image",source:"missing"}]});
wrong({images:{a:{rows:[".1","1"],colors:["#abcdef"]}}});
wrong({images:{a:{rows:[".2"],colors:["#abcdef"]}}});
wrong({images:{a:{rows:["0"],colors:["accent"]}}});
wrong({images:{a:{rows:Array(128).fill("1".repeat(128)),colors:["#abcdef"]},
 b:{rows:Array(128).fill("1".repeat(128)),colors:["#abcdef"]}}},/12 KiB/);
wrong({refresh:"second",ambient:[{type:"text",text:"{second}"}]},/segons/);
layer({text:"Hi {time}",font:"digits"});layer({text:"{date}",font:"dots"});
layer({text:"{missing}"});layer({text:"{minute:02:03}"});layer({text:"{time".repeat(2)});
layer({text:"{date}".repeat(4)});layer({text:"x".repeat(81)});layer({align:"bottom"});
layer({fill:"rgb(0,0,0)"});layer({fill:"text"});layer({style:"fake"});layer({opacity:101});
layer({type:"script"});layer({size:Infinity});layer({text:"{hour}{minute}📆"});
for(const code of ["eval(1)","fetch(1)","Math.floor(1)","new","a.b","1000001","1.1234","1,2","clamp(2,1)",
  "1 ? 2 : 3","1+-","second","elapsed","left","1"+"+1".repeat(20),"1+(".repeat(13)+"1"+")".repeat(13)])formula(code);
const tap=op=>({x:233,y:233,w:88,h:60,do:[op]});
for(const op of [{exit:true},{open:"app.casa"},{open:"app."},{open:"settings"},{open:"voice"},{open:"https://example.test"}])wrong({taps:[tap(op)]});
edit(v=>v.screens[1].id=v.screens[0].id);
edit(v=>v.screens[0].after={seconds:3601,goto:v.screens[0].id});
edit(v=>v.screens[0].taps=[tap({open:"home"})]);
edit(v=>v.screens[0].taps=[tap({set:"absent",value:1})]);
edit(v=>v.screens[0].taps=[tap({roll:"euros",sides:0})]);
edit(v=>v.screens[0].taps=[tap({goto:"absent"})]);
edit(v=>v.screens[0].taps[0].do=[{exit:true},{goto:v.screens[0].id}]);
edit(v=>v.vars.hour=6);edit(v=>v.vars.euros=-1);edit(v=>v.vars.euros=65536);
const exp=compile(JSON.stringify(sample));assert.equal(exp.size,exp.bytes.length);
assert.equal(exp.bytes[4],0);assert.equal(exp.bytes[5],1);assert.equal(exp.pages,2);
assert.equal(info(exp.bytes).id,"meridia");assert.equal(info(exp.bytes).crc,exp.crc);
assert.deepEqual(compile(sample).bytes,exp.bytes);
assert.throws(()=>info(exp.bytes.slice(0,23)));assert(maxBytes===12288);
const out="build/designs";fs.mkdirSync(out,{recursive:true});
const numbers=[
  "1+2*3","(1+2)*3","-1 - -2","1.005*1000","choose(0,1,2)","min(1,-2)","max(1,-2)",
  "0 || 1 && 0","3==3 && !0","3!=2","round(2.5)","round(-2.5)","abs(-3)","floor(-1.1)","ceil(-1.1)",
  "clamp(8,3,7)","sin(90)","cos(180)","65535*65535","100/0","123%0","7%3","3<=4","0>=1",
  "hour24*60+minute","weather && battery>=10","battery<90","3>2"
];
const program={...face,id:"formules",layers:[...numbers.map(x=>({type:"circle",x,r:2})),
  {type:"text",text:"{time} {dayName} {minute:02} {1:03} {2:04} {67:clock}"},
  {type:"text",text:"{12.34:fixed1}|{1.25:fixed2}|{-2:int}"}],
  taps:[tap({open:"app.ritme"})]};
fs.writeFileSync(out+"/formules.mic2",compile(program).bytes);
const dice={...app,id:"tria",vars:{n:0,turn:0,selected:0},screens:[{id:"start",layers:face.layers,
  taps:[{...tap({}),do:[{roll:"n",sides:6},{set:"turn",value:"turn+1"},{set:"selected",value:"n*2"},{goto:"test"}]}]},
  {id:"test",after:{seconds:4,goto:"start"},layers:[{type:"text",text:"{n}"}]}]};
fs.writeFileSync(out+"/tria.mic2",compile(dice).bytes);
// Keep all self-contained manual examples and both protocol vectors executable.
for(const section of ["mica2","mic2"]){
  const md=fs.readFileSync("docs/"+section+".md","utf8");
  const docs=[...md.matchAll(/```json\n([^]*?)\n```/g)].map(m=>read(m[1])).filter(o=>o.format==="MICA2");
  const hex=[...md.matchAll(/```hex\n([^]*?)\n```/g)].map(m=>m[1].replace(/\s/g,""));
  assert.equal(docs.length,2);
  if(section==="mic2")assert.equal(hex.length,2);
  docs.forEach((doc,i)=>{
    const info=compile(doc);
    if(section==="mic2"){
      assert.equal(Buffer.from(info.bytes).toString("hex"),hex[i]);
      assert(md.includes(info.size+" bytes amb CRC "+String.fromCharCode(96)+info.crc));
    }
    fs.writeFileSync(out+"/manual-"+doc.id+".mic2",info.bytes);
  });
}
console.log("MICA2 · author guide examples and wire test vectors OK");
const tmp=fs.mkdtempSync(path.join(os.tmpdir(),"mica-cli-"));
try {
  const cmd=(...args)=>spawnSync(process.execPath,[path.resolve("sdk/mica.cjs"),...args],{cwd:tmp,encoding:"utf8"});
  for(const [kind,id,ext] of [["face","esfera","micaface"],["app","prova","micaapp"]]){
    assert.equal(cmd("new",kind,id).status,0);assert.notEqual(cmd("new",kind,id).status,0);
    const file=id+"."+ext;
    assert.equal(cmd("check",file).status,0);assert.equal(cmd("build","out",file).status,0);
    assert.deepEqual(fs.readFileSync(path.join(tmp,"out",kind+"-"+id+".mic2")),Buffer.from(compile(fs.readFileSync(path.join(tmp,file),"utf8")).bytes));
    assert.notEqual(cmd("check",file,file).status,0);
  }
  assert.notEqual(cmd("new","face","../path").status,0);
} finally {fs.rmSync(tmp,{recursive:true,force:true})}
console.log("MICA2 · compiler, strict field checks, budgets, safe actions, deterministic bytes and CLI OK");
// Maximal row of tick marks with same-box rotations and opacity changes.
// This fixture goes through the native two-band render equivalence test.
const stress=[
  {type:"ticks",r:224,length:16,count:60,stroke:3,start:"second*15"},
  {type:"ticks",r:193,length:7,count:60,stroke:2,start:"-second*1111",sweep:283,fill:"#FA5E32"},
  {type:"line",x:95,y:"80 + second%2*315",x2:370,y2:"395 - second%2*315",stroke:3},
  {type:"arc",r:171,stroke:5,start:"-second*17",sweep:"second*41%361"},
  {type:"hand",length:224,stroke:7,angle:"second*90",tail:74,fill:"#DDF45A"},
  {type:"rect",x:"second*9",y:124,w:90,h:42,radius:14,opacity:"second*4%101"},
  {type:"circle",x:233,y:67,r:"second*5-80",fill:"#0B5255",when:"second%2"},
  {type:"image",x:233,y:343,source:"pixel",scale:"second%5+1"},
  {type:"text",text:"{second:02}",font:"pixel",x:102,y:315,size:70},
  {type:"text",text:"{second:02}",font:"dots",x:233,y:315,size:70},
  {type:"text",text:"{second:02}",font:"segment",x:355,y:315,size:70},
  {type:"text",text:"Màx. {second:02} · {date}",size:46,y:162,align:"left",x:24,width:400},
  {type:"text",text:"{second:02}",font:"digits",size:96,y:231,x:435,width:300,align:"right"},
  {type:"bar",x:233,y:388,w:230,h:18,value:"second",max:59,radius:9},
  {type:"line",x:-1000000,x2:1000000,y:"second*5",y2:182,stroke:2,fill:"#3355DD"}
];
while(stress.length<48)stress.push({type:"line",x:233,y:233,x2:60+stress.length*7,y2:"410-second",stroke:2,opacity:48});
fs.writeFileSync(path.join(out,"stress.mic2"),compile({...face,refresh:"second",layers:stress,
  images:{pixel:{colors:["#D3BBAA"],rows:[".1".repeat(63)+"1"]}}}).bytes);
