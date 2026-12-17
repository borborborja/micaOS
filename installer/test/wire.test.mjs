// Execute the produced offline HTML and the real bundled esptool-js, emulating only
// the serial device. Independently inflate the stream and compare with build outputs.
import assert from "node:assert/strict";
import { readFile,mkdtemp,rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { inflateSync } from "node:zlib";
import { createHash } from "node:crypto";
import { test } from "node:test";
import { chromium } from "playwright-core";

function target() {
  const events=window.events={addresses:[],signals:0,sync:0,ram:0,blocks:0,opens:[],errors:[]};
  const u32=(p,i)=>new DataView(p.buffer,p.byteOffset,p.byteLength).getUint32(i,true);
  function frame(bytes){
    const wire=[192];
    for(const c of bytes){
      if(c===192)wire.push(219,220);
      else if(c===219)wire.push(219,221);
      else wire.push(c);
    }
    wire.push(192);
    return Uint8Array.from(wire);
  }
  function unpack(body){
    if(body[0]!==192||body[body.length-1]!==192)throw Error("SLIP");
    const result=[];
    for(let i=1;i<body.length-1;i++){
      if(body[i]===219)result.push(body[++i]===220?192:219);
      else result.push(body[i]);
    }
    return Uint8Array.from(result);
  }
  let controller,address,parts,seq,readBase=0,bytesRead=0,block=0;
  const fromHex=s=>s.match(/../g).map(x=>parseInt(x,16));
  const size=32*1024*1024;
  const fullDigest="89777fbd517e5574cfef32a93c3ec0b7";
  function deliver(){
    if (bytesRead===block){
      controller.enqueue(frame(fromHex(readBase===0?"63fa6c4531c70113c7024c9625f28e38":"ec87a838931d4d5d2e94a04644788a55")));
      events.read=readBase+block;
      return;
    }
    const chunk=new Uint8Array(4096);
    if(readBase+bytesRead===0){chunk[0]=0xe9;chunk[12]=9;}
    controller.enqueue(frame(chunk));
    bytesRead+=chunk.length;
  }
  async function write(body){
    try{
      const payload=unpack(body),op=payload[1],data=payload.slice(8);
      if(payload.length===4) {
        if(u32(payload,0)!==bytesRead)throw Error("bad read ack");
        deliver();return;
      }
      const ack=(value=0,bytes=[])=>{
        const packet=new Uint8Array(10+bytes.length);
        packet[0]=1;packet[1]=op;
        const dv=new DataView(packet.buffer);
        dv.setUint16(2,bytes.length+2,true);
        dv.setUint32(4,value,true);
        packet.set(bytes,8);
        controller.enqueue(frame(packet));
      };
      switch(op){
        case 0x08:for(let k=0;k<8;k++)ack(1);events.sync++;break;
        case 0x14:{
          const security=new Uint8Array(20);
          security[12]=9;security[16]=1;ack(0,security);break;
        }
        case 0x0a:ack(u32(data,0)===0x60002058?0x1940ef:0);break;
        case 0x0b:
          if(data.length!==24||u32(data,4)!==size)throw Error("wrong flash size");
          events.spi=size;ack();break;
        case 0xd2:
          if(events.spi!==size)throw Error("missing SPI setup");
          readBase=u32(data,0);block=u32(data,4);bytesRead=0;
          if(readBase!==(events.read||0)||u32(data,8)!==4096)throw Error("bad read");
          ack();deliver();break;
        case 0x12:case 0x05:case 0x09:case 0x0d:case 0x0f:ack();break;
        case 0x07:events.ram+=u32(data,0);ack();break;
        case 0x06:ack();controller.enqueue(frame([79,72,65,73]));break;
        case 0x10:
          address=u32(data,12);parts=[];seq=0;events.addresses.push(address);ack();break;
        case 0x11:{
          const chunk=data.slice(16);
          if(u32(data,4)!==seq++||u32(data,0)!==chunk.length)throw Error("bad sequence");
          if(chunk.reduce((s,n)=>s^n,0xef)!==u32(payload,4))throw Error("bad XOR checksum");
          events.blocks++;
          parts.push(btoa(String.fromCharCode(...chunk)));ack();break;
        }
        case 0xd1:{
          if(events.spi!==size || !window.eraseRegion || data.length!==8)throw Error("unexpected erase");
          await window.eraseRegion(u32(data,0),u32(data,4));
          ack();break;
        }
        case 0x13:{
          if(window.flashCheck){ack(0,await window.flashCheck(u32(data,0),u32(data,4)));break;}
          if(u32(data,0)===0&&u32(data,4)===size){ack(0,fromHex(fullDigest));break;}
          if(address!==u32(data,0))throw Error("bad MD5 address");
          const md5=await window.flashMD5(parts,address,u32(data,4));ack(0,md5);break;
        }
        default:throw Error("unknown opcode "+op.toString(16));
      }
    }catch(error){events.errors.push(error.message);throw error;}
  }
  const port={
    getInfo(){return {usbVendorId:0x303a,usbProductId:0x1001};},
    async open(options){
      events.opens.push(options.baudRate);
      this.readable=new ReadableStream({start(incoming){controller=incoming;}});
      this.writable=new WritableStream({write});
    },
    async setSignals(){events.signals++;},
    async close(){this.readable=null;this.writable=null;events.closed=true;}
  };
  Object.defineProperty(navigator,"serial",{value:{async requestPort(){return port;}}});
}
test("offline installer drives ROM, stub, compressed SLIP blocks and MD5 via real esptool-js", {timeout:45000}, async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined});
  const page=await browser.newPage();
  const inputs=[],errors=[],logs=[];
  const root=new URL("../../build/",import.meta.url);
  const manifest=JSON.parse(await readFile(new URL("installer/manifest.json",root),"utf-8"));
  try{
    await page.exposeFunction("flashMD5",async (enc,address,len)=>{
      const data=inflateSync(Buffer.concat(enc.map(x=>Buffer.from(x,"base64"))));
      const part=manifest.parts[inputs.length];
      if(part?.offset!==address||len!==data.length)throw Error("length or order");
      if(!data.equals(await readFile(new URL("installer/"+part.path,root))))throw Error("raw data mismatch");
      inputs.push(part.path);
      return Array.from(createHash("md5").update(data).digest());
    });
    page.on("pageerror",e=>errors.push(e.message));
    page.on("console",log=>logs.push(log.text().slice(-150)));
    await page.addInitScript(target);
    await page.goto(new URL("Installa-micaOS.html",root).href);
    await page.locator("#extras summary").click();await page.locator("#music").check();
    await page.locator("#install").click();
    await page.waitForFunction(()=>window.events.errors.length>0||!document.getElementById("install").disabled,null,{timeout:35000});
    const result=await page.evaluate(()=>window.events);
    assert.deepEqual(result.errors,[]);
    assert.equal(result.spi,32*1024*1024);
    assert.deepEqual(errors,[]);
    assert.match(await page.locator("#status").textContent(),/instal·lat i verificat/);
    assert.deepEqual(inputs,manifest.parts.map(p=>p.path));
    assert.deepEqual(result.addresses,manifest.parts.map(p=>p.offset));
    assert.ok(result.ram>0 && result.closed && result.signals>0 && result.blocks>8);
  }catch(e){
    console.log("Serial events",await page.evaluate(()=>window.events),"status",await page.textContent("#status"),"logs",logs.slice(-8));throw e;
  }finally{await browser.close();}
});

