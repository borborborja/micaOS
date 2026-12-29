import {strict as assert} from "node:assert";

// Exercise the installed state in the catalogue, then manage it in Apps.
export async function installApp({page,tab},id,approve){
  await tab("catalogue");
  const box=page.locator("#studio");
  await box.locator("#shop-app").click();
  await box.locator('.shopCard[data-item="'+id+'"]').click();
  const install=box.locator("#shopInstall");
  await install.click();
  if(approve)await approve();
  await install.filter({hasText:"Instal·lada"}).waitFor();
  assert(await install.isDisabled());
  await box.locator("[data-remove]").waitFor();
  await box.locator("#store:not([inert])").waitFor();
}

// One synthetic profile for both Web Serial and Web Bluetooth.
export async function provision({page,tap,tab,staged}){
  const approve=async()=>{
    await page.locator('#screen[data-page="-2"]').waitFor();await page.waitForTimeout(740);
    await tap(315,338);await page.locator('#screen[data-page="-2"]').waitFor({state:"hidden"});
  };
  const box=page.locator("#studio");
  const click=async selector=>box.locator(selector).first().click();
  const status=async re=>box.locator("#status").filter({hasText:re}).waitFor();
  await installApp({page,tab},"aigua",approve);
  await tab("apps");
  await click("#menuTab");await box.locator("#switches input").nth(1).uncheck();await click("#applyMenu");await status(/Menú desat/);
  await tab("studio");await box.locator("#petName").fill("Lluna");
  await click("#adopt");await approve();await status(/ja viu al rellotge/);
  await click("#designsTab");
  for(const name of ["marea","meridia","pot"]){
    await click('[data-design="'+name+'"]');
    await click("#designInstall");await approve();
    await status(name==="pot"?/App instal·lada/:/Esfera instal·lada/);
  }
  for(const id of ["pomodoro","tasques"])await installApp({page,tab},id,approve);
  await tab("apps");
  await click('[aria-label="Gestiona · Tasques"]');
  await box.locator("#taskTitle").fill("Pa i cafè");
  await box.locator("#taskPriority").selectOption("1");await click("#taskAdd");
  await box.locator("#taskTitle").fill("Regar");await click("#taskAdd");
  await click('[aria-label="Completa · Regar"]');await click("#taskSave");await status(/desada i verificada/);
  await click("#taskExit");await box.locator("#taskEditor").waitFor({state:"hidden"});
  await box.locator("#apps:not([inert])").waitFor();
  await tab("home");await page.fill("#haUrl","https://example.invalid");
  await page.fill("#haKey","micaOStest.localOnly.AAAAAAAAAAAAAAAAAAAAA");
  await page.click("#addEntity");
  await page.fill('[data-field=id]',"camera.entrada");await page.fill('[data-field=name]',"Entrada");
  await page.click("#saveHouse");await approve();
  await page.locator("#homeReport").filter({hasText:/Casa desada/}).waitFor();
  await tab("voice");await page.click('[data-reply="1"]');
  await tab("settings");await page.fill("#name","Mica lluna");
  await page.selectOption("#face",{index:5});
  await page.locator("details:has(#swipes) summary").first().click();
  await page.selectOption("#swipes",{index:2});
  await page.click("#buttonOptions summary");
  await page.selectOption("#shortcut","app.pot");await page.selectOption("#triple","11");await page.selectOption("#hold","4");
  await page.check("#daily");await page.fill("#alarm","07:07");
  await page.click("#wifiOptions summary");await page.fill("#ssid","LabWifi");await page.fill("#wifiKey","ExampleOnly");
  await page.click("#keepWifi");await page.fill("#ssid","Taller");await page.fill("#wifiKey","Taller-sample");await page.click("#keepWifi");
  await page.fill("#ssid","Do not keep");await page.fill("#wifiKey","Forgotten");
  await page.click("#apply");await page.locator("#settingsInfo").filter({hasText:/aplicats/}).waitFor();
  // Hide Marea, move Meridià and add a passive widget using the watch.
  // Meridià lives in local slot 11, and must land at slot 10 on the board.
  await tab("start");await page.click("#editHome");
  const order=async(mode,pages,code)=>page.locator('#screen[data-editor="'+mode+'"][data-pages="'+pages+'"][data-current="'+code+'"]').waitFor();
  await order(1,"0H12345","5");await page.waitForTimeout(740);
  await tap(83,158);await tap(318,274);await order(1,"0H1235","5");
  await tap(148,274);await tap(148,292);await tap(311,370);await order(1,"0H1253","5");
  await tap(233,340);await tap(311,364);await tap(83,158);await order(1,"0H125D3","5");
  await tap(299,404);await order(0,"0H125D3","5");
  // Provision from an encrypted profile after the original page has gone
  // away, as when a user receives the physical watch several days later.
  await tab("profile");const phrase="Mica lab fixture 07";
  await page.fill("#phrase",phrase);await page.fill("#repeat",phrase);
  if(staged){
    const download=page.waitForEvent("download");
    await page.click("#export");const file=await (await download).path();
    await page.reload();await page.locator("body.direct").waitFor();
    assert.equal(await page.inputValue("#wifiKey"),"");
    await tab("profile");await page.setInputFiles("#archive",file);
    await page.locator("#persist").filter({hasText:/Revisa la còpia/}).waitFor();
    await page.fill("#phrase",phrase);page.once("dialog",d=>d.accept());await page.click("#persist");
    await page.locator('[data-page="start"]').waitFor();
    await tab("voice");
    await page.setInputFiles("#watchBridge",{name:"mica-private.json",mimeType:"application/json",buffer:Buffer.from(JSON.stringify(staged))});
    await page.locator("#watchBridgeStatus").filter({hasText:/preparat/}).waitFor();
  }else{
  await page.click("#persist");
  await page.locator("#profileReport").filter({hasText:/desat al Mac/}).waitFor();
  await page.click("#lock");await page.locator("#welcomeBack").waitFor();
  assert.notEqual(await page.inputValue("#name"),"Mica lluna");
  assert.equal(await page.inputValue("#wifiKey"),"");
  await page.click("#welcomeBack");await page.fill("#phrase",phrase);await page.click("#persist");
  try{await page.locator("#profileLink").filter({hasText:/El meu perfil/}).waitFor()}
  catch(e){console.error("Reload",await page.textContent("#profileReport"));throw e}
  }
  assert.equal(await page.inputValue("#name"),"Mica lluna");
  assert.equal(await page.inputValue("#ssid"),"LabWifi");
  assert.equal(await page.locator("#swipes").evaluate(e=>e.selectedIndex),2);
  assert.equal(await page.inputValue("#shortcut"),"app.pot");assert.equal(await page.inputValue("#hold"),"4");
  assert.equal(await page.locator("#face").evaluate(e=>e.selectedIndex),5);
  await order(0,"0H125D3","5");
  assert.equal(await page.inputValue("#haKey"),"");
  assert.equal(await page.inputValue("#gwKey"),"");
}
export async function labRoutes(page,digest,link,claim){
  await page.route("**/mica",async route=>{
    const response=await route.fetch();
    const raw=await response.text();
    // This separate binary has instrumentation and emulated peripherals.
    assert(/const BOARD_HASH="[a-f0-9]{64}"/.test(raw));
    await route.fulfill({response,body:raw.replace(/const BOARD_HASH="[a-f0-9]{64}"/,'const BOARD_HASH="'+digest+'"')});
  });
  await page.route("**/state",async route=>{
    const response=await route.fetch(),data=await response.json();
    data.running=true;data.generation="lab-device";
    data.saved={engine:"talk",brain:"agent-consult",host:link.host,port:String(link.port),session:"agent:main:lab",url:"ws://127.0.0.1:18789"};
    await route.fulfill({response,json:data});
  });
  await page.route("**/link",async route=>{
    assert.equal(route.request().headers()["x-mica-profile"],"lab-device");
    claim();await route.fulfill({json:link});
  });
}
// The same controls must work over the real W1 transport without the keys
// being returned by the device at any point in the exchange.
export async function wireless({page,box,screen,kind}){
  const button=n=>box.getByRole("button",{name:n,exact:true}).click();
  const names=()=>box.locator(".wnName b").allTextContents();
  const verify=async()=>{
    await box.locator(".wnNotice").filter({hasText:/desats i verificats/}).waitFor({timeout:26000});
    assert.equal(await box.locator('input[type="password"]').inputValue(),"");
    assert(!/ExampleOnly|Forgotten|Taller-sample|phone-sample/.test(await box.innerText()));
  };
  await button("Llegeix les xarxes");
  await box.locator(".wnName").first().waitFor({timeout:26000});
  assert.deepEqual(await names(),["LabWifi","Taller","Do not keep"]);
  await button("Edita LabWifi");assert.equal(await box.locator('input[type="password"]').inputValue(),"");
  await button("Cancel·la");
  await button("Oblida Do not keep");await button("Oblida");
  await button("+ Afegeix una xarxa");
  await box.locator("[placeholder]").fill("Mòbil");
  await box.locator('input[type="password"]').fill("phone-sample");
  await button("A la llista");
  await button("Puja Mòbil");await button("Puja Mòbil");
  await box.locator(".wn .wnCheck input").first().uncheck();
  await button("Desa a la Mica");await verify();
  assert.deepEqual(await names(),["Mòbil","LabWifi","Taller"]);
  assert(!await box.locator(".wn .wnCheck input").first().isChecked());
  await button("Puja LabWifi");
  await box.locator(".wn .wnCheck input").first().check();
  await button("Desa a la Mica");await verify();
  await button("Torna a llegir");
  await box.locator(".wnNotice").filter({hasText:/^$/}).waitFor({state:"attached"});
  assert.deepEqual(await names(),["LabWifi","Mòbil","Taller"]);
  assert(await box.locator(".wn .wnCheck input").first().isChecked());
  await screen("wireless-"+kind);
  console.log(kind,"· three Wi-Fi SSIDs, private keys, signed-in list editing, pause and readback OK");
}
// Provision only future notes, so the isolated guest never contacts an
// upstream server. Exercise the real NVS write and cold boot verification.
export async function archive({page,box,screen,kind}){
  const read=box.locator("#read");
  if(kind==="usb")await read.click();
  await box.locator("#editPanel").waitFor({timeout:26000});
  assert.equal(await box.locator("#headline").textContent(),"Còpies desactivades");
  assert(await box.locator("#android").isDisabled());
  await box.locator("#dav").check();
  await box.locator("#power").check();
  await box.locator("#folder").fill("http://invalid.example/records/");
  await box.locator("#login").fill("test-copy");
  await box.locator("#password").fill("copy-local-123");
  await box.locator("#save").click();
  await box.locator("#notice").filter({hasText:/carpeta HTTPS/}).waitFor();
  await box.locator("#folder").fill("https://backup.example.invalid/Mica Àudio/");
  await box.locator("#erase").check();
  assert(await box.locator("#caution").isVisible());
  assert(!await box.locator("#include").isChecked());
  await box.locator("#save").click();
  await box.locator("#notice").filter({hasText:/verificada/}).waitFor({timeout:26000});
  assert.equal(await box.locator("#password").inputValue(),"");
  assert.equal(await box.locator("#login").inputValue(),"");
  assert.equal(await box.locator("#folder").inputValue(),"");
  assert.match(await box.locator("#counts").textContent(),/WebDAV · 0 pendents/);
  assert(await box.locator("#editRow").isVisible());
  await box.locator("#erase").uncheck();await box.locator("#save").click();
  await box.locator("#notice").filter({hasText:/verificada/}).waitFor({timeout:26000});
  await read.click();await box.locator("#notice").waitFor({state:"hidden"});
  assert(await box.locator("#power").isChecked());
  assert(!await box.locator("#erase").isChecked());
  assert(!/test-copy|copy-local-123/.test(await box.innerText()));
  await screen("backup-"+kind);
  console.log(kind,"· WebDAV approval, reject HTTP, write-only credentials, reuse, reclaim and power policy OK");
}
