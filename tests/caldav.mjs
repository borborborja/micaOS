// Optional integration with a real, disposable CalDAV server; no real accounts,
// network interfaces or phone permissions. All writes go to this fixture only.
import {strict as assert} from "node:assert";
import {request} from "node:https";
import {createServer} from "node:net";
import {once} from "node:events";
import {spawn,execFileSync} from "node:child_process";
import {readFile,mkdtemp,rm,writeFile} from "node:fs/promises";
import {setTimeout as delay} from "node:timers/promises";
import {join} from "node:path";
import {tmpdir} from "node:os";
import {laboratory,root} from "../installer/fixtures/live.mjs";

const temp=await mkdtemp(join(tmpdir(),"mica-radicale-"));
const file=n=>join(temp,n);
let proc;
try{
  const open=createServer().listen(0,"127.0.0.1");
  await once(open,"listening");
  const host="127.0.0.1:"+open.address().port;
  const url="https://"+host;
  const user="lab",password="temporary-calendar-check";
  await writeFile(file("test.cnf"),"[req]\ndistinguished_name=dn\nx509_extensions=ext\n[dn]\n[ext]\nsubjectAltName=IP:127.0.0.1\nbasicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign,digitalSignature,keyEncipherment\nsubjectKeyIdentifier=hash\n");
  execFileSync("openssl",["req","-newkey","rsa:2048","-nodes","-x509","-days","1","-subj","/CN=calendar-test",
    "-config",file("test.cnf"),"-keyout",file("key.pem"),"-out",file("ca.pem")],{stdio:"pipe"});
  process.env.SSL_CERT_FILE=file("ca.pem");
  const ca=await readFile(file("ca.pem"));
  await writeFile(file("users"),user+":"+password+"\n");
  await writeFile(file("radicale.conf"),[
    "[server]","hosts = "+host,"ssl = True","certificate = "+file("ca.pem"),"key = "+file("key.pem"),
    "[auth]","type = htpasswd","htpasswd_filename = "+file("users"),"htpasswd_encryption = plain",
    "[storage]","filesystem_folder = "+file("store"),"[rights]","type = owner_only","[logging]","level = warning"
  ].join("\n"));
  open.close();await once(open,"close");
  proc=spawn(process.env.MICA_RADICALE_PYTHON||join(root,"build/caldav-lab/bin/python"),
    ["-m","radicale","-C",file("radicale.conf")],{cwd:temp,stdio:["ignore","ignore","inherit"]});
  const dav=(method,path,body="")=>new Promise((resolve,reject)=>{
    const call=request(url+path,{method,ca,auth:user+":"+password,headers:{
      "Content-Type":method==="PUT"?"text/calendar; charset=utf-8":"application/xml",
      "Content-Length":Buffer.byteLength(body),"Depth":"0"}},res=>{
      res.resume();res.on("end",()=>resolve(res.statusCode));
    });
    call.on("error",reject);call.end(body);
  });
  let status;
  for(let i=0;i<80&&proc.exitCode===null;i++){
    try{status=await dav("PROPFIND","/lab/");break}catch{await delay(80)}
  }
  assert.equal(status,207,"Start the disposable Radicale fixture");
  const path="/lab/proves/";
  assert.equal(await dav("MKCALENDAR",path,'<C:mkcalendar xmlns:C="urn:ietf:params:xml:ns:caldav" xmlns:D="DAV:"><D:set><D:prop><D:displayname>Agenda del taller</D:displayname></D:prop></D:set></C:mkcalendar>'),201);
  const event=path+"cita.ics",stamp=t=>new Date(t).toISOString().replace(/[-:]/g,"").slice(0,15)+"Z";
  const ics=["BEGIN:VCALENDAR","VERSION:2.0","PRODID:-//Test//Mica//CA","BEGIN:VEVENT","UID:local-only",
    "DTSTAMP:"+stamp(Date.now()),"DTSTART:"+stamp(Date.now()+300000),"DURATION:PT1H","SUMMARY:Taller de ceràmica",
    "RRULE:FREQ=WEEKLY;COUNT=4","END:VEVENT","END:VCALENDAR",""].join("\r\n");
  assert.equal(await dav("PUT",event,ics),201);
  const get=uri=>new Promise((resolve,reject)=>{
    const call=request(url+uri,{method:"GET",ca,auth:user+":"+password},res=>{
      let value="";res.setEncoding("utf8");res.on("data",s=>value+=s);res.on("end",()=>resolve(value));
    });
    call.on("error",reject);call.end();
  });
  const task=path+"pendent.ics";
  const vtodo=["BEGIN:VCALENDAR","VERSION:2.0","PRODID:-//Test//Mica//CA","BEGIN:VTODO","UID:pendent-a-1",
    "DTSTAMP:"+stamp(Date.now()),"SUMMARY:Comprar cafè","DESCRIPTION:Conserva la nota","PRIORITY:1","STATUS:NEEDS-ACTION",
    "DUE;VALUE=DATE:20261220","END:VTODO","END:VCALENDAR",""].join("\r\n");
  assert.equal(await dav("PUT",task,vtodo),201);
  const daily=vtodo.replace("pendent-a-1","no-repeat").replace("Comprar cafè","Només servidor").replace("STATUS:NEEDS-ACTION",
    "RRULE:FREQ=DAILY;COUNT=4\r\nDTSTART;VALUE=DATE:20261219\r\nSTATUS:NEEDS-ACTION");
  assert.equal(await dav("PUT",path+"daily.ics",daily),201);
  await laboratory(async({page:p,screen,tab,tap})=>{
    await p.click("#manageAgenda");await p.click("#mcAdd");
    await p.selectOption("#mcKind","dav");await p.fill("#mcURL",url+"/");
    await p.fill("#mcLogin",user);await p.fill("#mcPassword",password);await p.click("#mcDiscover");
    const wait=async q=>{
      try{await p.waitForFunction(q)}
      catch(e){console.error(await p.textContent("#mcStatus"),await p.textContent("#mcSources"));throw e}
    };
    await wait(()=>document.getElementById("mcName").value==="Agenda del taller");
    await p.click("#mcSave");await wait(()=>document.getElementById("screen").dataset.calendarSize==="4");
    await p.click('[data-mc-view="list"]');await p.click("#openCalendar");
    assert.equal(await p.locator("#mcEvents .mcEvent").count(),4);
    assert.ok((await p.textContent("#mcEvents")).includes("Taller de ceràmica"));
    await screen("radicale");
    assert.ok([201,204].includes(await dav("PUT",event,ics.replace("Taller de ceràmica","Taller de música").replace("COUNT=4","COUNT=3"))));
    await p.click("#mcRefresh");await wait(()=>document.getElementById("screen").dataset.calendarSize==="3");
    assert.ok((await p.textContent("#mcEvents")).includes("Taller de música"));
    const untouched=await get(event);
    await tab("studio");
    const root=p.locator("#studio");
    const el=s=>root.locator(s);
    await el("#appsTab").click();
    await el('[aria-label="Instal·la · Tasques"]').click();
    await el("#status").filter({hasText:/Confirma el canvi/}).waitFor();await p.locator('#screen[data-page="-2"]').waitFor();await p.waitForTimeout(1150);await tap(315,338);
    await el("#status").filter({hasText:/App instal·lada/}).waitFor();
    await el('[aria-label="Obre · Tasques"]').click();
    await el('[aria-label="Gestiona · Tasques"]').click();
    const action=async id=>el("#task"+id).click();
    const review=async()=>{
      await action("Compare");await el("#taskReview:not([hidden])").waitFor();
    };
    const sync=async()=>{
      await action("Apply");
      await el("#taskMessage").filter({hasText:/Llista verificada/}).waitFor();
    };
    const save=async()=>{
      await action("Save");await el("#taskMessage").filter({hasText:/Llista desada/}).waitFor();
    };
    await el("#taskDav summary").click();
    await el("#taskSourceBox:not([hidden])").waitFor();
    await el("#taskSource").selectOption({index:1});
    await review();
    assert.match(await el("#taskChanges").textContent(),/Comprar cafè/);
    assert.doesNotMatch(await el("#taskChanges").textContent(),/Només servidor|Taller de música/);
    assert.match(await el("#taskTotals").textContent(),/1 sense importar/);
    await sync();
    assert.match(await el("#taskRows").textContent(),/20\/12\/2026/);
    await el('[aria-label="Completa · Comprar cafè"]').click();
    await save();await review();
    assert.match(await el("#taskTotals").textContent(),/1 per enviar/);
    await action("Done");await tap(312,94);await p.waitForTimeout(460);
    await screen("tasks-caldav");await sync();
    const checked=await get(task);
    assert.match(checked,/STATUS:COMPLETED/);assert.match(checked,/PERCENT-COMPLETE:100/);
    assert.match(checked,/DESCRIPTION:Conserva la nota/);
    await action("Done");await el('[aria-label="Reobre · Comprar cafè"]').click();await save();
    await review();await sync();
    const undone=await get(task);
    assert.match(undone,/STATUS:NEEDS-ACTION/);assert.doesNotMatch(undone,/\nCOMPLETED:/);
    assert.ok([200,204].includes(await dav("PUT",task,undone.replace("Comprar cafè","Comprar te"))));
    await review();await sync();await action("Pending");
    assert.match(await el("#taskRows").textContent(),/Comprar te/);
    await el('[aria-label="Edita · Comprar te"]').click();
    await el("#taskTitle").fill("Comprar pa");await action("Add");await save();
    await review();
    const another=undone.replace("Comprar cafè","Comprar llet");
    assert.ok([200,204].includes(await dav("PUT",task,another)));
    await action("Apply");await el("#taskMessage").filter({hasText:/Ha canviat una tasca/}).waitFor();
    assert.match(await get(task),/Comprar llet/);
    await review();assert.match(await el(".taskChange.conflict").textContent(),/Comprar pa.*Comprar llet/);
    assert.equal(await el(".taskChange.conflict select").inputValue(),"keep");
    await el(".taskChange.conflict select").selectOption("pull");await sync();
    await el("#taskTitle").fill("Cafè, pa i llet");await action("Add");await save();
    await review();
    const choose=el(".taskChange").filter({hasText:"Cafè, pa i llet"}).locator("select");
    assert.equal(await choose.inputValue(),"local");
    await choose.selectOption("create");await sync();
    await review();assert.match(await el("#taskTotals").textContent(),/2 iguals/);await action("Back");
    await el('[aria-label="Treu · Comprar llet"]').click();await el('[aria-label="Confirma · Comprar llet"]').click();await save();
    assert.match(await get(task),/Comprar llet/);
    assert.equal(await get(event),untouched);
    await action("Exit");
    await tab("start");await p.click("#manageAgenda");
    console.log("Tasques · real Radicale TLS, saved subscription, VTODO import, create, complete, reopen, pull, 412, conflict, private removal and untouched VEVENT OK");
    assert.ok([200,204].includes(await dav("DELETE",event)));
    await p.click("#mcRefresh");await wait(()=>document.getElementById("screen").dataset.calendarSize==="0");
    assert.equal(await p.locator("#mcEvents .mcEvent").count(),0);
    console.log("Mica Web · Radicale over trusted TLS, principal and calendar home, real REPORT, recurrence, changes and removal OK");
  });
}finally{
  if(proc&&proc.exitCode===null){proc.kill();await once(proc,"exit")}
  await rm(temp,{recursive:true,force:true});
}
