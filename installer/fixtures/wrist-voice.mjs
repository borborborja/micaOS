// Feed the production BLE capture worker through Chrome's emulated central.
// The temporary test watch has its own synthetic mic and speaker.
import {spawn} from "node:child_process";
import {createInterface} from "node:readline";
import {once} from "node:events";
import {setTimeout as delay} from "node:timers/promises";
import {readFile} from "node:fs/promises";
import {createHash} from "node:crypto";
import {strict as assert} from "node:assert";
import {central} from "./gatt.mjs";
export async function voicePeripheral(page){
  const digest=createHash("sha256").update(await readFile("build/firmware/HaloWatch.ino.bin")).digest("hex");
  const guest=spawn("build/web-voice-peer",[],{stdio:["pipe","pipe","inherit"],env:{...process.env,MICA_LAB_IMAGE:digest}});
  const events=createInterface({input:guest.stdout})[Symbol.asyncIterator]();
  let queue=Promise.resolve(),frames=0,tx=0,dropped=false;
  async function command(line){
    guest.stdin.write(line+"\n");
    const {value,done}=await events.next();assert(!done,"BLE guest stopped");
    const [result,...parts]=value.split(" ");
    for(const entry of parts){
      if(entry[0]!=="n")continue;
      const data=Buffer.from(entry.slice(1),"hex");
      if(data[0]===86)frames++;
      await gatt.notify(data);
    }
    return Number(result);
  }
  const execute=line=>queue=queue.then(()=>command(line));
  const ok=async line=>assert.equal(await execute(line),0);
  const gatt=await central(page,async(op,bytes)=>{
    if(op==="connect"){await ok("connect");await ok("secure");return 0}
    if(op==="subscribe"){await ok("notify");return 0}
    if(bytes[0]===80)tx++;
    const status=await execute("data "+bytes.toString("hex"));
    if(bytes[0]===64)await ok("poll");
    return status;
  });
  async function ask(mode){
    const until=Date.now()+26000;
    await ok("speak-"+mode);
    while(true){
      await delay(18);await ok("poll");
      if(!await execute(mode==="blocked"?"check-web-blocked":"check-"+mode))return;
      if(Date.now()>until)throw Error("Playback not confirmed · "+mode+" · "+await page.textContent("#wristStatus")+" "+frames+" / "+tx);
    }
  }
  return {
    async exercise(tab){
      await tab("ble");await page.click("#connectBLE");
      await page.locator("#bleReport").filter({hasText:/Connexió establerta/}).waitFor();
      assert(!await page.isChecked("#wristEnabled"));
      const prior=await page.evaluate(()=>[window.micTests.opened,window.micTests.plays]);
      await ask("blocked");
      await page.check("#wristEnabled");
      await ask("silent");assert.equal(tx,0);
      await page.waitForTimeout(500);
      await ask("original");assert.equal(tx,4);assert.equal(frames,75);
      assert.deepEqual(await page.evaluate(()=>[window.micTests.opened,window.micTests.plays]),prior);
      await tab("start");assert(!await page.isChecked("#wristEnabled"));
      await tab("ble");await page.click("#disconnectBLE");
      await ok("disconnect");dropped=true;
      console.log("Mica Web · physical voice path, opt-in, 75 ADPCM frames, real Talk, silent and 4 speaker frames OK");
    },
    async close(){
      if(guest.exitCode!==null)return;
      const ended=once(guest,"exit");
      if(dropped)guest.stdin.end();else guest.kill();
      await ended;
    }
  };
}
