import assert from "node:assert/strict";
import { test } from "node:test";
import { readFile } from "node:fs/promises";
import create from "../../simulator/runtime.js";
import { laboratory } from "../fixtures/live.mjs";

const date=Date.UTC(2026,9,10,9,0,0)/1000;
async function fixture(live=false){
  const g=await create(await readFile(new URL("../../build/simulator/"+(live?"web":"mica")+".wasm",import.meta.url)),date);
  const tick=ms=>{while(ms>100){g.render(100);ms-=100}g.render(ms)};
  const tap=(x,y)=>{g.pointer(x,y,1);tick(70);g.pointer(x,y,0);tick(120)};
  const visit=page=>{g.action(page);tick(1050)};
  const text=(ptr,n)=>Buffer.from(g.memory.buffer,ptr,n).toString().split("\0")[0];
  const send=line=>{
    const f=Buffer.from(g.memory.buffer,g.frameAddress(),180);f.fill(0);f.write(line);
    assert.equal(g.sendFrame(),1,line);
  };
  return {g,tick,tap,visit,text,send};
}
for(const live of [false,true])test((live?"Web":"File")+" · in-progress meeting wins, opens the right card and cannot start listening",async()=>{
  const {g,tick,tap,visit,text,send}=await fixture(live);
  send("C+72,4,0");
  send("E+72,0,"+(date-3600)+","+(date+21600)+",1\tFestiu\t");
  send("E+72,1,"+(date+2400)+","+(date+3000)+",0\tConsulta\t");
  send("E+72,2,"+(date-600)+","+(date+600)+",0\tReunió breu\tEstudi");
  send("E+72,3,"+(date-5400)+","+(date-3600)+",0\tCaducada\t");
  send("C=72");tick(80);
  assert.equal(g.dayCount(),3);assert.equal(g.dayRead(),1);
  assert.equal(text(g.dayTitle(),79),"Reunió breu");
  assert.match(text(g.dayWhen(),65),/En curs/);
  visit(2);assert.equal(g.dayPage(),0);
  tap(233,283);assert.equal(g.dayPage(),3);
  tap(233,366);tick(1250);
  assert.ok(g.state()&2048);assert.equal(g.noteKind(),1);assert.equal(g.noteState(),0);
  g.action(20);tick(1200);
  if(live)g.webSync(date+601);
  else for(let i=0;i<11;i++)g.action(38);
  tick(80);assert.equal(g.dayRead(),1);
  assert.equal(text(g.dayTitle(),79),"Consulta");
  assert.match(text(g.dayWhen(),65),/min/);
  send("C");tick(40);assert.equal(g.dayCount(),0);
  assert.notEqual(g.dayRead(),1);assert.notEqual(text(g.dayTitle(),79),"Consulta");
});

test("One tap on the mic, tap to send, name remains a quiet entry and dismiss removes just one notification",async()=>{
  const {g,tick,tap,visit}=await fixture();
  tap(153,375);tick(1200);assert.ok(g.state()&1024);assert.ok(g.state()&(1<<16));
  tap(233,389);tick(1300);assert.ok(g.state()&(1<<17));
  visit(20);tap(253,375);tick(1000);
  assert.ok(g.state()&1024);assert.equal(g.state()&(1<<16),0);
  visit(20);g.action(32);g.action(32);tick(90);
  assert.equal(g.alertCount(),2);
  visit(2);tap(233,378);assert.equal(g.dayPage(),2);
  tap(233,366);assert.equal(g.alertCount(),1);assert.equal(g.dayPage(),0);
});
test("Home voice hold starts before the transition ends and releasing sends without a second tap",async()=>{
  for(const [x,ms] of [[153,560],[253,1650]]){
    const {g,tick}=await fixture();
    g.pointer(x,375,1);tick(70);
    assert.equal(g.state()&(1<<16),0);
    tick(110);
    assert.ok(g.state()&1024);
    assert.ok(g.state()&(1<<16));
    tick(ms-180);
    assert.ok(g.state()&(1<<16));
    // Streaming includes the reply. A spoken answer without a second
    // press verifies that the release reached the recorder.
    g.pointer(x,375,0);tick(1230);
    assert.ok(g.state()&(1<<17));
    assert.equal(g.voiceState()&(256|512),256,"chat replaces waiting while speech plays");
    assert.equal(g.state()&(1<<26),0,"the watch does not open a single-reply reader");
    tick(3100);assert.equal(g.state()&(1<<16),0);
  }
});
test("Voice chat · send from the face and the chat, select latest turn, restore the thread",async()=>{
  const {g,tap,tick,visit}=await fixture();
  const chat=256,waiting=512,scrolled=1024,earlier=2048;
  const view=()=>g.voiceState()&(chat|waiting|scrolled|earlier);
  tap(153,375);tick(1000);tap(193,386);
  assert.equal(view()&(chat|waiting),chat|waiting);
  tick(1200);assert.equal(view()&(chat|waiting),chat);
  tap(233,385); // Stop audio without hiding either bubble.
  assert.equal(g.state()&(3<<16),0);
  tap(233,385);tick(600); // Talk, then Send.
  assert.ok(g.state()&(1<<16));
  tap(193,386);tick(4200);
  assert.equal(view(),chat|scrolled);
  tap(317,47);tap(313,257);tap(233,386);
  assert.equal(view()&(chat|earlier),chat|earlier);
  tap(148,47);
  assert.equal(view(),chat|scrolled);
  tap(119,385);assert.equal(view(),chat);
  tap(347,385);assert.equal(view(),chat|scrolled);
  visit(20);tap(253,375);tick(1000);
  assert.equal(view(),chat|scrolled);
  assert.equal(g.state()&(3<<16),0,"opening history must not record");
});
test("Simulated notes · keep exact frames across pause, ignore extra marks, keep the same clip and disarm the mic",async()=>{
  const {g,tick,tap,visit}=await fixture();
  visit(1);tap(233,316);tick(620);tap(358,316);assert.equal(g.noteMarks(),1);
  tap(108,316);assert.equal(g.noteState(),3);
  const at=g.noteFrames();tick(1800);tap(358,316);
  assert.equal(g.noteFrames(),at);assert.equal(g.noteMarks(),1);
  tap(108,316);tick(750);assert.ok(g.noteFrames()>at);
  tap(108,316);tap(233,316);
  assert.equal(g.noteCount(),2);assert.equal(g.noteState(),0);
});

