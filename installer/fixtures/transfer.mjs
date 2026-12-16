import {strict as assert} from "node:assert";

// One synthetic profile for both Web Serial and Web Bluetooth.
export async function provision({page,tap,tab}){
  const approve=async()=>{
    await page.locator('#screen[data-page="-2"]').waitFor();await page.waitForTimeout(740);
    await tap(315,338);await page.locator('#screen[data-page="-2"]').waitFor({state:"hidden"});
  };
  await tab("studio");
  const box=page.locator("#studio");
  const click=async selector=>box.locator(selector).first().click();
  const status=async re=>box.locator("#status").filter({hasText:re}).waitFor();
  await click("#catalog .row button");await approve();await status(/App instal·lada/);
  await click("#menuTab");await box.locator("#switches input").nth(1).uncheck();await click("#applyMenu");await status(/Menú desat/);
  await click("#petsTab");await box.locator("#petName").fill("Lluna");
  await click("#adopt");await approve();await status(/ja viu al rellotge/);
  await tab("home");await page.fill("#haUrl","https://example.invalid");
  await page.fill("#haKey","micaOStest.localOnly.AAAAAAAAAAAAAAAAAAAAA");
  await page.click("#addEntity");
  await page.fill('[data-field=id]',"camera.entrada");await page.fill('[data-field=name]',"Entrada");
  await page.click("#saveHouse");await approve();
  await page.locator("#homeReport").filter({hasText:/Casa desada/}).waitFor();
  await tab("voice");await page.click('[data-reply="1"]');
  await tab("settings");await page.fill("#name","Mica lluna");
  await page.selectOption("#face",{index:3});await page.check("#daily");await page.fill("#alarm","07:07");
  await page.click("#wifiOptions summary");await page.fill("#ssid","LabWifi");await page.fill("#wifiKey","ExampleOnly");
  await page.click("#apply");await page.locator("#settingsInfo").filter({hasText:/aplicats/}).waitFor();
  // Provision from an encrypted profile after the original page has gone
  // away, as when a user receives the physical watch several days later.
  await tab("profile");const phrase="Mica lab fixture 07";
  await page.fill("#phrase",phrase);await page.fill("#repeat",phrase);await page.click("#persist");
  await page.locator("#profileReport").filter({hasText:/desat al Mac/}).waitFor();
  await page.click("#lock");await page.locator("#welcomeBack").waitFor();
  assert.notEqual(await page.inputValue("#name"),"Mica lluna");
  assert.equal(await page.inputValue("#wifiKey"),"");
  await page.click("#welcomeBack");await page.fill("#phrase",phrase);await page.click("#persist");
  try{await page.locator("#profileLink").filter({hasText:/El meu perfil/}).waitFor()}
  catch(e){console.error("Reload",await page.textContent("#profileReport"));throw e}
  assert.equal(await page.inputValue("#name"),"Mica lluna");
  assert.equal(await page.inputValue("#ssid"),"LabWifi");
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
