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
  test("Bluetooth distinguishes a selected device without a service from a cancelled chooser",async()=>{
    let gatt;
    await laboratory(async({page,tab})=>{
      await tab("ble");await page.click("#connectBLE");
      await find(page,"bleReport",/Falta el servei Bluetooth/);
      assert(gatt.history.includes("selected") && !gatt.history.includes("write"));
      assert(await page.isVisible("#connectBLE"));assert(!await page.isVisible("#bleArrange"));
    },{before:async page=>{gatt=await central(page,async()=>0,{install:false})}});
  });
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
test("One watch · encrypted trial design merges by ID, preserves the Mac profile and removes camera credentials",async()=>{
  await laboratory(async({browser,page:p,tab,base,errors,tap,screen})=>{
    const offline=await browser.newPage({offline:true,viewport:{width:360,height:800}});
    offline.setDefaultTimeout(7500);
    offline.on("pageerror",err=>errors.push(err.message));
    offline.on("request",r=>{if(!/^(?:file|blob|data):/.test(r.url()))errors.push(r.url().slice(0,40))});
    const nav=async k=>offline.click('nav [data-tab="'+k+'"]');
    const only=async(p,id)=>{
      await p.locator("#bezel #"+id).waitFor();
      assert.equal(await p.locator("#bezel canvas:visible").count(),1);
      assert.equal(await p.locator("section#stage").count(),1);
      assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
    };
    await offline.goto(new URL("../../build/Prova-micaOS.html",import.meta.url).href);
    await offline.waitForSelector("#screen[data-state]");await only(offline,"screen");
    await nav("home");await offline.click("#sampleCamera");
    await offline.waitForSelector('#screen[data-app="0"][data-value="Entrada"]');
    await offline.click("#sampleHouse");
    await offline.locator("#tryStudio #homeEditor").waitFor();
    await nav("settings");await offline.fill("#name","Petita");
    await offline.selectOption("#swipes",{index:2});
    await offline.click("#demoBoot summary");await offline.selectOption("#demo-triple","app.llanterna");
    await nav("start");await offline.click("#tryDesigns");
    const install=async(p,host,design,click)=>{
      await p.locator(host+" [data-design="+design+"]").click();
      await only(p,"designPreview");
      await p.click("#liveWatch");await only(p,"screen");await p.click("#tryDrawing");await only(p,"designPreview");
      await p.locator(host+" #designInstall").click();
      await p.locator(host+" #status").filter({hasText:/Confirma el canvi/}).waitFor();
      await only(p,"screen");await p.waitForTimeout(740);
      await click();
      await p.locator(host+" #designInstall").filter({hasText:"Esfera activa"}).waitFor();
    };
    await install(offline,"#tryStudio","marea",async()=>{
      const b=await offline.locator("#screen").boundingBox();
      await offline.mouse.click(b.x+b.width*315/466,b.y+b.height*338/466,{delay:75});
    });
    await nav("start");await offline.click("#editHome");
    await offline.locator('#screen[data-editor="1"][data-current="4"]').waitFor();await offline.waitForTimeout(740);
    const press=async(x,y)=>{
      const b=await offline.locator("#screen").boundingBox();
      await offline.mouse.click(b.x+b.width*x/466,b.y+b.height*y/466,{delay:75});
      await offline.waitForTimeout(145);
    };
    await press(233,340);await press(311,364);await press(83,158);await press(299,404);
    await offline.locator('#screen[data-editor="0"][data-current="4"]').waitFor();
    assert.match(await offline.getAttribute("#screen","data-pages"),/^0H?1234D$/);
    await offline.click("#profileLink");await only(offline,"screen");
    const submit=async a=>{
      await offline.fill("#phrase",a);await offline.fill("#repeat",a);await offline.click("#export");
    };
    await submit("curta");await find(offline,"profileReport",/10 caràcters/);
    const file=offline.waitForEvent("download");await submit(phrase);
    const bytes=await readFile(await (await file).path());
    const trial=decode(bytes.toString("ascii"));
    assert.deepEqual(Object.keys(trial).sort(),["design","files","kind","version"]);
    assert.equal(trial.kind,"design");
    assert.equal(trial.design.name,"Petita");assert.equal(trial.design.swipes,2);
    assert.equal(trial.design.tripleApp,"llanterna");assert.equal(trial.design.face,4);
    assert.match(trial.design.pages,/^0H?1234D$/);
    assert.equal(trial.design.lat,undefined);
    assert.match(Buffer.from(trial.files[0],"base64").toString(),/^MICA1\|casa\|/);
    assert(trial.files.every(f=>!Buffer.from(f,"base64").includes("mica.invalid")));
    assert.equal(await offline.inputValue("#phrase"),"");
    await nav("settings");await offline.fill("#name","Mantén");await offline.selectOption("#swipes",{index:0});
    await offline.click("#profileLink");
    const openFile=async buffer=>{
      await offline.setInputFiles("#archive",{name:"Disseny.micaweb",mimeType:"application/octet-stream",buffer});
      await offline.locator("#restore").waitFor();
    };
    await openFile(bytes);await offline.fill("#phrase","Contrasenya incorrecta");
    await offline.click("#restore");await find(offline,"profileReport",/incorrecta/);
    const review=async ok=>{
      let dialog="";
      offline.once("dialog",d=>{dialog=d.message();return ok?d.accept():d.dismiss()});
      await offline.fill("#phrase",phrase);await offline.click("#restore");
      await offline.locator("#restore:enabled").waitFor({state:"attached"});
      assert.match(dialog,/Petita/,await offline.textContent("#profileReport"));
      assert.match(dialog,/Marea/);assert.match(dialog,/Casa/);
      assert.equal(await offline.inputValue("#phrase"),"");
    };
    await review(false);assert.equal(await offline.inputValue("#name"),"Mantén");
    await review(true);await only(offline,"screen");
    await nav("settings");
    assert.equal(await offline.inputValue("#name"),"Petita");
    assert.equal(await offline.inputValue("#demo-triple"),"app.llanterna");
    assert.equal(await offline.locator("#swipes").evaluate(e=>e.selectedIndex),2);
    assert.equal(await offline.locator("#dial").evaluate(e=>e.selectedOptions[0].textContent),"Marea");
    await nav("start");await offline.click("#tryDesigns");await only(offline,"designPreview");
    await offline.locator("#tryStudio #designInstall").filter({hasText:"Esfera activa"}).waitFor();
    await offline.click("#profileLink");await only(offline,"screen");

    await tab("start");await p.click("#tryDesigns");
    await install(p,"#studio","meridia",()=>tap(315,338));
    await tab("settings");await only(p,"screen");
    await p.fill("#name","Original");await p.click("#wifiOptions summary");
    await p.fill("#ssid","xarxa-prova");await p.fill("#wifiKey","lab-0123456");await p.click("#apply");
    await find(p,"settingsInfo",/aplicats/);
    await tab("voice");await p.fill("#conversation","agent:main:propia");
    await tab("profile");await save(p);
    const disk=join(base,"rellotge.micaweb");
    const prior=await readFile(disk,"ascii");
    await openFile(Buffer.from(prior));await offline.fill("#phrase",phrase);await offline.click("#restore");
    await find(offline,"profileReport",/perfil complet/);
    assert.equal(await offline.inputValue("#name"),"Petita");
    assert.ok(!(await offline.textContent("body")).includes("lab-0123456"));
    await offline.close();
    await p.setInputFiles("#archive",{name:"Disseny.micaweb",mimeType:"application/octet-stream",buffer:bytes});
    await find(p,"profileTitle",/Importa/);
    const attempt=async accept=>{
      let dialog="";
      p.once("dialog",d=>{dialog=d.message();return accept?d.accept():d.dismiss()});
      await p.fill("#phrase",phrase);await p.click("#persist");await p.waitForSelector("#persist:enabled",{state:"attached"});
      assert.match(dialog,/disseny de la prova/,await p.textContent("#profileReport"));
      assert.match(dialog,/Casa/);assert.match(dialog,/Marea/);
    };
    await attempt(false);assert.equal(await readFile(disk,"ascii"),prior);
    await attempt(true);
    await p.locator('section[data-page="start"]').waitFor();await find(p,"saveState",/Perfil xifrat/);
    const updated=decode(await readFile(disk,"ascii"));
    assert.equal(updated.preferences.name,"Petita");assert.equal(updated.preferences.face,5);
    assert.equal(updated.preferences.pages,"01235D");
    assert.equal(updated.preferences.tripleApp,"llanterna");assert.equal(updated.preferences.swipes,2);
    assert.equal(updated.radio.password,"lab-0123456");assert.equal(updated.voice.session,"agent:main:propia");
    assert.equal(updated.files[10],decode(prior).files[10]);assert(updated.files[11]);
    assert.match(Buffer.from(updated.files[0],"base64").subarray(24).toString(),/^MICA1\|casa\|/);
    await tab("settings");await screen("disseny-importat");
    assert.equal(await p.inputValue("#name"),"Petita");assert.equal(await p.inputValue("#triple"),"app.llanterna");
    await tab("profile");await p.click("#lock");await unlock(p);
    assert.equal(await p.inputValue("#name"),"Petita");
  });
});
test("Agenda · protect unsaved appointments and a draft on exit, watch lock, profile lock and cancellation",async()=>{
  await laboratory(async({page:p,tab,base})=>{
    const protectedExit=()=>p.evaluate(()=>!window.dispatchEvent(new Event("beforeunload",{cancelable:true})));
    const power=async locked=>{
      await p.locator("#pwr").hover();await p.mouse.down();await p.waitForTimeout(1000);await p.mouse.up();
      await p.waitForFunction(value=>!!(document.querySelector("#screen").dataset.state&4096)===value,locked);
      await p.waitForTimeout(360);
    };
    await tab("profile");await save(p);assert.equal(await protectedExit(),false);
    await tab("start");await p.click("#manageAgenda");
    await p.fill("#eventTitle","Sessió privada");await p.click("#dayAdd");
    await p.locator("#dayList>div").waitFor();assert.equal(await protectedExit(),true);
    await Promise.all([p.waitForEvent("download"),p.getByRole("button",{name:/^Baixa .ics/}).click()]);
    assert.equal(await protectedExit(),false);
    await p.fill("#eventTitle","Continuar escrivint");
    await p.fill("#eventPlace","Sala sense xarxa");await p.selectOption("#eventDuration","90");
    const start=await p.inputValue("#eventStart");
    assert.equal(await protectedExit(),true);
    await power(true);
    assert.equal(await p.inputValue("#eventTitle"),"");
    assert.equal(await p.textContent("#dayList"),"");
    assert.equal(await protectedExit(),true);
    await power(false);
    await p.click("#manageAgenda");
    assert.equal(await p.inputValue("#eventTitle"),"Continuar escrivint");
    assert.equal(await p.inputValue("#eventPlace"),"Sala sense xarxa");
    assert.equal(await p.inputValue("#eventDuration"),"90");assert.equal(await p.inputValue("#eventStart"),start);
    await tab("profile");
    const alerts=[];
    p.on("dialog",d=>{
      alerts.push([d.type(),d.message()]);
      return alerts.length===1?d.dismiss():d.accept();
    });
    await p.click("#lock");await p.waitForSelector("#lock:enabled");
    assert.match(alerts[0][1],/cites.*esborranys/);
    await tab("start");await p.click("#manageAgenda");
    assert.equal(await p.inputValue("#eventTitle"),"Continuar escrivint");
    assert.match(await p.textContent("#dayList"),/Sessió privada/);
    await tab("profile");await p.click("#lock");await p.locator("#welcomeBack").waitFor();
    assert.deepEqual(alerts.map(a=>a[0]),["confirm","confirm"]);
    assert.equal(await protectedExit(),false);
    await unlock(p);await p.click("#manageAgenda");
    assert.equal(await p.inputValue("#eventTitle"),"");assert.equal(await p.textContent("#dayList"),"");
    const data=decode(await readFile(join(base,"rellotge.micaweb"),"ascii"));
    assert.doesNotMatch(JSON.stringify(data),/Continuar escrivint|Sala sense xarxa|Sessió privada/);
  });
});
test("Connecta separates physical links, Pocket and setup Wi-Fi at phone and desktop sizes",async()=>{
  await laboratory(async({page:p,tab,screen})=>{
    for(const width of [320,390,880,960,1390]){
      await p.setViewportSize({width,height:900});
      await tab("ble");
      assert.equal(await p.locator("#transports button:visible").count(),4);
      for(const area of ["ble","transfer","pocket","access"]){
        await p.click("#transports [data-tab="+area+"]");
        assert(await p.isVisible("[data-page="+area+"]"));
        assert.equal(await p.locator("#transports [aria-current]").getAttribute("data-tab"),area);
        assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
        assert(await p.locator("#transports button").evaluateAll(items=>items.every(b=>b.scrollWidth<=b.clientWidth+1)));
      }
    }
    await screen("connecta");
    await p.click("#prepareNetworks");
    assert(await p.isVisible("#ssid"));
    assert(await p.isHidden("#transports"));
    assert.equal(await p.inputValue("#wifiKey"),"");
  });
});
test("Wi-Fi profile: five distinct networks, edits, encryption, forgetting, reorder, undo, no markup or stale keys",async()=>{
  await laboratory(async({page:p,tab,base,ready,screen})=>{
    const names=()=>p.locator("#wifiList .wnName b").allTextContents();
    const add=async(ssid,key="")=>{
      await p.fill("#ssid",ssid);
      if(key)await p.fill("#wifiKey",key);
      else await p.check("#openNetwork");
      await p.click("#keepWifi");
    };
    const click=name=>p.locator("#wifiList").getByRole("button",{name,exact:true}).click();
    await tab("settings");await p.click("#wifiOptions summary");
    await add("Taller","massa");
    await find(p,"wifiNote",/entre 8 i 63/);
    await add("ç".repeat(17),"12345678");
    await find(p,"wifiNote",/32 bytes/);
    assert.deepEqual(await names(),[]);
    await add("Taller","Clau de mostra");
    await add("Mòbil","87654321");
    await add("Casa","12345678");
    await add("Lliure <b>Wi-Fi</b>");
    await add("Oculta","f".repeat(64));
    await add("Sisena","12345678");
    await find(p,"wifiNote",/cinc xarxes/);
    await add("Taller","Clau renovada");
    await click("Puja Mòbil");
    await click("Baixa Casa");
    assert.deepEqual(await names(),["Mòbil","Taller","Lliure <b>Wi-Fi</b>","Casa","Oculta"]);
    await click("Edita Taller");assert.equal(await p.inputValue("#wifiKey"),"Clau renovada");
    await click("Oblida Taller");await click("Cancel·la");assert.equal((await names()).length,5);
    await p.click("#apply");await find(p,"settingsInfo",/aplicats/);
    await screen("known-networks");
    await tab("profile");await save(p);
    const disk=await readFile(join(base,"rellotge.micaweb"),"ascii");
    assert(!disk.includes("Taller")&&!disk.includes("Clau renovada"));
    const profile=decode(disk);
    assert.equal(profile.radio.ssid,"Mòbil");
    assert.equal(profile.radio.known.length,4);
    assert.equal(profile.radio.known[0].password,"Clau renovada");
    assert.equal(profile.radio.known[1].password,"");
    await p.click("#lock");await p.locator("#welcomeBack").waitFor();await ready();
    assert.equal(await p.inputValue("#wifiKey"),"");assert.deepEqual(await names(),[]);
    await unlock(p);await tab("settings");
    if(!await p.isVisible("#ssid"))await p.click("#wifiOptions summary");
    assert.equal(await p.inputValue("#wifiKey"),"87654321");
    await click("Oblida Mòbil");await click("Oblida");
    assert.equal(await p.inputValue("#wifiKey"),"");
    await p.click("#discard");assert.equal((await names()).length,5);
    for(const ssid of await names()){await click("Oblida "+ssid);await click("Oblida")}
    await p.click("#apply");await find(p,"settingsInfo",/aplicats/);
    assert.deepEqual(await names(),[]);assert.equal(await p.inputValue("#wifiKey"),"");
  });
});
