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
  await laboratory(async({page:p,screen})=>{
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
    assert.ok([200,204].includes(await dav("DELETE",event)));
    await p.click("#mcRefresh");await wait(()=>document.getElementById("screen").dataset.calendarSize==="0");
    assert.equal(await p.locator("#mcEvents .mcEvent").count(),0);
    console.log("Mica Web · Radicale over trusted TLS, principal and calendar home, real REPORT, recurrence, changes and removal OK");
  });
}finally{
  if(proc&&proc.exitCode===null){proc.kill();await once(proc,"exit")}
  await rm(temp,{recursive:true,force:true});
}
