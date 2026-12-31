const get=id=>document.getElementById("mc"+id);
const palette=["#8bebcc","#cdb2ff","#ffb36c","#a8c7fa","#ff99ac","#fdd663","#9fe592","#efabff"];
function node(tag,text="",cls=""){
  const n=document.createElement(tag);
  n.className=cls;n.textContent=text;return n;
}
function button(label,act,cls=""){
  const b=node("button",label,cls);
  b.type="button";b.onclick=act;return b;
}
function swatch(el,index){
  el.style.setProperty("--swatch",palette[index&7]);
  return el;
}
function calendarView(locale="ca",label=text=>text){
  const {day,midnight,weekday,wall}=clock;
  const days=locale==="en"?["Mo","Tu","We","Th","Fr","Sa","Su"]:
    locale==="es"?["Lu","Ma","Mi","Ju","Vi","Sá","Do"]:["Dl","Dt","Dc","Dj","Dv","Ds","Dg"];
  const count=n=>n+" "+label(n===1?"cita":"cites");
  const format=options=>{
    const f=new Intl.DateTimeFormat(locale,{timeZone:"UTC",...options});
    return t=>{const s=f.format(t*1000);return s[0].toLocaleUpperCase(locale)+s.slice(1)};
  };
  const full=format({weekday:"long",day:"numeric",month:"long"});
  const month=format({month:"long",year:"numeric"});
  const brief=format({day:"numeric",month:"short"});
  const number=t=>new Date(t*1000).getUTCDate();
  const views=Array.from(get("Root").querySelectorAll("[data-mc-view]"));
  let mode="month",selected=0,today=0,from=0,to=0,list=[],now=0,limit=20;
  const inside=v=>v>=from&&v<to;
  const clamp=v=>Math.max(from,Math.min(v,to-day));
  const matches=d=>list.filter(e=>e.end>d&&e.start<d+day);
  function offset(step){
    if(mode!=="month")return selected+step*day*(mode==="week"?7:1);
    const d=new Date(selected*1000);
    return Date.UTC(d.getUTCFullYear(),d.getUTCMonth()+step,1)/1000;
  }
  function choose(date){
    selected=clamp(date);limit=20;
    render();
  }
  function grid(){
    const area=get("Grid");
    area.replaceChildren();
    area.hidden=mode==="day"||mode==="list";
    if(area.hidden)return;
    for(const text of days)area.append(node("span",text));
    const first=mode==="month"?offset(0):selected;
    const start=first-weekday(first)*day;
    const end=mode==="month"?start+Math.ceil((offset(1)-start)/(day*7))*7*day:start+7*day;
    for(let d=start;d<end;d+=day){
      const inMonth=d>=first && (mode==="week"||d<offset(1));
      const b=button(String(number(d)),()=>choose(d),inMonth||mode==="week"?"":"mcOther");
      b.dataset.date=clock.date(d);
      b.disabled=!inside(d);
      b.setAttribute("aria-pressed",String(d===selected));
      if(d===today){b.classList.add("mcNow");b.setAttribute("aria-current","date")}
      const hits=matches(d),dots=node("span","","mcDots");
      b.setAttribute("aria-label",full(d)+(hits.length?", "+count(hits.length):""));
      for(const row of hits.slice(0,3))dots.append(swatch(node("i"),row.color));
      b.append(dots);area.append(b);
    }
  }
  function eventNode(e,d){
    const row=swatch(node("div","","mcEvent"),e.color);
    const live=e.start<=now&&now<e.end&&!e.allDay;
    const several=midnight(e.end-1)!==midnight(e.start);
    const when=node("div",e.allDay?label("Tot el dia"):e.start<d?brief(e.start):clock.hhmm(e.start),"mcHour");
    if(!e.allDay)when.append(node("small",e.end>d+day?brief(e.end):clock.hhmm(e.end)));
    const main=node("div");
    main.append(node("b",e.title));
    if(several){
      const start=brief(e.start)+(e.allDay?"":" · "+clock.hhmm(e.start));
      const end=e.allDay?brief(e.end-1):brief(e.end)+" · "+clock.hhmm(e.end);
      main.append(node("small",start+" – "+end));
    }
    const detail=[live?"Ara":"",e.name,e.place].filter(Boolean).join(" · ");
    if(detail)main.append(node("small",detail));
    row.append(when,main);
    return row;
  }
  function render(){
    if(!today)return;
    const start=selected-weekday(selected)*day;
    const title=mode==="month"?month(selected):mode==="week"?brief(start)+" – "+brief(start+6*day):
      mode==="day"?full(selected):"Des del "+brief(selected).toLocaleLowerCase("ca");
    get("Title").textContent=title;
    get("Prev").disabled=(mode==="month"?offset(0):mode==="week"?start:selected)<=from;
    get("Next").disabled=(mode==="week"?start+7*day:offset(1))>=to;
    for(const b of views)b.setAttribute("aria-pressed",String(mode===b.dataset.mcView));
    grid();
    const area=get("Events");
    area.replaceChildren();
    const heading=d=>node("div",(d===today?label("Avui")+" · ":"")+full(d),"mcDate");
    const rows=mode==="list"?list.filter(e=>e.end>selected):matches(selected);
    if(mode!=="list"&&mode!=="day")area.append(heading(selected));
    if(!rows.length)area.append(node("div",label(mode==="list"?"Cap cita fins al final del període.":"Cap cita per a aquest dia."),"mcEmpty"));
    let last=-1;
    for(const e of rows.slice(0,limit)){
      const d=Math.max(selected,midnight(e.start));
      if(mode==="list"&&d!==last){last=d;area.append(heading(d))}
      area.append(eventNode(e,d));
    }
    get("More").hidden=rows.length<=limit;
  }
  get("More").onclick=()=>{limit+=30;render()};
  get("Today").onclick=()=>choose(today);
  get("Prev").onclick=()=>choose(mode==="month"?offset(0)-day:offset(-1));
  get("Next").onclick=()=>choose(offset(1));
  for(const b of views)b.onclick=()=>{mode=b.dataset.mcView;limit=20;render()};
  function update(events,range,partial){
    const z=range.zone;
    const follow=today===selected;
    now=wall(range.now,z);today=midnight(now);
    from=midnight(wall(range.from,z));to=midnight(wall(range.to-1,z))+day;
    if(follow||!inside(selected))selected=today;
    list=events.map(e=>{
      const start=wall(e.from,z),end=wall(e.to,z);
      return {...e,start,end:end<=start?start+e.to-e.from:end};
    });
    get("Span").textContent=brief(from)+" – "+brief(to-day)+" · "+z+" · "+count(list.length)+
      (list.length>96?" · "+label("Se n’envien 96."):"")+(partial?" · "+label("Dades parcials"):"");
    render();
  }
  function clear(){
    selected=0;list=[];today=0;
    for(const id of ["Events","Grid","Title","Span"])get(id).replaceChildren();
  }
  return {update,clear};
}
