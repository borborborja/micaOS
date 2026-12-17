import {test} from "node:test";
import {strict as assert} from "node:assert";
import {createServer} from "node:https";
import {once} from "node:events";
import {execFileSync} from "node:child_process";
import {readFile,mkdtemp,rm,writeFile} from "node:fs/promises";
import {join} from "node:path";
import {tmpdir} from "node:os";
import {pathToFileURL} from "node:url";
import {chromium} from "playwright-core";
import {laboratory,root} from "../fixtures/live.mjs";

const event=(title,count=1)=>[
  "BEGIN:VCALENDAR","VERSION:2.0","PRODID:-//Lab//Mica//CA","BEGIN:VEVENT","UID:"+title,
  "DTSTART:"+new Date(Date.now()+900000).toISOString().replace(/[-:]/g,"").slice(0,15)+"Z",
  "DURATION:PT30M","SUMMARY:"+title,"LOCATION:Sala de proves","RRULE:FREQ=DAILY;COUNT="+count,
  "ATTENDEE:mailto:private@example.invalid","ATTACH:https://hidden.invalid","END:VEVENT","END:VCALENDAR"
].join("\r\n");
const envelope=xml=>'<?xml version="1.0"?><D:multistatus xmlns:D="DAV:" xmlns:C="urn:ietf:params:xml:ns:caldav">'+xml+'</D:multistatus>';
const props=(href,data)=>'<D:response><D:href>'+href+'</D:href><D:propstat><D:prop>'+data+
  '</D:prop><D:status>HTTP/1.1 200 OK</D:status></D:propstat></D:response>';
const wait=(p,id,pattern)=>p.locator("#"+id).filter({hasText:pattern}).waitFor();
const size=(p,n)=>p.waitForFunction(count=>document.querySelector("#screen").dataset.calendarSize===String(count),n);
const phrase="Local-Only-Calendar-Lab";

