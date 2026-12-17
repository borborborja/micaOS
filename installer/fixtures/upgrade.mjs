// Optional upgrade test using actual signed helper builds in disposable homes.
// Usage: node installer/fixtures/upgrade.mjs path/to/rc8-helper path/to/rc9-helper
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
await laboratory(async({page,tab,base})=>{
  source=await page.textContent("#version");
  assert.match(source,/rc[678]/);
  await tab("settings");
  await page.fill("#name","Bruna");
  await page.selectOption("#face",{index:2});
  await page.locator("details:has(#shortcut) summary").first().click();
  await page.selectOption("#shortcut",{index:3});
  if(!source.includes("rc6"))await page.selectOption("#triple","5");
  await page.click("#apply");
  await page.locator("#settingsInfo").filter({hasText:"aplicats"}).waitFor();
  await tab("profile");
  await page.fill("#phrase",phrase);await page.fill("#repeat",phrase);
  await page.click("#persist");await page.locator("#profileReport").filter({hasText:"desat al Mac"}).waitFor();
  profile=await readFile(file(base));
  assert(profile.length>100&&!profile.includes("Bruna"));
});

process.env.MICA_PANEL_BINARY=resolve(current);
await laboratory(async({page,tab,base,tap,ready})=>{
  assert.match(await page.textContent("#version"),/rc9/);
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
  await tab("profile");await page.click("#lock");await page.locator("#welcomeBack").waitFor();await ready();
  await unlock();
  assert.equal(await page.inputValue("#hold"),"4");
  assert.equal(await page.locator("#swipes").evaluate(e=>e.selectedIndex),1);
  assert.equal(await page.locator("#face").evaluate(e=>e.selectedOptions[0].textContent),"Marea");
  console.log("MWEB1 · "+source+" ciphertext preserved on read, new face, swipe and BOOT settings survive reopening in RC9");
},{model:base=>writeFile(file(base),profile,{mode:0o600})});