test("Mica Web · the calendar is local, imports only supported fields and handles the watch’s time zone",async()=>{
  await laboratory(async({page:p,screen,tap,tab})=>{
    const requests=[];
    p.on("request",r=>{if(r.method()==="POST"&&!r.url().endsWith("/state"))requests.push(new URL(r.url()).pathname)});
    await p.click("#manageAgenda");await p.fill("#eventTitle","Revisió de la pauta");
    await p.fill("#eventPlace","Sala d’edició");
    await p.click("#dayAdd");
    await p.waitForFunction(()=>document.querySelector("#nowTitle").textContent==="Revisió de la pauta");
    const formatted=await p.inputValue("#eventStart");
    assert.match(await p.textContent("#nowText"),/min/);
    const later=(+formatted.slice(0,4)+1).toString();
    const files=["BEGIN:VCALENDAR","VERSION:2.0",
      "BEGIN:VEVENT","DTSTART:"+later+"0110T100000Z","DTEND:"+later+"0110T110000Z","SUMMARY:Hora universal","LOCATION:Estudi\\, centre","ATTACH:https://mica.invalid/secret","BEGIN:VALARM","SUMMARY:Privat","END:VALARM","END:VEVENT",
      "BEGIN:VEVENT","DTSTART;TZID=Europe/Madrid:"+later+"0710T113000","DTEND;TZID=Europe/Madrid:"+later+"0710T120000","SUMMARY:Hora ca"," talana","END:VEVENT",
      "BEGIN:VEVENT","DTSTART;VALUE=DATE:"+later+"0610","SUMMARY:Festa","END:VEVENT",
      "BEGIN:VEVENT","DTSTART:"+later+"0110T100000Z","DTEND:"+later+"0110T110000Z","RRULE:FREQ=DAILY","SUMMARY:Repetició","END:VEVENT",
      "BEGIN:VEVENT","DTSTART:"+later+"0110T100000Z","DTEND:"+later+"0110T110000Z","STATUS:CANCELLED","SUMMARY:Anul·lada","END:VEVENT",
      "BEGIN:VEVENT","DTSTART;TZID=Unknown/Bad:"+later+"0110T100000","DTEND:"+later+"0110T110000","SUMMARY:Zona incorrecta","END:VEVENT",
      "END:VCALENDAR"].join("\r\n");
    await p.setInputFiles("#dayFile",{name:"agenda.ics",mimeType:"text/calendar",buffer:Buffer.from(files)});
    await p.waitForFunction(()=>document.querySelectorAll("#dayList>div").length===4);
    const shown=await p.textContent("#dayList");
    assert.match(shown,/Hora universal.*11:00.*Estudi, centre/);
    assert.match(shown,/Hora catalana.*11:30/);assert.match(shown,/Festa.*Tot el dia/);
    assert.doesNotMatch(shown,/Privat|Zona incorrecta|Anul·lada|Repetició/);
    await p.selectOption("#dayLead","0");
    await screen("agenda");await tab("start");await p.click("#nowCard");
    await p.locator('#screen[data-today="0"]').waitFor();await p.waitForTimeout(500);
    await tap(233,276);await p.locator('#screen[data-today="1"]').waitFor();await screen("agenda-cita");
    await tap(233,366);await p.locator("#noteAction").waitFor();
    assert.equal(await p.getAttribute("#screen","data-note"),"0");
    await p.click("#manageAgenda");
    await p.setViewportSize({width:320,height:680});await screen("agenda-320");
    assert.ok(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
    p.once("dialog",d=>d.accept());await p.click("#dayClear");
    assert.equal(await p.locator("#dayList>div").count(),0);
    assert.deepEqual(requests,[]);
  },{timeout:8000});
});
test("Agenda · validate DST, export one private appointment as UTF-8 iCalendar and reimport it unchanged",async()=>{
  await laboratory(async({page:p,screen})=>{
    const outgoing=[];
    p.on("request",r=>{if(r.method()==="POST"&&!r.url().endsWith("/state"))outgoing.push(new URL(r.url()).pathname)});
    await p.click("#manageAgenda");
    const year=+((await p.inputValue("#eventStart")).slice(0,4))+1;
    const transition=new Date(Date.UTC(year,2,31));
    transition.setUTCDate(31-transition.getUTCDay());
    await p.fill("#eventStart",transition.toISOString().slice(0,10)+"T02:25");
    await p.fill("#eventTitle","Hora inexistent");
    await p.click("#dayAdd");await p.locator("#dayNotice.bad").filter({hasText:/no existeix/}).waitFor();
    assert.equal(await p.locator("#dayList>div").count(),0);
    const title="Cafè, projecte; seguiment",place="Sala de l’edició, a baix; \\annex, annex, annex, annex, annex";
    await p.fill("#eventTitle",title);await p.fill("#eventPlace",place);
    await p.fill("#eventStart",year+"-07-14T11:10");await p.selectOption("#eventDuration","30");await p.click("#dayAdd");
    await p.locator("#dayList>div").waitFor();
    const [download]=await Promise.all([p.waitForEvent("download"),p.getByRole("button",{name:/^Baixa .ics/}).click()]);
    const bytes=await readFile(await download.path()),file=bytes.toString();
    assert.equal(download.suggestedFilename(),"Mica-"+year+"0714.ics");
    assert.ok(file.startsWith("BEGIN:VCALENDAR\r\nVERSION:2.0\r\n"));
    assert.ok(file.includes("DTSTART:"+year+"0714T091000Z\r\nDTEND:"+year+"0714T094000Z"));
    assert.match(file,/SUMMARY:Cafè\\, projecte\\; seguiment/);
    assert.ok(!/VALARM|MAILTO|ATTACH|TRIGGER|https?:|VTODO/i.test(file));
    assert.ok(file.split("\r\n").every(line=>Buffer.byteLength(line,"utf8")<=75));
    p.once("dialog",d=>d.accept());await p.click("#dayClear");
    await p.setInputFiles("#dayFile",{name:"Mica.ics",mimeType:"text/calendar",buffer:bytes});
    await p.locator("#dayList>div").waitFor();
    const shown=await p.textContent("#dayList");
    assert.ok(shown.includes(title)&&shown.includes(place)&&shown.includes("11:10 – 11:40"),shown);
    await p.setViewportSize({width:320,height:680});await screen("agenda-ics-320");
    assert.ok(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));assert.deepEqual(outgoing,[]);
  },{timeout:8000});
});
test("Agenda · fall overlap uses the first local hour, while a UTC import keeps its explicit instant",async()=>{
  await laboratory(async({page:p})=>{
    await p.click("#manageAgenda");
    const year=+((await p.inputValue("#eventStart")).slice(0,4))+1;
    const transition=new Date(Date.UTC(year,9,31));
    transition.setUTCDate(31-transition.getUTCDay());
    const day=transition.toISOString().slice(0,10),date=day.replaceAll("-","");
    await p.fill("#eventStart",day+"T02:10");await p.selectOption("#eventDuration","15");
    await p.fill("#eventTitle","Manual");await p.click("#dayAdd");
    const file=["BEGIN:VCALENDAR","VERSION:2.0",
      "BEGIN:VEVENT","DTSTART;TZID=Europe/Madrid:"+date+"T023000","DTEND;TZID=Europe/Madrid:"+date+"T024500","SUMMARY:Local","END:VEVENT",
      "BEGIN:VEVENT","DTSTART:"+date+"T013000Z","DTEND:"+date+"T014500Z","SUMMARY:UTC","END:VEVENT",
      "END:VCALENDAR"].join("\r\n");
    await p.setInputFiles("#dayFile",{name:"canvi.ics",mimeType:"text/calendar",buffer:Buffer.from(file)});
    await p.waitForFunction(()=>document.querySelectorAll("#dayList>div").length===3);
    for(const [name,time] of [["Manual","0010"],["Local","0030"],["UTC","0130"]]){
      const [download]=await Promise.all([p.waitForEvent("download"),p.getByRole("button",{name:"Baixa .ics · "+name}).click()]);
      const data=await readFile(await download.path(),"utf8");
      assert.ok(data.includes("DTSTART:"+date+"T"+time+"00Z"),data);
    }
  });
});