test("real serial codec reads the complete flash, consumes trailing hashes and restores an approved backup", {timeout:140000}, async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined});
  const page=await browser.newPage({viewport:{width:390,height:844}});
  const temp=await mkdtemp(join(tmpdir(),"mica-flash-"));
  const file=new URL("../../build/Installa-micaOS.html",import.meta.url);
  const bytes=Buffer.alloc(32*1048576);
  bytes[0]=0xe9;bytes[12]=9;
  const digest=createHash("sha256").update(bytes).digest("hex");
  let position=0;
  const logs=[];
  try{
    page.on("console",line=>logs.push(line.text().slice(-135)));
    await page.exposeFunction("flashMD5",async(enc,address,len)=>{
      const chunk=inflateSync(Buffer.concat(enc.map(x=>Buffer.from(x,"base64"))));
      assert.equal(len,1048576);assert.equal(address,position);
      assert.ok(chunk.equals(bytes.subarray(position,position+len)));
      position+=len;
      return Array.from(createHash("md5").update(chunk).digest());
    });
    await page.addInitScript(target);
    await page.goto(file.href);
    const download=page.waitForEvent("download",{timeout:90000});
    const result=await Promise.all([download,page.locator("#backup").click()]);
    const name=result[0].suggestedFilename();
    assert.equal(name,"Waveshare-175C-"+digest+".bin");
    const path=join(temp,name);
    await result[0].saveAs(path);
    assert.ok(bytes.equals(await readFile(path)));
    await page.waitForFunction(()=>!document.getElementById("install").disabled);
    const events=await page.evaluate(()=>window.events);
    assert.equal(events.read,bytes.length);assert.deepEqual(events.errors,[]);
    assert.deepEqual(events.addresses,[]);
    await page.locator("#extras summary").click();
    const wrong=join(temp,"Waveshare-175C-"+"a".repeat(64)+".bin");
    await result[0].saveAs(wrong);
    await page.locator("#image").setInputFiles(wrong);
    await page.locator("#restoreInfo[data-state=error]").waitFor();
    assert.ok(await page.locator("#restore").isDisabled());
    await page.locator("#image").setInputFiles(path);
    await page.locator("#restoreInfo[data-state=done]").waitFor();
    assert.ok(await page.locator("#restore").isDisabled());
    assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
    await page.locator("#overwrite").check();
    await page.locator("#restore").click();
    await page.waitForFunction(()=>window.events.errors.length>0 || !document.getElementById("install").disabled,null,{timeout:35000});
    assert.deepEqual(await page.evaluate(()=>window.events.errors),[]);
    assert.equal(position,bytes.length);
    assert.match(await page.locator("#status").textContent(),/restaurada i verificada/);
    assert.ok(await page.locator("#restore").isDisabled());
  }catch(e){
    console.log("Serial events",await page.evaluate(()=>window.events),"status",await page.textContent("#status"),"logs",logs.slice(-8));throw e;
  }finally{await browser.close();await rm(temp,{recursive:true,force:true});}
});

