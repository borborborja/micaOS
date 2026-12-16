#!/usr/bin/env node
// Generate the checked-in JSON Schema. Cross-field constraints, UTF-8 byte
// lengths, action ordering, resource budgets and formulas live in mica.js.
"use strict";
const fs=require("node:fs"),path=require("node:path");
const ref=name=>({$ref:"#/$defs/"+name});
const object=(properties,required=[])=>({type:"object",properties,required,additionalProperties:false});
const number=(minimum,maximum)=>({type:"integer",minimum,maximum});
const choices=(...items)=>({enum:items});
const array=(items,minItems,maxItems)=>({type:"array",items,minItems,maxItems});
const union=(...names)=>({oneOf:names.map(ref)});
const dictionary=(additionalProperties,maxProperties)=>({type:"object",propertyNames:ref("name"),additionalProperties,maxProperties});
const identifier=maxLength=>({type:"string",pattern:"^[a-z][a-z0-9_]*$",maxLength,not:{const:"constructor"}});
const label=maxLength=>({type:"string",minLength:1,maxLength,pattern:"^[^|{}\\u0000-\\u001f]+$"});
const expression=(minimum=-1000000,maximum=1000000)=>({oneOf:[
  {type:"number",minimum,maximum},
  {type:"string",minLength:1,maxLength:160,pattern:"^[a-z0-9_ .()+*/%<>=!&|,\\t\\r\\n-]+$"}
]});
const defs={
  name:identifier(24),id:{...identifier(12),not:choices("constructor","casa")},
  rgb:{type:"string",pattern:"^#[a-fA-F0-9]{6}$"},
  fill:union("name","rgb"),expression:expression(),size:expression(0),opacity:expression(0,100),
  font:choices("sans","bold","digits","pixel","dots","segment"),align:choices("left","center","right"),
  asset:object({colors:array(ref("fill"),1,15),rows:array({type:"string",pattern:"^[.0-9a-fA-F]{1,128}$"},1,128)},["colors","rows"]),
  style:object({fill:ref("fill"),opacity:ref("opacity"),font:ref("font"),size:ref("size"),width:ref("size"),align:ref("align"),
    stroke:ref("size"),radius:ref("size"),scale:ref("size")}),
  set:object({set:ref("name"),value:ref("expression")},["set","value"]),
  roll:object({roll:ref("name"),sides:number(1,65535)},["roll","sides"]),
  goto:object({goto:ref("name")},["goto"]),
  exit:object({exit:{const:true}},["exit"]),
  open:object({open:{oneOf:[choices("assistant","today","alarms","weather","home","menu"),
    {type:"string",pattern:"^app\\.[a-z][a-z0-9_]{0,11}$",not:choices("app.casa","app.constructor")}]}},["open"]),
  after:object({seconds:number(1,3600),goto:ref("name")},["seconds","goto"])
};
for(const kind of ["face","app"]){
  const face=kind==="face";
  defs[kind+"Tap"]=object({x:number(0,466),y:number(0,466),w:number(16,466),h:number(16,466),
    when:ref("expression"),do:array(face?ref("open"):union("set","roll","goto","exit"),1,face?1:12)},
    ["x","y","w","h","do"]);
}
const types={
  rect:["w h radius","w h"],circle:["r","r"],arc:["r stroke start sweep","r"],
  line:["x2 y2 stroke","x2 y2"],hand:["length angle stroke tail","length angle"],
  ticks:["r length stroke start sweep count","r length count"],bar:["w h value max radius","w h value"],
  text:["text size width align font","text"],image:["source scale","source"],weather:["scale",""],pet:["scale",""]
};
const special={x2:ref("expression"),y2:ref("expression"),start:ref("expression"),sweep:expression(0,360),
  angle:ref("expression"),value:ref("expression"),source:ref("name"),count:number(1,60),
  text:{type:"string",minLength:1,maxLength:256},align:ref("align"),font:ref("font")};
for(const [type,[props,required]] of Object.entries(types)){
  const fields={type:{const:type},x:ref("expression"),y:ref("expression"),style:ref("name"),
    when:ref("expression"),fill:ref("fill"),opacity:ref("opacity")};
  for(const name of props.split(" "))fields[name]=special[name]||ref("size");
  defs["layer_"+type]=object(fields,["type",...required.split(" ").filter(Boolean)]);
}
defs.layer=union(...Object.keys(types).map(name=>"layer_"+name));
defs.ambient={allOf:[union("layer_arc","layer_line","layer_hand","layer_ticks","layer_text"),{properties:{count:number(1,12)}}]};
defs.screen=object({id:ref("name"),layers:array(ref("layer"),1,48),taps:array(ref("appTap"),0,12),after:ref("after")},["id","layers"]);
const meta={
  $schema:{type:"string",maxLength:512},format:{const:"MICA2"},id:ref("id"),version:number(1,65535),
  title:label(22),subtitle:label(30),tint:number(0,4),
  icon:{type:"string",pattern:"^[a-fA-F0-9]{16}$",not:{const:"0000000000000000"}},
  refresh:{enum:["minute","second"],default:"minute"},
  palette:{...dictionary(ref("rgb"),32),not:{required:["accent"]}},
  images:dictionary(ref("asset"),8),styles:dictionary(ref("style"),32)
};
const required=["format","kind","id","version","title","subtitle"];
defs.face=object({...meta,kind:{const:"face"},layers:array(ref("layer"),1,48),ambient:array(ref("ambient"),1,10),
  taps:array(ref("faceTap"),0,12)},[...required,"layers"]);
defs.app=object({...meta,kind:{const:"app"},vars:dictionary(number(0,65535),8),screens:array(ref("screen"),1,8)},[...required,"screens"]);
const doc={$schema:"https://json-schema.org/draft/2020-12/schema",
  title:"micaOS · MICA2",description:"Esferes .micaface i aplicacions .micaapp. Executa mica.cjs check per validar les expressions, les referències i la mida compilada.",
  ...union("face","app"),$defs:defs};
const file=path.join(__dirname,"mica.schema.json"),body=JSON.stringify(doc,null,2)+"\n";
if(process.argv.includes("--check")){
  if(fs.readFileSync(file,"utf8")!==body)throw Error("Regenera mica.schema.json amb node sdk/schema.cjs");
}else fs.writeFileSync(file,body);
