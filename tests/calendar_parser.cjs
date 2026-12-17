const test=require("node:test");
const assert=require("node:assert/strict");
const fs=require("node:fs"),vm=require("node:vm");
const scope={TextEncoder,self:{},ICAL:require("../calendar/vendor/ical.es5.min.cjs")};
vm.runInNewContext(["core","parse"].map(n=>fs.readFileSync(__dirname+"/../calendar/"+n+".js","utf8")).join("\n")+
  "\nself.clock=clock; self.parse=expandCalendar;",scope);
const {clock,parse}=scope.self;
const epoch=d=>Date.parse("2026-"+d+"Z")/1000;
const range=clock.windowAt(epoch("03-15T12:00"),"Europe/Madrid");
const item=(id,...params)=>["BEGIN:VEVENT","UID:"+id,...params,"END:VEVENT"].join("\r\n");
const ics=(...list)=>["BEGIN:VCALENDAR","VERSION:2.0",...list,"END:VCALENDAR"].join("\r\n");
function expand(...list){return JSON.parse(JSON.stringify(parse([ics(...list)],range)))}
test("iCal · weekly across DST, moved, cancelled and excluded dates",()=>{
  const {rows,partial}=expand(
    item("work","DTSTART;TZID=Europe/Madrid:20260316T090000","DURATION:PT30M","SUMMARY:Reunió\\, premsa","LOCATION:Sal"," a 2",
      "RRULE:FREQ=WEEKLY;COUNT=6","EXDATE:20260323T080000Z"),
    item("work","RECURRENCE-ID;TZID=Europe/Madrid:20260406T090000","STATUS:CANCELLED"),
    item("work","RECURRENCE-ID;TZID=Europe/Madrid:20260413T090000","DTSTART:20260414T100000Z","SUMMARY:Canvi"));
  assert.equal(partial,false);
  assert.deepEqual(rows.map(e=>e.from).sort(),["03-16T08:00","03-30T07:00","04-14T10:00","04-20T07:00"].map(epoch));
  assert.deepEqual(rows[1],{from:epoch("03-30T07:00"),to:epoch("03-30T07:30"),title:"Reunió, premsa",place:"Sala 2",allDay:false});
});
test("iCal · preserves a 23-hour all-day Sunday and multiple days",()=>{
  const {rows}=expand(item("a","DTSTART;VALUE=DATE:20260329","SUMMARY:Festiu"),
    item("b","DTSTART;VALUE=DATE:20260327","DTEND;VALUE=DATE:20260331","SUMMARY:Fira"));
  assert.equal(rows[0].to-rows[0].from,23*3600);
  assert.equal(rows[1].to-rows[1].from,95*3600);
  assert.equal(rows[0].from,epoch("03-28T23:00"));
});
test("iCal · floating, UTC, extra dates, unknown zone, duplicates, malicious text",()=>{
  const {rows,skipped}=expand(
    item("x","DTSTART:20260316T100000","DTEND:20260316T110000","SUMMARY:Antiga"),
    item("x","DTSTART:20260316T100000","DTEND:20260316T110000","RDATE:20260317T100000","SEQUENCE:2","SUMMARY:Nova\\nHorari","URL:https://not-sent.invalid"),
    item("bad","DTSTART;TZID=Bad/zone:20260301T100000","SUMMARY:Wrong"),
    item("utc","DTSTART:20260316T100000Z","SUMMARY:UTC"));
  assert.equal(skipped,1);assert.equal(rows.length,3);
  assert.equal(rows[0].title,"Nova Horari");assert.equal(rows[0].from,epoch("03-16T09:00"));
  assert.equal(rows[1].from,epoch("03-17T09:00"));assert.equal(rows[2].from,epoch("03-16T10:00"));
  assert.ok(!JSON.stringify(rows).includes("not-sent"));
  assert.throws(()=>expand(item("bad","DTSTART;TZID=Bad/zone:20260301T100000")));
  assert.throws(()=>parse(["<html>"],range));
});
test("iCal · multiple CalDAV resources, isolated VTIMEZONE, accepted fields only",()=>{
  const tz=["BEGIN:VTIMEZONE","TZID:Custom01","BEGIN:STANDARD","DTSTART:19700101T000000","TZOFFSETFROM:+0530","TZOFFSETTO:+0530","END:STANDARD","END:VTIMEZONE"].join("\r\n");
  const {rows}=parse([ics(tz,item("x","DTSTART;TZID=Custom01:20260316T090000","SUMMARY:Prova","ATTENDEE:mailto:hidden@example.org","BEGIN:VALARM","ACTION:DISPLAY","END:VALARM")),ics(item("y","DTSTART:20260318T100000Z"))],range);
  assert.equal(rows[0].from,epoch("03-16T03:30"));assert.equal(rows[1].from,epoch("03-18T10:00"));
  assert.ok(!JSON.stringify(rows).includes("hidden"));
});
test("wire · 96 prioritized, bounded frames, sort, dedupe and optional location",()=>{
  const data=Array.from({length:120},(_,i)=>({from:range.now+(i-10)*3600,to:range.now+(i-9)*3600,
    title:"📅".repeat(90),place:"🎺".repeat(40),color:7,allDay:false}));
  const lines=clock.frames([data[10],...data],range,987654321,15,true);
  assert.equal(lines.length,98);assert.match(lines[0],/^C\*987654321,96,15,\d+,\d+,1$/);
  assert.equal(lines[1].split(",")[2],String(range.now));assert.ok(lines[1].includes(",14\t"));
  assert.ok(lines.every(r=>Buffer.byteLength(r)<=172&&!r.includes("�")));
  assert.ok(!clock.frames(data,range,42,0,false).join("").includes("🎺"));
});
test("iCal · this and future overrides, cancellation, elapsed hours and nominal days",()=>{
  const {rows,partial}=expand(
    item("x","DTSTART;TZID=Europe/Madrid:20260316T090000","DURATION:PT1H","RRULE:FREQ=WEEKLY;COUNT=8","SUMMARY:Original"),
    item("x","RECURRENCE-ID;RANGE=THISANDFUTURE;TZID=Europe/Madrid:20260323T090000",
      "DTSTART;TZID=Europe/Madrid:20260323T103000","DURATION:PT45M","SUMMARY:Canvi"),
    item("x","RECURRENCE-ID;RANGE=THISANDFUTURE;TZID=Europe/Madrid:20260413T090000","STATUS:CANCELLED"),
    item("nominal","DTSTART;TZID=Europe/Madrid:20260328T120000","DURATION:P1D","SUMMARY:Dia"),
    item("elapsed","DTSTART;TZID=Europe/Madrid:20260328T120000","DURATION:PT24H","SUMMARY:Hores")
  );
  assert.equal(partial,false);
  const changes=rows.filter(e=>e.title==="Canvi").sort((a,b)=>a.from-b.from);
  assert.deepEqual(changes.map(e=>e.from),["03-23T09:30","03-30T08:30","04-06T08:30"].map(epoch));
  assert.ok(changes.every(e=>e.to-e.from===2700));
  assert.equal(rows.filter(e=>e.title==="Original").length,1);
  assert.equal(rows.find(e=>e.title==="Dia").to,epoch("03-29T10:00"));
  assert.equal(rows.find(e=>e.title==="Hores").to,epoch("03-29T11:00"));
});
test("iCal · leap day, duplicate identifiers and an all-day series shifted across March",()=>{
  const r=clock.windowAt(Date.parse("2028-03-01T10:00Z")/1000,"Europe/Madrid");
  const {rows,partial}=parse([ics(
    item("leap","DTSTART;VALUE=DATE:20240229","RRULE:FREQ=YEARLY;BYMONTH=2;BYMONTHDAY=29","SUMMARY:Traspàs"),
    item("course","DTSTART;VALUE=DATE:20280227","RRULE:FREQ=WEEKLY;COUNT=6","SUMMARY:Taller"),
    item("course","RECURRENCE-ID;RANGE=THISANDFUTURE;VALUE=DATE:20280305","DTSTART;VALUE=DATE:20280306","SUMMARY:Taller canviat")
  )],r);
  assert.equal(partial,false);
  const dates=Array.from(rows,e=>clock.date(clock.wall(e.from,r.zone))).sort();
  assert.deepEqual(dates,["2028-02-27","2028-02-29","2028-03-06","2028-03-13","2028-03-20","2028-03-27","2028-04-03"]);
});