test("lost PIN reset checks the installed app, touches three user partitions only and fails closed on a bad erasure", {timeout:54000},async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined});
  const file=new URL("../../build/Installa-micaOS.html",import.meta.url);
  const bytes=Buffer.alloc(32*1048576,0x21);
  const table=await readFile(new URL("../../build/installer/partitions.bin",import.meta.url));
  const app=await readFile(new URL("../../build/installer/firmware.bin",import.meta.url));
  const regions=[];
  table.copy(bytes,0x8000);
  let broken=true;
  const page=await browser.newPage({viewport:{width:360,height:800}});
  try{
    await page.exposeFunction("flashCheck",(addr,len)=>
      Array.from(createHash("md5").update(bytes.subarray(addr,addr+len)).digest()));
    await page.exposeFunction("eraseRegion",(addr,len)=>{
      assert.ok(addr%4096===0&&len%4096===0&&len>0);
      assert.ok(addr===0x9000&&len===0x5000 || addr>=0x1010000 && addr+len<=bytes.length);
      regions.push([addr,len]);
      if(!broken)bytes.fill(255,addr,addr+len);
    });
    await page.addInitScript(target);
    await page.goto(file.href);
    await page.locator("#extras summary").click();
    await page.locator("#showReset").click();
    const erase=page.locator("#erase");
    assert.ok(await erase.isDisabled());
    async function confirm(){
      await page.locator("#resetWord").fill("ESBORRA");
      await page.locator("#removeData").check();
      assert.ok(await erase.isDisabled());
      await page.locator("#resetWord").fill("ESBORRA-MICA");
      assert.ok(await erase.isEnabled());
      await erase.click();
      await page.waitForFunction(()=>!document.getElementById("install").disabled);
      assert.ok(await erase.isDisabled());
      assert.equal(await page.locator("#resetWord").inputValue(),"");
      assert.equal(await page.locator("#removeData").isChecked(),false);
    }
    await confirm();
    assert.match(await page.locator("#eraseInfo").textContent(),/No s’ha esborrat res/);
    assert.deepEqual(regions,[]);
    app.copy(bytes,0x490000);
    const before=Buffer.from(bytes);
    await confirm();
    assert.match(await page.locator("#eraseInfo").textContent(),/incomplet/);
    assert.deepEqual(regions,[[0x1010000,1048576]]);
    assert.ok(bytes.equals(before));
    broken=false;
    await confirm();
    assert.match(await page.locator("#eraseInfo").textContent(),/esborrades i verificades/);
    assert.deepEqual(regions.at(-1),[0x9000,0x5000]);
    before.fill(255,0x9000,0xe000);
    before.fill(255,0x1010000);
    assert.ok(bytes.equals(before));
    assert.deepEqual(await page.evaluate(()=>window.events.errors),[]);
    assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
  }finally{await browser.close();}
});
