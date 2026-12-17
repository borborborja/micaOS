// MICA2 authoring compiler. Shared verbatim by the web workshop, Pocket
// and the Node CLI. Only the bounded binary drawing program runs on a watch.
const MicaDesign=(()=>{
  "use strict";
  const utf8=new TextEncoder(),decoder=new TextDecoder("utf-8",{fatal:true});
  const maxBytes=12288,maxSource=65536;
  const fail=(at,msg)=>{throw Error(at+" · "+msg)};
  const own=(v,k)=>Object.prototype.hasOwnProperty.call(v,k);
  const object=(v,k,keys)=>{
    if(!v||typeof v!=="object"||Array.isArray(v)||Object.getPrototypeOf(v)!==Object.prototype)fail(k,"cal un objecte");
    if(keys)for(const n of Object.keys(v))if(!keys.includes(n))fail(k+"."+n,"camp desconegut");
    return v;
  };
  const integer=(n,min,max,k)=>{
    if(!Number.isInteger(n)||n<min||n>max)fail(k,"cal un enter de "+min+" a "+max);
    return n;
  };
  function array(v,min,max,k){
    if(!Array.isArray(v)||v.length<min||v.length>max)fail(k,"cal una llista de "+min+" a "+max+" elements");
    return v;
  }
  function identifier(s,k,limit=24){
    if(typeof s!=="string"||!/^[a-z][a-z0-9_]*$/.test(s)||s.length>limit||s==="constructor")fail(k,"utilitza minúscules, xifres i _ (màxim "+limit+")");
    return s;
  }
  function dictionary(v,k,count){
    const pairs=Object.entries(object(v,k));
    if(pairs.length>count)fail(k,"màxim "+count+" entrades");
    for(const [name] of pairs)identifier(name,k+"."+name);
    return pairs;
  }
  const glyphs=/^[\x20-\x7eÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·]+$/u;
  function label(value,limit,k){
    if(typeof value!=="string"||value.trim()!==value||!glyphs.test(value)||utf8.encode(value).length>limit||/[|{}]/.test(value))
      fail(k,"text buit, massa llarg o amb caràcters no admesos (màxim "+limit+" bytes)");
    return value;
  }
  // JSON.parse alone silently keeps the last duplicate property. Refuse
  // ambiguous source documents, including differently escaped property names.
  function read(source){
    if(typeof source!=="string"||source.length>maxSource||utf8.encode(source).length>maxSource)fail("MICA2","el límit del fitxer font és de 64 KiB");
    let result;
    try{result=JSON.parse(source)}catch(e){fail("JSON",e.message.slice(0,125))}
    const stack=[];
    for(const m of source.matchAll(/"(?:[^"\\]|\\.)*"|[{}[\]]/g)){
      const token=m[0];
      if(token==="{"||token==="["){
        if(stack.length>=20)fail("JSON","massa nivells");
        stack.push(new Set());
      }else if(token==="}"||token==="]")stack.pop();
      else if(/^\s*:/.test(source.slice(m.index+token.length))){
        const name=JSON.parse(token),names=stack[stack.length-1];
        if(names.has(name))fail("JSON","clau repetida · "+name.slice(0,40));
        names.add(name);
      }
    }
    return result;
  }
  const inputs=["hour","hour24","minute","second","day","month","year","weekday","battery","charging","usb","valid","economy","live","ambient","dnd","alarm","weather","temperature","condition","language","elapsed","left","linked"];
  const ops=["+","-","*","/","%","<","<=",">",">=","==","!=","&&","||","neg","!","abs","floor","ceil","round","sin","cos","min","max","clamp","choose"];
  const functions={abs:1,floor:1,ceil:1,round:1,sin:1,cos:1,min:2,max:2,clamp:3,choose:3};
  const precedence={"||":1,"&&":2,"==":3,"!=":3,"<":4,"<=":4,">":4,">=":4,"+":5,"-":5,"*":6,"/":6,"%":6};
  const words=["time","date","dayName","monthName","meridiem"];
  const formats=["int","02","03","04","clock","fixed1","fixed2"];
  const shapes=["rect","circle","arc","line","hand","ticks","bar","text","image","weather","pet"];
  const fonts=["sans","bold","digits","pixel","dots","segment"];
  const alignments=["left","center","right"];
  const links=["assistant","today","alarms","weather","home","menu"];
  const fields={
    rect:["w","h","radius"],circle:["r"],arc:["r","stroke","start","sweep"],
    line:["x2","y2","stroke"],hand:["length","angle","stroke","tail"],
    ticks:["r","length","stroke","start","sweep"],bar:["w","h","value","max","radius"],
    text:["size","width"],image:["scale"],weather:["scale"],pet:["scale"]
  };
  const extra={ticks:["count"],text:["font","align","text"],image:["source"]};
  const defaults={x:233,y:233,when:1,opacity:100,radius:0,start:0,sweep:360,tail:0,stroke:2,max:100,size:24,width:400,scale:1};
  const pick=(a,v,k)=>{if(!a.includes(v))fail(k,"tria "+a.join(", "));return a.indexOf(v)};
  function checksum(bytes){
    let h=-1;
    for(const n of bytes){h^=n;for(let i=0;i<8;i++)h=(h>>>1)^((h&1)?0xedb88320:0)}
    return ((~h)>>>0).toString(16).padStart(8,"0");
  }
  function packed(b){return b?.length>=4&&b[0]===77&&b[1]===73&&b[2]===67&&b[3]===50}
  function info(bytes){
    if(!packed(bytes)||bytes.length>maxBytes||bytes.length<24||bytes[4]>1||bytes[5]>1||bytes[8]>4)fail("MICA2","capçalera incorrecta");
    let pos=17;
    const take=()=>{
      const n=bytes[pos++];
      if(!n||pos+n>bytes.length)fail("MICA2","capçalera truncada");
      pos+=n;return decoder.decode(bytes.subarray(pos-n,pos));
    };
    const id=identifier(take(),"id",12),title=label(take(),22,"title"),subtitle=label(take(),30,"subtitle");
    const revision=bytes[6]+bytes[7]*256;
    const icon=Array.from(bytes.subarray(9,17),n=>n.toString(16).padStart(2,"0")).join("");
    if(!revision||["casa","tasques","pomodoro"].includes(id)||/^0+$/.test(icon))fail("MICA2","nom, versió o icona incorrectes");
    return {id,title,subtitle,revision,icon,tint:bytes[8],kind:bytes[4]?"app":"face",seconds:!!bytes[5],size:bytes.length,crc:checksum(bytes),bytes};
  }
  function compile(source){
    const root=typeof source==="string"?read(source):source;
    if(root?.format!=="MICA2")fail("format","cal MICA2");
    const isFace=pick(["face","app"],root.kind,"kind")===0;
    object(root,"MICA2",["$schema","format","kind","id","title","subtitle","version","icon","tint","palette","styles","images","refresh",
      ...(isFace?["layers","ambient","taps"]:["vars","screens"])]);
    if(own(root,"$schema")&&(typeof root.$schema!=="string"||root.$schema.length>512))fail("$schema","ruta de l’esquema no vàlida");
    const take=(obj,k,fallback)=>own(obj,k)?obj[k]:fallback;
    const data=[],warnings=[],usage=new Set();
    function u8(n){data.push(n&255);if(data.length>maxBytes)fail("MICA2","el paquet compilat supera els 12 KiB")}
    const u16=n=>{u8(n);u8(n>>>8)},u32=n=>{u16(n);u16(n>>>16)};
    const string=s=>{const b=utf8.encode(s);u8(b.length);for(const n of b)u8(n)};
    const ident=identifier(root.id,"id",12);
    if(["casa","tasques","pomodoro"].includes(ident))fail("id",ident+" està reservat");
    const seconds=pick(["minute","second"],take(root,"refresh","minute"),"refresh");
    for(const n of [77,73,67,50,+!isFace,seconds])u8(n);
    u16(integer(root.version,1,65535,"version"));u8(integer(take(root,"tint",0),0,4,"tint"));
    const icon=take(root,"icon",isFace?"3c42899181423c00":"7e425a5a42427e00");
    if(typeof icon!=="string"||!/^[0-9a-f]{16}$/i.test(icon)||/^0+$/.test(icon))fail("icon","cal una icona de 8 × 8 en 16 dígits hexadecimals");
    for(let i=0;i<16;i+=2)u8(parseInt(icon.slice(i,i+2),16));
    string(ident);string(label(root.title,22,"title"));string(label(root.subtitle,30,"subtitle"));
    const palette=new Map(),assets=new Map(),vars=new Map(),styles=new Map(),pages=new Map();
    function rgb(v,k){
      if(typeof v!=="string"||!/^#[\da-f]{6}$/i.test(v))fail(k,"utilitza #RRGGBB");
      return parseInt(v.slice(1),16);
    }
    function color(v,k,accent=true){
      if(accent&&v==="accent")return 0x1000000;
      return palette.has(v)?palette.get(v):rgb(v,k);
    }
    for(const [key,value] of dictionary(take(root,"palette",{}),"palette",32)){
      if(key==="accent")fail("palette","accent és el color del sistema");
      palette.set(key,rgb(value,"palette."+key));
    }
    const names=dictionary(take(root,"vars",{}),"vars",8);
    u8(names.length);
    for(const [key,value] of names){
      if(inputs.includes(key)||own(functions,key)||words.includes(key))fail("vars."+key,"nom reservat");
      vars.set(key,vars.size);
      u16(integer(value,0,65535,"vars."+key));
    }
    const pictures=dictionary(take(root,"images",{}),"images",8);
    u8(pictures.length);
    for(const [key,image] of pictures){
      const k="images."+key;
      object(image,k,["colors","rows"]);
      const rows=array(image.rows,1,128,k+".rows"),colors=array(image.colors,1,15,k+".colors");
      const w=integer(rows[0]?.length,1,128,k+".rows[0]");
      assets.set(key,assets.size);u8(w);u8(rows.length);u8(colors.length);
      colors.forEach((v,i)=>u32(color(v,k+".colors["+i+"]",false)));
      rows.forEach((row,i)=>{
        if(typeof row!=="string"||row.length!==w||!/^[.0-9a-f]+$/i.test(row))fail(k+".rows["+i+"]","amplada o píxels incorrectes");
        const pixel=j=>{
          const n=!row[j]||row[j]==="."?0:parseInt(row[j],16);
          if(n>colors.length)fail(k+".rows["+i+"]","falta el color "+row[j]);
          return n;
        };
        for(let x=0;x<w;x+=2)u8((pixel(x)<<4)|pixel(x+1));
      });
    }
    let ambient=false,operations=0,allLayers=0,allTargets=0,clock=false;
    // Check every declaration, including unused styles. Their values are
    // folded into layers on use, never shipped as a separate dictionary.
    for(const [key,style] of dictionary(take(root,"styles",{}),"styles",32)){
      object(style,"styles."+key,["fill","opacity","font","size","width","align","stroke","radius","scale"]);
      for(const [prop,value] of Object.entries(style)){
        const at="styles."+key+"."+prop;
        if(prop==="fill")color(value,at);
        else if(prop==="font")pick(fonts,value,at);
        else if(prop==="align")pick(alignments,value,at);
        else {
          if(typeof value==="number"&&(value<0||prop==="opacity"&&value>100))fail(at,"valor fora dels límits");
          const before=data.length;
          expression(value,at);
          data.length=before;
        }
      }
      styles.set(key,style);
    }
    operations=0;usage.clear();clock=false;
    function expression(value,k){
      if(typeof value!=="number"&&typeof value!=="string")fail(k,"falta un nombre o una expressió");
      const code=String(value).trim();
      if(!code||code.length>160)fail(k,"expressió buida o massa llarga");
      const pattern=/\s*(\d+(?:\.\d{1,3})?|[a-z][a-z0-9_]*|<=|>=|==|!=|&&|\|\||[-+*/%(),!<>])/y;
      const tokens=[];
      while(pattern.lastIndex<code.length){
        const m=pattern.exec(code);
        if(!m||tokens.length>=80)fail(k,"expressió incorrecta · "+code);
        tokens.push(m[1]);
      }
      const offset=data.length;u8(0);
      let i=0,depth=0,steps=0;
      function emit(tag,arity=0){
        if(depth<arity||depth-arity>=12||++steps>40)fail(k,"simplifica l’expressió");
        depth=depth+1-arity;u8(tag);
      }
      function need(token){if(tokens[i++]!==token)fail(k,"s’esperava «"+token+"»")}
      function parse(low){
        const t=tokens[i++];
        if(t==="("){parse(1);need(")")}
        else if(t==="-"||t==="!"){parse(7);emit(t==="-"?77:78,1)}
        else if(t&&/^\d/.test(t)){
          const n=Number(t);
          if(n>1000000)fail(k,"nombre superior a 1.000.000");
          if(Number.isInteger(n)&&n<=255){emit(0);u8(n)}
          else if(Number.isInteger(n)&&n<=65535){emit(1);u16(n)}
          else {emit(2);u32(Math.round(n*1000))}
        }else if(own(functions,t)){
          need("(");
          for(let j=0;j<functions[t];j++){if(j)need(",");parse(1)}
          need(")");emit(64+ops.indexOf(t),functions[t]);
        }else if(vars.has(t))emit(48+vars.get(t));
        else if(inputs.includes(t)){
          if(["elapsed","left"].includes(t)&&isFace)fail(k,"els temps de pantalla només són per a apps");
          if(["second","elapsed","left"].includes(t)&&(!seconds||ambient))fail(k,"els segons demanen refresh «second» i la pantalla activa");
          if(["hour","hour24","minute"].includes(t))clock=true;
          usage.add(t);emit(16+inputs.indexOf(t));
        }else fail(k,"valor desconegut · "+(t||"final d’expressió"));
        while(own(precedence,tokens[i])&&precedence[tokens[i]]>=low){
          const op=tokens[i++];parse(precedence[op]+1);emit(64+ops.indexOf(op),2);
        }
      }
      parse(1);
      if(i!==tokens.length||depth!==1)fail(k,"expressió incorrecta · "+code);
      operations+=steps;data[offset]=data.length-offset-1;
    }
    function template(s,k,font){
      if(typeof s!=="string"||!s||s.length>256)fail(k,"text buit o massa llarg");
      const at=data.length;u8(0);
      let count=0,width=0;
      for(const token of s.split(/(\{[^{}]*\})/)){
        if(!token)continue;
        count++;
        if(token[0]==="{"&&token.endsWith("}")){
          const inner=token.slice(1,-1);
          if(words.includes(inner)){
            if(font>=2&&inner!=="time")fail(k,"aquesta font només admet nombres i l’hora");
            u8(1+words.indexOf(inner));usage.add(inner);
            if(inner==="time")clock=true;
            width+=[5,24,5,5,2][words.indexOf(inner)];
          }else{
            const [expr,fmt="int",...rest]=inner.split(":");
            if(rest.length)fail(k,"format incorrecte");
            u8(6+pick(formats,fmt,k));expression(expr,k);
            width+=fmt==="clock"?8:fmt.startsWith("fixed")?12:8;
          }
        }else{
          if(/[{}]/.test(token)||!glyphs.test(token)||(font>=2&&!/^[\d:. -]+$/.test(token)))fail(k,"revisa les claus i els caràcters de la font");
          width+=utf8.encode(token).length;
          if(width>80)fail(k,"màxim de 80 bytes un cop expandit");
          u8(0);string(token);
        }
      }
      if(!count||count>16||width>80)fail(k,"màxim de 16 fragments i 80 bytes un cop expandit");
      data[at]=count;
    }
    function layer(raw,k){
      object(raw,k);
      const kind=raw.type,index=pick(shapes,kind,k+".type");
      if(ambient&&![2,3,4,5,7].includes(index))fail(k,"en repòs es permeten arc, line, hand, ticks i text");
      if(own(raw,"style")&&!styles.has(raw.style))fail(k+".style","estil inexistent");
      const v={...styles.get(raw.style),...raw};
      object(v,k,["type","style","x","y","fill","opacity","when",...fields[kind],...(extra[kind]||[])]);
      u8(index);u32(color(take(v,"fill","#ffffff"),k+".fill"));
      for(const key of ["when","x","y","opacity",...fields[kind]]){
        const n=take(v,key,defaults[key]);
        if(typeof n==="number"){
          if(n<0&&!["x","y","x2","y2","when","start","angle","value"].includes(key))fail(k+"."+key,"no pot ser negatiu");
          if(key==="opacity"&&n>100||key==="sweep"&&n>360)fail(k+"."+key,"valor fora dels límits");
        }
        expression(n,k+"."+key);
      }
      if(kind==="ticks")u8(integer(v.count,1,ambient?12:60,k+".count"));
      if(kind==="text"){
        const font=pick(fonts,take(v,"font","sans"),k+".font");
        u8(font);u8(pick(alignments,take(v,"align","center"),k+".align"));
        template(v.text,k+".text",font);
      }
      if(kind==="image"){
        if(!assets.has(v.source))fail(k+".source","imatge inexistent");
        u8(assets.get(v.source));
      }
      if(kind==="weather")usage.add("weather");
      allLayers++;
    }
    function jump(id,k){
      if(!pages.has(id))fail(k,"pantalla inexistent · "+id);
      u8(pages.get(id));
    }
    function touch(t,k){
      object(t,k,["x","y","w","h","when","do"]);
      for(const name of ["x","y","w","h"])u16(integer(t[name],name==="x"||name==="y"?0:16,466,k+"."+name));
      expression(take(t,"when",1),k+".when");
      const list=array(t.do,1,isFace?1:12,k+".do");
      u8(list.length);allTargets++;
      list.forEach((op,i)=>{
        const id=k+".do["+i+"]";
        object(op,id);
        if(isFace){
          object(op,id,["open"]);
          const target=links.indexOf(op.open);
          if(target>=0){u8(4+target);return}
          if(typeof op.open!=="string"||!op.open.startsWith("app."))fail(id,"acció d’esfera desconeguda");
          const name=identifier(op.open.slice(4),id,12);
          if(name==="casa")fail(id,"utilitza home per a Casa");
          u8(10);string(name);return;
        }
        if(own(op,"set")||own(op,"roll")){
          const set=own(op,"set");
          object(op,id,set?["set","value"]:["roll","sides"]);
          const name=set?op.set:op.roll;
          if(!vars.has(name))fail(id,"variable no declarada");
          u8(set?0:1);u8(vars.get(name));
          if(set)expression(op.value,id+".value");
          else u16(integer(op.sides,1,65535,id+".sides"));
        }else{
          if(i!==list.length-1)fail(id,"el canvi de pantalla ha d’anar al final");
          if(own(op,"goto")){object(op,id,["goto"]);u8(2);jump(op.goto,id)}
          else if(op.exit===true){object(op,id,["exit"]);u8(3)}
          else fail(id,"acció d’app desconeguda");
        }
      });
    }
    const screens=isFace?[{layers:root.layers,taps:take(root,"taps",[])},...(own(root,"ambient")?[{layers:root.ambient}]:[])]:
      array(root.screens,1,8,"screens");
    if(!isFace)screens.forEach((s,i)=>{
      const k="screens["+i+"]";
      object(s,k,["id","layers","taps","after"]);
      if(pages.has(s.id))fail(k,"identificador de pantalla repetit");
      pages.set(identifier(s.id,k+".id"),i);
    });
    u8(screens.length);
    screens.forEach((page,i)=>{
      ambient=isFace&&i===1;
      const k=isFace?(ambient?"ambient":"esfera"):"screens["+i+"]";
      if(own(page,"after")){
        object(page.after,k+".after",["seconds","goto"]);
        u16(integer(page.after.seconds,1,3600,k+".after.seconds"));
        jump(page.after.goto,k+".after.goto");
      }else {u16(0);u8(0)}
      const layers=array(page.layers,1,ambient?10:48,k+".layers");
      u8(layers.length);clock=false;
      let ticks=0;
      layers.forEach((v,j)=>{layer(v,k+".layers["+j+"]");if(v.type==="ticks")ticks+=v.count});
      if(ticks>(ambient?12:120))fail(k,"massa marques de graduació");
      if(isFace&&!clock)warnings.push((ambient?"Repòs":"Esfera")+" · comprova que es pugui llegir l’hora");
      const buttons=array(take(page,"taps",[]),0,12,k+".taps");
      u8(buttons.length);
      buttons.forEach((t,j)=>touch(t,k+".taps["+j+"]"));
    });
    if(seconds&&!["elapsed","second","left"].some(s=>usage.has(s)))warnings.push("Pots fer servir refresh «minute»");
    if(isFace&&screens.length===1)warnings.push("En repòs s’utilitzarà el rellotge mínim del sistema");
    return {...info(Uint8Array.from(data)),warnings,operations,layers:allLayers,targets:allTargets,pages:screens.length,
      inputs:Array.from(usage),source:root};
  }
  return {compile,info,packed,read,maxBytes,maxSource};
})();
if(typeof module==="object"&&module.exports)module.exports=MicaDesign;
