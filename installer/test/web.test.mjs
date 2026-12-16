import {test} from "node:test";
import {strict as assert} from "node:assert";
import {readFile,stat,writeFile,readdir} from "node:fs/promises";
import {join} from "node:path";
import {createDecipheriv,pbkdf2Sync} from "node:crypto";
import {laboratory} from "../fixtures/live.mjs";
import {central} from "../fixtures/gatt.mjs";
import {createHash} from "node:crypto";

const phrase="Contrassenya de prova 123";
const find=(p,id,pattern)=>p.locator("#"+id).filter({hasText:pattern}).waitFor();
async function save(p){
  await p.fill("#phrase",phrase);await p.fill("#repeat",phrase);
  await p.click("#persist");await find(p,"profileReport",/desat al Mac/);
}
async function unlock(p){
  await p.click("#welcomeBack");await p.fill("#phrase",phrase);
  await p.click("#persist");await find(p,"profileLink",/El meu perfil/);
}
function decode(content){
  const [signature,salt,iv,cipher]=content.split(".");
  assert.equal(signature,"MWEB1");
  const password=pbkdf2Sync(phrase,Buffer.from(salt,"base64url"),600000,32,"sha256");
  const bytes=Buffer.from(cipher,"base64url");
  const dec=createDecipheriv("aes-256-gcm",password,Buffer.from(iv,"base64url"));
  dec.setAAD(Buffer.from("Mica Web 1"));dec.setAuthTag(bytes.subarray(-16));
  return JSON.parse(Buffer.concat([dec.update(bytes.subarray(0,-16)),dec.final()]));
}
test("Mica Web only authorizes the current origin and keeps local controls quiet on launch",async()=>{
  await laboratory(async({page,url,tab})=>{
    const loc=new URL(page.url());
    assert(!loc.hash&&!loc.search&&loc.pathname==="/mica"&&!loc.username);
    const headers=(await page.request.get(loc.href)).headers();
    assert.equal(headers["cache-control"],"no-store");
    assert.match(headers["content-security-policy"],/connect-src 'self'/);
    assert.match(headers["permissions-policy"],/camera=\(\).*microphone=\(self\).*serial=\(self\).*bluetooth=\(self\)/);
    const status=async(origin,session)=>(
      await page.request.post(url.origin+"/web/vault",{data:{op:"read"},headers:{Origin:origin,"X-Mica-Session":session}})
    ).status();
    assert.equal(await status(url.origin,""),403);
    assert.equal(await status("https://example.invalid",url.hash.slice(1)),403);
    assert.equal(await status(url.origin,url.hash.slice(1)),200);
    await tab("voice");
    const result=page.waitForResponse(r=>r.url().endsWith("/web/detect"));
    await page.click("#detect");
    assert.deepEqual(await (await result).json(),{url:"wss://local.example.test"});
    assert.equal(await page.inputValue("#gwKey"),"");
    await page.fill("#gateway","ws://192.168.10.2:18789");
    await page.click("#connect");await find(page,"voiceReport",/Fes servir wss/);
    await tab("home");await page.fill("#haUrl","https://home.example.test");
    await page.fill("#haKey","lab.not-a-secret.fake-for-tests-only");
    await page.fill("#haUrl","http://192.168.1.12:8123");
    assert.equal(await page.inputValue("#haKey"),"");
    await page.click("#discover");await find(page,"discoverInfo",/Tria HTTPS/);
    assert.deepEqual(await page.evaluate(()=>[window.lab,localStorage.length,Object.keys(sessionStorage)]),[0,0,["mica-panel"]]);
    await tab("ble");assert(await page.isVisible("#connectBLE"));
  },{mac:{url:"wss://local.example.test",token:"lab-fake-token"},before:page=>page.addInitScript(()=>{
    window.lab=0;navigator.mediaDevices.getUserMedia=async()=>{window.lab++;throw Error("unexpected mic")};
  })});
});
test("MWEB1 round trip, wrong passphrase, tampered copy, cancelled import and explicit restore",async()=>{
  await laboratory(async({page,tab,base,ready})=>{
    await tab("settings");await page.fill("#name","Papallona");await page.selectOption("#face",{index:3});
    await page.click("#wifiOptions summary");await page.fill("#ssid","xarxa-prova");await page.fill("#wifiKey","lab-0123456");
    await tab("profile");await page.click("#persist");await find(page,"profileReport",/Ajustos/);
    await tab("settings");await page.click("#apply");await find(page,"settingsInfo",/aplicats/);
    await tab("voice");await page.fill("#gwKey","token-temporal-fictici");
    await tab("profile");await save(page);
    const file=join(base,"rellotge.micaweb");
    assert.equal((await stat(file)).mode&0o077,0);
    const disk=await readFile(file,"ascii");
    assert(!disk.includes("Papallona")&&!disk.includes("lab-0123456"));
    const next=page.waitForEvent("download");await page.click("#export");
    const downloaded=await next;
    assert(downloaded.suggestedFilename().endsWith(".micaweb"));
    const copy=await readFile(await downloaded.path(),"ascii");
    assert.notEqual(copy,disk);
    const data=decode(copy);
    assert.equal(data.preferences.name,"Papallona");assert.equal(data.radio.password,"lab-0123456");
    assert(!JSON.stringify(data).includes("token-temporal-fictici"));
    await page.click("#lock");await page.locator("#welcomeBack").waitFor();await ready();
    assert.notEqual(await page.inputValue("#name"),"Papallona");
    await page.click("#welcomeBack");await page.fill("#phrase",phrase+"x");await page.click("#persist");
    await find(page,"profileReport",/incorrecta/);
    await page.fill("#phrase",phrase);await page.click("#persist");await find(page,"profileLink",/El meu perfil/);
    assert.equal(await page.inputValue("#name"),"Papallona");assert.equal(await page.inputValue("#gwKey"),"");
    assert.equal(await page.inputValue("#wifiKey"),"lab-0123456");
    await tab("voice");await page.fill("#conversation","agent:main:poma");await tab("settings");
    await page.fill("#name","Maduixa");await page.click("#apply");
    await find(page,"saveState",/Perfil xifrat/);
    await tab("profile");
    const prior=await readFile(file,"ascii");
    assert.equal(decode(prior).voice.session,"agent:main:poma");
    const attempt=async data=>{
      await page.setInputFiles("#archive",{name:"Mica.micaweb",mimeType:"application/octet-stream",buffer:Buffer.from(data)});
      await find(page,"profileTitle",/Importa/);
      await page.fill("#phrase",phrase);await page.click("#persist");
    };
    await attempt(copy.slice(0,100)+(copy[100]==="A"?"B":"A")+copy.slice(101));
    await find(page,"profileReport",/alterada/);await page.click("#cancelLoad");
    page.once("dialog",d=>d.dismiss());await attempt(copy);await find(page,"profileReport",/conservat/);
    assert.equal(await readFile(file,"ascii"),prior);
    page.once("dialog",d=>d.accept());await page.fill("#phrase",phrase);await page.click("#persist");
    await page.locator('section[data-page="start"]').waitFor();assert.equal(await page.inputValue("#name"),"Papallona");
    await tab("profile");await page.click('section[data-page="profile"] details summary');
    page.once("dialog",d=>d.accept());await page.click("#removeProfile");await find(page,"profileReport",/esborrat/);
    await assert.rejects(stat(file),{code:"ENOENT"});
  });
});
test("A damaged file stays private and can be recovered after validating and confirming a backup",async()=>{
  await laboratory(async({page,tab,base,ready})=>{
    await tab("settings");await page.fill("#name","Fosca");await page.click("#apply");
    await tab("profile");await save(page);
    const file=join(base,"rellotge.micaweb"),archive=await readFile(file);
    await writeFile(file,"MWEB1.truncated");
    await page.reload();await ready();await page.click("#welcomeBack");
    await find(page,"profileTitle",/Recupera/);
    assert(!await page.isVisible("#persist"));
    await page.setInputFiles("#archive",{name:"Mica.micaweb",mimeType:"application/octet-stream",buffer:archive});
    await find(page,"profileTitle",/Importa/);
    await page.fill("#phrase",phrase+"x");await page.click("#persist");await find(page,"profileReport",/incorrecta/);
    assert.equal(await readFile(file,"ascii"),"MWEB1.truncated");
    page.once("dialog",d=>d.accept());await page.fill("#phrase",phrase);await page.click("#persist");
    await find(page,"profileLink",/El meu perfil/);
    assert.equal(await page.inputValue("#name"),"Fosca");
    assert.equal(decode(await readFile(file,"ascii")).preferences.name,"Fosca");
    const backups=(await readdir(base)).filter(n=>/^rellotge-malmes-[a-f0-9]{64}\.bak$/.test(n));
    assert.equal(backups.length,1);assert.equal(await readFile(join(base,backups[0]),"ascii"),"MWEB1.truncated");
  });
});
test("Concurrent tabs preserve a newer encrypted profile and allow a separate export",async()=>{
  await laboratory(async({page,tab,url,browser,base})=>{
    await tab("profile");await save(page);
    const other=await browser.newPage();
    await other.goto(url.href);await unlock(other);
    await tab("settings");await page.fill("#name","Avellana");await page.click("#apply");
    await find(page,"saveState",/Perfil xifrat/);
    await other.click('nav [data-tab="settings"]');await other.fill("#name","Nina");await other.click("#apply");
    await find(other,"saveState",/Revisa la còpia/);
    assert.equal(decode(await readFile(join(base,"rellotge.micaweb"),"ascii")).preferences.name,"Avellana");
    await other.click("#profileLink");const download=other.waitForEvent("download");
    await other.click("#export");
    assert.equal(decode(await readFile(await (await download).path(),"ascii")).preferences.name,"Nina");
    await other.close();
  });
});
test("The watch, workshop and local editors fit a phone and a laptop without horizontal scrolling",async()=>{
  await laboratory(async({page,tab})=>{
    for(const width of [320,390,880,881,1040,1240,1600]){
      await page.setViewportSize({width,height:790});
      for(const id of ["start","ble","transfer","voice","settings","home","profile","studio"]){
        await tab(id);
        const metrics=await page.evaluate(()=>{
          const screen=document.querySelector("#screen").getBoundingClientRect();
          return [document.documentElement.scrollWidth,Math.abs(screen.width-screen.height),document.querySelectorAll("header").length];
        });
        assert(metrics[0]<=width+1&&metrics[1]<1&&metrics[2]===1,id+" @ "+width+" "+metrics);
      }
      await page.waitForTimeout(120);
    }
  });
});
// BluetoothEmulation is available on desktop Chrome for macOS. Other
// builders can opt in when they have an equivalent test backend.
if(process.platform==="darwin"||process.env.MICA_WEB_BLUETOOTH_TEST==="1"){
  for(const first of [true,false]){
    test("Bluetooth rejects a different running image "+(first?"on connect":"after connect"),async()=>{
      const digest=createHash("sha256").update(await readFile(new URL("../../build/firmware/HaloWatch.ino.bin",import.meta.url))).digest("hex");
      let gatt,version,checks=0,writes=0,unexpected=0;
      await laboratory(async({page,tab})=>{
        await tab("ble");version=await page.textContent("#version");
        await page.click("#connectBLE");
        if(!first){
          await find(page,"bleReport",/Connexió establerta/);
          await page.click("#refreshBLE");
        }
        await find(page,"bleReport",/El firmware no coincideix/);
        assert(await page.isVisible("#connectBLE"));assert(!await page.isVisible("#bleStudio"));
        assert.equal(unexpected,0);assert.equal(checks,first?1:2);assert.equal(writes,2*checks);
      },{before:async page=>{
        gatt=await central(page,async(op,bytes)=>{
          if(op!=="write")return 0;
          writes++;
          const command=bytes.toString();
          if(command==="H?")await gatt.notify(Buffer.from("H1002:Mica"));
          else if(/^@I[a-f0-9]{8}$/.test(command)){
            const id="@"+command.slice(2);
            const hash=++checks===1&&!first?digest:"0".repeat(64);
            await gatt.notify(Buffer.from(id+"I|1|"+version+"|1|0|1|67|"+hash));
            await gatt.notify(Buffer.from(id+"="));
          }else unexpected++;
          return 0;
        });
      }});
    });
  }
}
