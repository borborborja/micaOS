#!/usr/bin/env node
// The quick panel uses the same MICA2 program as the optional workshop
// download. No reserved user slot or second implementation of its controls.
const assert=require("node:assert/strict"),fs=require("node:fs"),path=require("node:path");
const Mica=require("../sdk/mica.js");
const lamp=Mica.compile(fs.readFileSync(path.join(__dirname,"../designs/apps/llanterna.micaapp"),"utf8"));
assert.equal(lamp.kind,"app");
assert.equal(lamp.id,"llanterna");
assert.deepEqual(lamp.source.vars,{to:0,nivell:3});
assert.deepEqual(Object.keys(lamp.source.vars),["to","nivell"]);
assert.equal(lamp.source.screens[2].id,"pausa");
const lines=[];
for(let i=0;i<lamp.size;i+=24)lines.push("  "+lamp.bytes.slice(i,i+24).join(",")+",");
const output="#pragma once\nstatic constexpr unsigned char bundledLamp[]={\n"+lines.join("\n")+"\n};\n";
const file=path.join(process.argv[2],"mica_lamp.h");
fs.mkdirSync(path.dirname(file),{recursive:true});
if(!fs.existsSync(file)||fs.readFileSync(file,"utf8")!==output)fs.writeFileSync(file,output);
