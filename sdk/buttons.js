// Select values are stable actions or app.<id>, never physical slot numbers.
const MicaButtons=(()=>{
  const names=["Assistent","Gravadora","Avui","Rellotges","Ordre de veu","Temps","Música","Òrbita","Bluetooth",
    "Panell web","Ajustos","Menú d’apps","Esfera següent","No molestis","Estalvi de bateria","Cap acció"];
  const clockNames=["Mica","Halo","Agulles","Matriu",null,null,null,null,"Brisa","Anells"];
  const customFace=dial=>dial>=4&&dial<=7;
  const validPages=pages=>typeof pages==="string"&&pages.length<=20&&!/[^0-9DWALRBVHPT]/.test(pages)&&
    (!pages||/[0-9]/.test(pages))&&new Set(pages).size===pages.length;
  const keys=["shortcut","triple","hold"],ids=["doubleApp","tripleApp","holdApp"];
  const defaults={shortcut:0,triple:11,hold:13,doubleApp:"",tripleApp:"",holdApp:""};
  const valid=id=>typeof id==="string"&&/^[a-z][a-z0-9_]{0,11}$/.test(id);
  function checked(o){
    keys.forEach((key,i)=>{
      const action=o[key],id=o[ids[i]];
      if(!Number.isInteger(action)||action<0||action>16||(action===16?!valid(id):id!==""))
        throw Error("Revisa les dreceres del botó BOOT.");
    });
    return o;
  }
  function show(field,o,apps=[],faces=[],hasLight=true,hasCalendar=hasLight){
    const prefs=checked({...defaults,...o});
    keys.forEach((key,i)=>{
      const select=field(key),id=prefs[ids[i]];
      select.replaceChildren(...names.map((name,n)=>new Option(name,String(n))));
      if(hasLight&&!apps.some(app=>app.id==="llanterna"))select.add(new Option("Llanterna","app.llanterna"));
      if(hasCalendar&&!apps.some(app=>app.id==="calendari"))select.add(new Option("Calendari","app.calendari"));
      const group=document.createElement("optgroup");
      group.label="Apps instal·lades";
      for(const app of apps)if(valid(app.id))group.append(new Option(app.title,"app."+app.id));
      if(group.children.length)select.append(group);
      if(id&&!(hasLight&&id==="llanterna"||hasCalendar&&id==="calendari")&&!apps.some(app=>app.id===id))select.append(new Option(id+" · pendent d’instal·lar","app."+id));
      select.value=id?"app."+id:String(prefs[key]);
    });
    const face=field("face");
    if(!face)return;
    face.length=4;
    for(let i=0;i<4;i++){
      const opt=new Option(faces[i]||"Esfera lliure · "+(i+1),String(4+i));
      opt.disabled=!faces[i];opt.hidden=opt.disabled;face.append(opt);
    }
    face.append(new Option("Brisa","8"),new Option("Anells","9"));
    face.selectedIndex=prefs.face;
  }
  function read(field,o={}){
    keys.forEach((key,i)=>{
      const value=field(key).value,app=value.startsWith("app.");
      o[key]=app?16:Number(value);o[ids[i]]=app?value.slice(4):"";
    });
    return checked(o);
  }
  function catalog(g,str){
    const apps=[],faces=[];
    for(let i=0;i<8;i++){
      const id=str(g.slotId(i),13);
      if(id)apps.push({id,title:str(g.slotTitle(i),23)});
    }
    for(let i=10;i<14;i++)faces.push(str(g.slotTitle(i),23));
    return {apps,faces};
  }
  return {keys,ids,names,defaults,checked,valid,show,read,catalog,clockNames,customFace,validPages};
})();
if(typeof module==="object"&&module.exports)module.exports=MicaButtons;
