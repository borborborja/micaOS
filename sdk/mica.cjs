#!/usr/bin/env node
"use strict";
const fs=require("node:fs"),path=require("node:path"),Mica=require("./mica.js");
const help="micaOS · MICA2\n  node sdk/mica.cjs check fitxer...\n  node sdk/mica.cjs build directori fitxer...\n  node sdk/mica.cjs new face|app identificador";
const [action,...argv]=process.argv.slice(2);
function run(){
  if(!action||action==="--help"){console.log(help);return}
  if(action==="new"){
    const [kind,id]=argv;
    if(argv.length!==2||!["face","app"].includes(kind))throw Error(help);
    const src={format:"MICA2",kind,id,version:1,title:id,subtitle:"El meu primer disseny"};
    const time={type:"text",text:"{time}",size:96,font:"pixel",fill:"accent"};
    if(kind==="face"){
      src.layers=[time,{type:"text",text:"{date}",y:330}];
      src.taps=[{x:233,y:233,w:310,h:125,do:[{open:"assistant"}]}];
    }else{
      src.vars={total:0};
      src.screens=[{id:"start",layers:[{...time,text:"{total}",y:186},{type:"rect",y:317,w:200,h:66,radius:33,fill:"accent"},
        {type:"text",y:317,text:"+1",fill:"#101716",font:"bold"}],
        taps:[{x:233,y:317,w:200,h:66,do:[{set:"total",value:"total + 1"}]}]}];
    }
    Mica.compile(src);
    const name=id+(kind==="face"?".micaface":".micaapp");
    fs.writeFileSync(name,JSON.stringify(src,null,2)+"\n",{flag:"wx"});
    console.log("Creat "+name);return;
  }
  if(!["check","build"].includes(action))throw Error(help);
  const out=action==="build"?argv.shift():null;
  if(!argv.length)throw Error(help);
  const names=new Set(),results=[];
  for(const file of argv){
    try{
      const data=fs.readFileSync(file);
      if(data.length>Mica.maxSource||data[0]===239)throw Error("cal UTF-8 sense BOM, màxim 64 KiB");
      const d=Mica.compile(new TextDecoder("utf-8",{fatal:true}).decode(data));
      const extension=d.kind==="face"?".micaface":".micaapp";
      if(!file.endsWith(extension))throw Error("l’extensió ha de ser "+extension);
      const target=d.kind+"-"+d.id+".mic2";
      if(names.has(target))throw Error("identificador repetit en aquest lot");
      names.add(target);
      results.push({target,d});
      console.log([file,d.title,"v"+d.revision,d.layers+" capes",d.targets+" zones",d.size+" B","CRC "+d.crc].join(" · "));
      for(const s of d.warnings)console.warn("  "+s);
    }catch(e){process.exitCode=1;console.error(file+" · "+e.message)}
  }
  if(out&&!process.exitCode){
    fs.mkdirSync(out,{recursive:true});
    for(const {target,d} of results)fs.writeFileSync(path.join(out,target),d.bytes);
  }
}
try{run()}catch(e){console.error(e.message);process.exitCode=1}
