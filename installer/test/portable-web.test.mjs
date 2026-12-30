import {test} from "node:test";
import assert from "node:assert/strict";
import {readFile} from "node:fs/promises";
import {createContext,runInContext} from "node:vm";
import {crc32} from "node:zlib";
import {webcrypto} from "node:crypto";

const context=createContext({crypto:webcrypto,TextEncoder,TextDecoder,Uint8Array,DataView,btoa,setTimeout});
const wire=runInContext(await readFile(new URL("../../browser/portable-wire.js",import.meta.url),"utf8")+"\nMicaWire",context);
const prefs=Buffer.from(JSON.stringify({name:"Mica",lang:2,city:"Olot",brightness:4,pixel:1,idle:2,speech:2}));
for(const cable of [false,true])test("Wrist consent, sequence, CRC and lost replies over "+(cable?"USB":"BLE"),async()=>{
  let turn=0,mode,current,seq=0,consent=false,prev,part=0;
  const ask=[],received=[];
  const data=Buffer.from(Array.from({length:881},(_,i)=>(i+141)&255));
  const files=[["settings.json",prefs],["slot-03.mw",data]];
  async function exchange(request){
    if(cable){
      const packet=wire.serial(request);
      assert.ok(packet.length<=512);
      const lines=packet.trim().split("\n"),parts=lines.map((s,i)=>{
        assert.equal(s.slice(0,9),"mica b"+String(i).padStart(2,"0")+(i+1===lines.length?"=":"+"));
        return Buffer.from(s.slice(9),"base64");
      });
      assert.deepEqual(Buffer.concat(parts),Buffer.from(request));
    }else assert.ok(request.length<=172);
    if(prev){assert.deepEqual(request,prev);prev=null}
    else if(turn++%3===0){prev=request;return null}
    assert.equal(wire.get(request,6),seq++);
    let status=0,result=Buffer.alloc(0);
    const op=String.fromCharCode(request[1]);
    if("PG".includes(op)){
      mode=op;current=-1;assert.equal(request[10],1);status=1;
    }else if(op==="?"){
      consent=true;
    }else{
      assert.ok(consent);
      if(op==="I"){
        assert.equal(mode,"G");
        if(++current===files.length)status=6;
        else{
          const [name,bytes]=files[current];
          result=Buffer.concat([Buffer.alloc(4),Buffer.from(name)]);result.writeUInt32LE(bytes.length);part=0;
        }
      }else if(op==="R"){
        const bytes=files[current][1];
        result=bytes.subarray(part,part+(cable?1024:160));part+=result.length;
      }else if(op==="W"){
        assert.equal(mode,"P");++current;
        received.push({name:Buffer.from(request.subarray(18)).toString(),size:wire.get(request,10),sum:wire.get(request,14),bytes:[]});
      }else if(op==="D"){
        received[current].bytes.push(request.subarray(10));
      }else if(op==="F"){
        const bytes=mode==="G"?files[current][1]:Buffer.concat(received[current].bytes);
        result=Buffer.alloc(4);result.writeUInt32LE(crc32(bytes));
      }else assert.equal(op,"E");
    }
    return Buffer.concat([request.subarray(0,10),Buffer.of(status),result]);
  }
  const session=()=>wire.session(cable,exchange,msg=>ask.push(msg),()=>false);
  const a=session(),snapshot=await a.collect(true);await a.close();
  assert.match(ask[0],/\d{4}.*Permet/);assert.equal(snapshot.state.city,"Olot");
  assert.deepEqual(Buffer.from(snapshot.entries.get("slot-03.mw")),data);
  consent=false;seq=0;
  const b=session();await b.restore({name:"Sol"},snapshot.entries);await b.close();
  assert.deepEqual(received.map(x=>x.name),["slot-03.mw","settings.json"]);
  assert.deepEqual(Buffer.concat(received[0].bytes),data);
  for(const entry of received){
    const bytes=Buffer.concat(entry.bytes);
    assert.equal(bytes.length,entry.size);assert.equal(crc32(bytes),entry.sum);
  }
  assert.equal(Buffer.concat(received[1].bytes).toString(),'{"name":"Sol"}');
});
test("Rejection, dropped connection and mismatched nonce never start a second restore",async()=>{
  for(const problem of ["refused","disconnect","nonce"]){
    let dropped=false;const commands=[];
    const s=wire.session(false,async req=>{
      const op=String.fromCharCode(req[1]);commands.push(op);
      if(dropped)throw Error("Desconnectada");
      const reply=Buffer.concat([req.subarray(0,10),Buffer.of(problem==="refused"?2:1)]);
      if(problem==="nonce")reply[2]^=1;
      if(problem==="disconnect")dropped=true;
      return reply;
    },()=>{},()=>false);
    await assert.rejects(s.restore({name:"Sol"}),problem==="refused"?/rebutjat/:problem==="disconnect"?/Desconnectada/:/resposta/);
    await s.close();
    assert.ok(commands.every(op=>"PX?".includes(op)));
  }
});
test("Untrusted filenames, oversized slots and invalid replies abort before applying settings",async()=>{
  let calls=0;
  const s=wire.session(true,async()=>{calls++;throw Error("unexpected")},()=>{},()=>false);
  for(const file of ["../R001.pcm","settings.json","private.json","slot-13.mw","slot-16.mw","R03.pcm","R003.ogg"]){
    await assert.rejects(s.restore({},new Map([[file,new Uint8Array(51401)]])),/transferència/);
  }
  for(const file of ["slot-08.mw","slot-14.mw","slot-15.mw"])
    await assert.rejects(s.restore({},new Map([[file,new Uint8Array(768*1024+25)]])),/transferència/);
  assert.equal(calls,0);
});