async function fixture(fn){
  const home=await mkdtemp(join(tmpdir(),"mica-caldav-"));
  const file=name=>join(home,name),ca=file("ca.pem");
  const original=process.env.SSL_CERT_FILE;
  const calls=[];
  let server;
  try{
    await writeFile(file("test.cnf"),"[req]\ndistinguished_name=dn\nx509_extensions=ext\n[dn]\n[ext]\nsubjectAltName=IP:127.0.0.1\nbasicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign,digitalSignature,keyEncipherment\nsubjectKeyIdentifier=hash\n");
    execFileSync("openssl",["req","-newkey","rsa:2048","-nodes","-x509","-days","1","-subj","/CN=calendar-test",
      "-config",file("test.cnf"),"-keyout",file("key.pem"),"-out",ca],{stdio:"pipe"});
    const state={online:true};
    const request=(req,res)=>{
      const {method,url,headers}=req;
      const out=(status,data="",extra={})=>{res.writeHead(status,{"Content-Type":"application/xml",...extra});res.end(data)};
      let body="";
      req.on("data",chunk=>body+=chunk);
      req.on("end",()=>{
        calls.push({method,url,headers,body});
        if(!state.online)return out(503);
        if(url==="/public.ics")return out(200,event("Classe de català",4),{"Content-Type":"text/calendar"});
        if(url==="/go")return out(302,"",{Location:"/public.ics"});
        if(url==="/away")return out(302,"",{Location:"https://elsewhere.invalid/dav/"});
        if(headers.authorization!=="Basic "+Buffer.from("calendar:only-for-tests").toString("base64"))return out(401);
        if(url==="/")return out(200,"<!DOCTYPE html><html></html>",{"Content-Type":"text/html"});
        if(url==="/.well-known/caldav")return out(301,"",{Location:"/dav/"});
        const collection="/dav/agenda/";
        if(url==="/dav/")return out(207,envelope(props(url,"<D:current-user-principal><D:href>/people/id/</D:href></D:current-user-principal>")));
        if(url==="/people/id/")return out(207,envelope(props(url,"<C:calendar-home-set><D:href>/cals/</D:href></C:calendar-home-set>")));
        if(url==="/cals/")return out(207,envelope(props(collection,"<D:displayname>Feina &amp; taller</D:displayname><D:resourcetype><D:collection/><C:calendar/></D:resourcetype>")));
        if(url===collection&&method==="REPORT")return out(207,envelope(props(collection+"1.ics","<C:calendar-data><![CDATA["+event("Reunió de prova",2)+"]]></C:calendar-data>")));
        out(404);
      });
    };
    server=createServer({key:await readFile(file("key.pem")),cert:await readFile(ca)},request);
    server.on("tlsClientError",()=>{});
    server.listen(0,"127.0.0.1");await once(server,"listening");
    process.env.SSL_CERT_FILE=ca;
    await fn({calls,origin:"https://127.0.0.1:"+server.address().port,state});
  }finally{
    if(original===undefined)delete process.env.SSL_CERT_FILE;else process.env.SSL_CERT_FILE=original;
    server?.closeAllConnections();server?.close();await rm(home,{recursive:true,force:true});
  }
}
test("Mica Web · real TLS iCal, CalDAV discovery and REPORT, encrypted profile and refresh failures",async()=>{
  await fixture(async({origin,calls,state})=>laboratory(async({page:p,tab,screen,base,ready})=>{
    await p.click("#manageAgenda");await p.click("#mcAdd");
    await p.fill("#mcURL",origin+"/go");await p.fill("#mcName","Llengua");
    await p.click("#mcSave");await wait(p,"mcStatus",/desat.*4 cites/);await size(p,4);
    assert.deepEqual(calls.map(r=>r.method),["GET","GET"]);
    await p.click("#mcAdd");await p.selectOption("#mcKind","dav");
    await p.fill("#mcURL",origin+"/");await p.fill("#mcLogin","calendar");await p.fill("#mcPassword","wrong");
    await p.click("#mcDiscover");await wait(p,"mcStatus",/Accés denegat/);
    await p.fill("#mcPassword","only-for-tests");await p.click("#mcDiscover");
    await wait(p,"mcStatus",/Tria el calendari/);
    assert.equal(await p.inputValue("#mcName"),"Feina & taller");
    assert.deepEqual(calls.slice(-5,-3).map(r=>r.url),["/","/.well-known/caldav"]);
    assert.deepEqual(calls.slice(-3).map(r=>[r.method,r.url,r.headers.depth]),
      [["PROPFIND","/dav/","0"],["PROPFIND","/people/id/","0"],["PROPFIND","/cals/","1"]]);
    await p.click("#mcSave");await wait(p,"mcStatus",/desat.*2 cites/);await size(p,6);
    assert.equal(calls.at(-1).method,"REPORT");assert.equal(calls.at(-1).headers.depth,"1");
    assert.match(calls.at(-1).body,/time-range start="\d{8}T\d{6}Z" end="\d{8}T\d{6}Z"/);
    await p.click("#openCalendar");await p.click('[data-mc-view="list"]');
    await wait(p,"mcEvents",/Classe de català/);await wait(p,"mcEvents",/Reunió de prova/);
    assert.doesNotMatch(await p.textContent("#mcEvents"),/ATTACH|private@|hidden.invalid/);
    await screen("calendari-llista");
    state.online=false;
    await p.click("#mcRefresh");await wait(p,"mcSources",/Última lectura/);await size(p,6);
    state.online=true;
    await p.click("#mcRefresh");await wait(p,"mcStatus",/actualitzats/);
    const menu=()=>p.getByRole("button",{name:"Opcions de Feina & taller"});
    await menu().click();await p.locator("#mcSources button",{hasText:"Pausa"}).click();await size(p,4);
    await menu().click();await p.locator("#mcSources button",{hasText:"Activa"}).click();await size(p,6);
    await tab("profile");await p.fill("#phrase",phrase);await p.fill("#repeat",phrase);
    await p.click("#persist");await wait(p,"profileReport",/desat al Mac/);
    const disk=await readFile(join(base,"rellotge.micaweb"),"ascii");
    assert.doesNotMatch(disk,/only-for-tests|\/dav\/|Reunió/);
    await p.click("#lock");await p.locator("#welcomeBack").waitFor();await ready();
    assert.equal(await p.textContent("#mcEvents"),"");
    await p.click("#welcomeBack");await p.fill("#phrase",phrase);await p.click("#persist");
    await wait(p,"profileLink",/El meu perfil/);await p.click("#manageAgenda");await size(p,6);
    await menu().click();p.once("dialog",d=>d.accept());await p.locator("#mcSources button",{hasText:"Elimina"}).click();await size(p,4);
    await p.click("#mcAdd");await p.fill("#mcURL",origin+"/away");await p.click("#mcSave");
    await wait(p,"mcStatus",/altre domini/);
    assert.ok(calls.every(r=>!r.url.includes("only-for-tests")));
    assert.equal(await p.evaluate(()=>localStorage.length),0);
    await p.click("#mcCancel");assert.equal(await p.inputValue("#mcPassword"),"");
  }));
});
test("Local demo · opens an ICS, reads only the visible fields, four views fit a compact screen",async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined});
  try{
    const p=await browser.newPage({viewport:{width:320,height:680}});
    const leaks=[],errors=[];
    p.on("request",r=>{if(/^https?:/.test(r.url()))leaks.push(r.url())});
    p.on("pageerror",e=>errors.push(e.message));p.setDefaultTimeout(7500);
    await p.goto(pathToFileURL(join(root,"build/Prova-micaOS.html")).href+"#calendari");
    await size(p,15);
    await p.setInputFiles("#mcFile",{name:"ical.ics",mimeType:"text/calendar",buffer:Buffer.from(event("Visita al museu",3))});
    await wait(p,"mcStatus",/3 cites/);await size(p,18);
    for(const mode of ["month","week","day","list"]){
      await p.click('[data-mc-view="'+mode+'"]');
      assert.ok(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
    }
    await wait(p,"mcEvents",/Visita al museu/);await p.click("#mcNext");await p.click("#mcToday");
    assert.equal(await p.isVisible("#mcAdd"),false);
    assert.deepEqual(errors,[]);assert.deepEqual(leaks,[]);
  }finally{await browser.close()}
});
