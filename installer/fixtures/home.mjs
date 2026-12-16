import {strict as assert} from "node:assert";
import {laboratory} from "./live.mjs";
const input=[],busyFrame=500;
for await(const chunk of process.stdin)input.push(chunk);
const auth=JSON.parse(Buffer.concat(input));
await laboratory(async({page,tab,tap,screen,ready})=>{
  const calls=[];
  page.on("request",r=>{
    const route=new URL(r.url()).pathname;
    if(route==="/web/home"||route==="/web/camera"){
      const {op,entity,still}=r.postDataJSON();
      calls.push({op:op||"camera",entity,still});
    }
  });
  const result=async re=>page.locator("#homeReport").filter({hasText:re}).waitFor();
  const tile=async n=>page.locator('#screen[data-house="'+n+'"]').waitFor();
  const action=async n=>page.locator('#screen[data-step="'+n+'"]').waitFor();
  const picture=async n=>page.waitForFunction(count=>Number(document.querySelector("#screen").dataset.frames)>=count,n);
  const none=async()=>page.waitForFunction(()=>document.querySelector("#screen").dataset.frames==="0");
  const approve=async()=>{
    await page.locator('#screen[data-page="-2"]').waitFor();
    await page.waitForTimeout(720);await tap(315,338);
  };
  await tab("home");await page.fill("#haUrl",auth.url);
  await page.locator('#houseSetup summary').click();await page.fill("#haCA",auth.cert);
  await page.fill("#haKey",auth.token);
  const discovery=page.waitForResponse(r=>r.url().endsWith("/web/home"));
  await page.click("#discover");
  const info=await discovery,r=await info.text();
  assert(info.ok(),"discovery status "+info.status());
  assert(!r.includes(auth.token)&&!r.includes("private-attribute")&&!r.includes("access_token"));
  for(const name of ["input_boolean.llum_de_prova","sensor.temperatura","camera.entrada","camera.foto"])
    await page.locator("#matches button").filter({hasText:name}).click();
  assert.equal(await page.locator(".entity").count(),4);
  const control=page.locator(".entity").first().locator("input[type=checkbox]");
  assert.equal(await control.isChecked(),false);await control.check();
  await page.click("#saveHouse");await approve();
  await result(/Casa desada/);await tile(0);await page.waitForTimeout(busyFrame+520);
  assert.equal(calls.length,1);
  await tap(233,341);assert.equal(calls.length,1);await tap(233,313);
  await result(/Lectura actualitzada/);await action(0);
  assert.equal(calls.filter(x=>x.op==="read").length,2);
  assert.equal(calls.filter(x=>x.op==="camera").length,0);
  assert.equal(await page.inputValue("#haKey"),"");
  await tap(233,342);await page.waitForTimeout(470);await tap(145,338);
  assert.equal(calls.filter(x=>x.op==="change").length,0);
  for(let i=1;i<=2;i++){
    await tap(233,342);await page.waitForTimeout(590);
    const changed=page.waitForResponse(r=>r.url().endsWith("/web/home")&&r.request().postDataJSON().op==="change");
    await tap(320,337);
    const response=await changed;
    assert.equal(response.status(),200);
    assert.equal((await response.json()).power,i%2);
    await action(0);await result(/Canvi verificat/);
  }
  await tap(414,193);await tile(1);await page.waitForTimeout(130);await screen("sensor");
  await tap(414,193);await tile(2);
  await tap(233,341);assert.equal(calls.filter(x=>x.op==="camera").length,0);
  await tap(233,313);await picture(2);await result(/MJPEG/);
  const rgb=()=>page.evaluate(()=>Array.from(document.querySelector("#screen").getContext("2d").getImageData(233,205,1,1).data).slice(0,3));
  const color=await rgb();assert(Math.max(...color)>200&&Math.min(...color)<45);
  await screen("mjpeg");await tap(233,210);await picture(4);
  await tap(233,408);await none();
  await tap(414,193);await tile(3);
  await tap(233,341);await tap(233,313);await picture(1);
  await result(/Captures JPEG/);await picture(2);await screen("jpeg");
  await page.click("#end");await none();
  const count=calls.length;
  assert(calls.some(x=>x.entity==="camera.foto"&&x.still)&&calls.some(x=>x.entity==="camera.foto"&&x.still===false));
  await tab("profile");await page.fill("#phrase","Perfil de laboratori");await page.fill("#repeat","Perfil de laboratori");
  await page.click("#persist");await page.locator("#lock").waitFor();
  await page.click("#lock");await page.waitForLoadState();await ready();
  await page.click("#welcomeBack");await page.fill("#phrase","Perfil de laboratori");await page.click("#persist");
  await page.locator('nav [data-tab="start"][aria-current="page"]').waitFor();
  await tab("home");await page.locator("#openHouse").waitFor();
  assert.equal(calls.length,count,"unlock must not reconnect");
  await page.click("#openHouse");await tile(0);
  await page.waitForTimeout(680);await tap(233,341);await tap(233,313);await result(/Lectura actualitzada/);
  assert.equal(calls.length,count+2);
  assert.equal(calls.filter(x=>x.op==="change").length,2);
},{timeout:10500,before:async page=>{
  await page.addInitScript(stall=>{
    // Simulate a busy frame after approval. The transfer can finish before
    // the next scheduled redraw clears the overlay.
    const animate=window.requestAnimationFrame.bind(window);
    let after=0;
    window.addEventListener("pointerup",e=>{
      if(e.target.id==="screen"&&e.target.dataset.page==="-2")after=performance.now()+stall;
    },true);
    window.requestAnimationFrame=fn=>animate(function run(now){
      if(now<after && fn.name==="renderLoop")animate(run);
      else fn(now);
    });
  },busyFrame);
}});
