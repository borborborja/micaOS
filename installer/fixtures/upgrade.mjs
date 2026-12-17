// Optional upgrade test using actual signed helper builds in disposable homes.
// Usage: node installer/fixtures/upgrade.mjs path/to/rc14-helper path/to/rc15-helper
import {strict as assert} from "node:assert";
import {join,resolve} from "node:path";
import {readFile,writeFile} from "node:fs/promises";
import {laboratory} from "./live.mjs";

const phrase="La prova de la Mica";
const file=base=>join(base,"rellotge.micaweb");
const [previous,current]=process.argv.slice(2);
assert(previous&&current,"Pass the previous and current helper paths");
let profile,source;
process.env.MICA_PANEL_BINARY=resolve(previous);
await laboratory(async({page,tab,base,tap})=>{
  source=await page.textContent("#version");
  assert.match(source,/rc(?:[6789]|1[01234])/);
  await tab("settings");
  await page.fill("#name","Bruna");
  await page.selectOption("#face",{index:2});
  await page.locator("details:has(#shortcut) summary").first().click();
  await page.selectOption("#shortcut",{index:3});
  if(!source.includes("rc6"))await page.selectOption("#triple","5");
  await page.click("#apply");
  await page.locator("#settingsInfo").filter({hasText:"aplicats"}).waitFor();
  if(/rc(?:9|1[01234])/.test(source)){
    await tab("start");await page.click("#editHome");
    await page.locator('#screen[data-editor="1"][data-current="2"]').waitFor();await page.waitForTimeout(740);
    await tap(233,340);await tap(311,364);await tap(299,404);
    await page.locator('#screen[data-editor="0"][data-pages="012D3"]').waitFor();
    await tap(233,47);
    await page.locator('#screen[data-current="2"]').waitFor();
  }
  await tab("profile");
  await page.fill("#phrase",phrase);await page.fill("#repeat",phrase);
  await page.click("#persist");await page.locator("#profileReport").filter({hasText:"desat al Mac"}).waitFor();
  profile=await readFile(file(base));
  assert(profile.length>100&&!profile.includes("Bruna"));
});

process.env.MICA_PANEL_BINARY=resolve(current);
await laboratory(async({page,tab,base,tap,ready})=>{
  assert.match(await page.textContent("#version"),/rc15/);
  const unlock=async()=>{
    await page.click("#welcomeBack");await page.fill("#phrase",phrase);await page.click("#persist");
    await page.locator("#profileLink").filter({hasText:"El meu perfil"}).waitFor();
    await tab("settings");
    assert.equal(await page.inputValue("#name"),"Bruna");
    assert.equal(await page.inputValue("#shortcut"),"3");
    assert.equal(await page.inputValue("#triple"),!source.includes("rc6")?"5":"11");
  };
  await unlock();
  assert.equal(await page.locator("#face").evaluate(e=>e.selectedIndex),2);
  assert.equal(await page.inputValue("#hold"),"13");
  assert.equal(await page.locator("#swipes").evaluate(e=>e.selectedIndex),0);
  assert.deepEqual(await readFile(file(base)),profile,"Reading the original should not overwrite it");
  const original=/rc(?:9|1[01234])/.test(source)?"012D3":"0123";
  assert.equal(await page.getAttribute("#screen","data-pages"),original);
  await tab("studio");
  const host=page.locator("#studio");
  await host.locator("#designsTab").click();await host.locator("[data-design=marea]").click();
  await host.locator("#designInstall").click();
  await page.locator("#view").filter({hasText:"Revisa el canvi"}).waitFor();
  await page.waitForTimeout(740);await tap(315,338);
  // In the workshop the Rellotge / Disseny control replaces the status
  // line. Check the actual install and then verify the visible watch label.
  await host.locator("#designInstall").filter({hasText:"Esfera activa"}).waitFor();
  await page.locator("#screen").waitFor();
  await tab("settings");
  await page.locator("#view").filter({hasText:"Marea"}).waitFor();
  await page.click("#buttonOptions summary");
  await page.selectOption("#hold","4");
  await page.locator("details:has(#swipes) summary").first().click();
  await page.selectOption("#swipes",{index:1});await page.click("#apply");
  await page.locator("#settingsInfo").filter({hasText:"aplicats"}).waitFor();
  await tab("start");await page.click("#arrangeHome");
  await host.locator("#arrangeEditor").waitFor();
  const deck=()=>host.locator(".deckRow").evaluateAll(rows=>rows.map(r=>r.dataset.code).join(""));
  assert.equal((await deck()).replace("4",""),original);
  await host.locator("#arrangeAdd").click();await host.locator('.deckChoice[data-code="B"]').click();
  await host.locator("#arrangeAdd").click();
  await host.locator('.deckRow[data-code="B"] .deckGrip').press("Home");
  const final=await deck();
  assert(final.startsWith("B") && final.includes("4"));
  await host.locator("#arrangeSync").click();
  await host.locator("#status").filter({hasText:"Inici sincronitzat i verificat"}).waitFor();
  await tab("profile");await page.click("#lock");await page.locator("#welcomeBack").waitFor();await ready();
  await unlock();
  assert.equal(await page.inputValue("#hold"),"4");
  assert.equal(await page.locator("#swipes").evaluate(e=>e.selectedIndex),1);
  assert.equal(await page.locator("#face").evaluate(e=>e.selectedOptions[0].textContent),"Marea");
  assert.equal(await page.getAttribute("#screen","data-pages"),final);
  console.log("MWEB1 · "+source+" ciphertext preserved on read, "+original+" → "+final+", new face, swipe and BOOT settings survive reopening in RC15");
},{model:base=>writeFile(file(base),profile,{mode:0o600})});
