// Pocket, Mica Web and the access point share the same review and inventory.
if(service.catalogue){
$("browse").hidden=true;
if(!service.web)$("wifiTab").hidden=$("backupTab").hidden=true;
if(!service.web&&service.tab!=="store"){
  const creating=["pets","designs"].includes(service.tab);
  const configuring=["apps","menu","arrange"].includes(service.tab);
  const segment=root.querySelector(".seg");
  segment.hidden=!creating&&!configuring;
  for(const name of ["pets","designs","apps","menu","arrange"])
    $(name+"Tab").hidden=!((creating?["pets","designs"]:["apps","menu","arrange"]).includes(name));
  $("designsTab").textContent="Esferes i apps";
  $("designImport").textContent="Obre per editar";
  $("faceShelf").previousElementSibling.hidden=true;
  $("faceShelf").hidden=true;
  $("faceShelf").nextElementSibling.hidden=true;
}
// Reuse Studio's complete transfer, review and readback path.
// No repository strings enter markup, URLs in the WebView, or script sources.
  store=(function(){
    const studio=root.querySelector(".studio");
    const style=el("style","",/*STORE_CSS*/"");
    const panel=el("section");panel.id="store";
    const place=el("div","shopView"),message=el("p","shopMessage");
    message.setAttribute("role","status");message.hidden=true;
    const dummy=button("Catàleg","",()=>{});dummy.id="storeTab";dummy.hidden=true;
    studio.append(style,dummy,panel);panel.append(message,place);
    workshopTabs.push("store");
    const kinds={face:"Esferes",pet:"Mascotes",app:"Apps"};
    let kind="face",screen="browse",repo=null,sources=[],selection=null,query="",pendingURL="",previous=0;
    let saving=false,started=false,token=0,danger=null,waiting=null;
    const thumbs=new Map();
    const api=service.catalogue,client=service.web?.name||"Pocket";
    let fromShop=false;
    const activeScreen=()=>!removed&&active&&tab==="store";
    function tell(value,bad=false){
      message.hidden=!value;message.textContent=value||"";message.classList.toggle("problem",bad);
      if(value)message.scrollIntoView({block:"nearest"});
    }
    function action(name,handler,cls="",id=""){
      const b=button(name,cls,handler);if(id)b.id=id;
      return b;
    }
    function textButton(head,sub,handler,cls=""){
      const b=action("",handler,"shopRow "+cls);
      const body=el("div");body.append(el("b","",head),el("small","",sub));
      b.append(body,el("span","","›"));return b;
    }
    let origin="",originY=0;
    const leave=action("",()=>{
      if(busy||saving||!origin)return;
      const target=origin;
      changeTab(target);
      if(tab!==target)return;
      screen="browse";selection=null;danger=null;tell("");
      origin="";window.scrollTo(0,originY);
    },"link","shopLeave");
    leave.hidden=true;panel.prepend(leave);
    const browseApps=action("Obre el catàleg d’apps",()=>enter(),"ghost wide","browseApps");
    $("browse").before(browseApps);
    function enter(design=null){
      if(busy||saving||removed)return;
      origin=tab;originY=window.scrollY;
      leave.textContent=tab==="apps"?"‹  Torna a les apps":"‹  Torna al Taller";
      leave.hidden=false;
      kind=design?.kind||"app";query="";
      screen=design?"detail":"browse";selection=design?{...design,local:design.bytes,creation:true}:null;
      changeTab("store");window.scrollTo(0,0);
    }
    const back=action("‹  Torna al catàleg",()=>{
      if(busy||matching||painting)return;
      fromShop=false;
      changeTab("store");render();window.scrollTo(0,0);
    },"link","backToPets");
    $("pets").prepend(back);
    function header(title,back,extra){
      const line=el("div","shopTop");
      if(back){
        const b=action("‹",back,"shopBack","shopBack");b.setAttribute("aria-label","Torna");
        line.append(b);
      }
      line.append(el("h2","",title));if(extra)line.append(extra);place.append(line);
    }
    function navigate(dest,entry=null){
      if(saving||busy)return;
      if(dest==="detail")previous=window.scrollY;
      const resume=screen==="detail"&&dest==="browse";
      screen=dest;selection=entry;danger=null;tell("");report("");render();
      window.scrollTo(0,resume?previous:0);
    }
    async function operate(doing,fn){
      if(saving||busy||!activeScreen())return;
      saving=true;place.inert=true;tell(doing);
      try{await fn()}
      catch(e){if(!removed)tell(e.message||"Torna-ho a provar.",true)}
      finally{saving=false;place.inert=false}
    }
    const match=(a,b)=>a.kind===b.kind&&a.crc===b.crc&&a.title===b.title&&a.size===b.size&&(a.kind==="pet"||a.id===b.id);
    function installed(item){
      if(!device?.ready)return null;
      if(item.kind==="pet")return watchPet();
      return (item.kind==="face"?device.faces:device.items).find(x=>x.id===item.id);
    }
    function state(item){
      const target=installed(item);
      const same=target&&target.crc===item.crc&&target.size===item.size&&target.title===item.title;
      const face=item.kind==="face",pet=item.kind==="pet";
      if(same){
        if(face&&!target.active)return {target,same,label:"Activa",badge:"Instal·lada"};
        return {target,same,disabled:true,label:pet?"Ja viu a la Mica":face?"Esfera activa":"Instal·lada",badge:face?"Activa":pet?"A la Mica":"Instal·lada"};
      }
      if(!pet&&target&&target.revision>=item.revision)
        return {target,disabled:true,label:target.revision===item.revision?"Mateixa versió, contingut diferent":"Versió més nova al rellotge"};
      if(!target&&(face?device?.faces.length>=4:!pet&&device?.items.length>=8))
        return {disabled:true,full:true,label:"Allibera una plaça"};
      if(item.kind==="app"&&["pomodoro","tasques"].includes(item.id)&&/^0\.9\.0-rc(?:\d|1[0-2])$/.test(pairedVersion))
        return {disabled:true,label:"Cal micaOS RC13"};
      return {target,label:pet?(target?"Substitueix la mascota":"Adopta"):target?"Actualitza":face?"Instal·la i activa":"Instal·la",
        badge:(!pet&&target)?"Actualització":""};
    }
    async function showThumb(box,item,run){
      const digest=item.preview;
      if(!digest||digest==="-"||!repo)return;
      const key=repo.url+"#"+digest;
      const url=repo.url;
      if(!thumbs.has(key)){
        // A single outstanding preview avoids queueing an entire external repository.
        if(waiting)await waiting;
        if(!activeScreen()||run!==token||!box.isConnected)return;
        if(!thumbs.has(key)){
          waiting=api("preview",{url,digest}).then(data=>{
            if(thumbs.size>=32)thumbs.delete(thumbs.keys().next().value);
            const type=service.web&&data.startsWith("UklGR")?"webp":"png";
            thumbs.set(key,"data:image/"+type+";base64,"+data);
          }).catch(()=>{}).finally(()=>{waiting=null});
          await waiting;
        }
      }
      if(!activeScreen()||run!==token||!box.isConnected||!thumbs.has(key))return;
      const img=el("img");img.alt="";img.src=thumbs.get(key);
      try{await img.decode()}catch{return}
      if(run===token&&box.isConnected)box.replaceChildren(img);
    }
    let queue=[];
    async function drain(run){
      while(run===token&&queue.length&&activeScreen()){
        const [box,item]=queue.shift();await showThumb(box,item,run);
      }
    }
    function art(item){
      const box=el("div","shopArt "+item.kind);
      box.setAttribute("aria-hidden","true");box.style.setProperty("--accent",accents[item.tint]||accents[0]);
      if(item.thumbnail)box.append(item.thumbnail);
      else if(item.kind==="pet"&&item.local){
        const preview=el("canvas");
        preview.width=144;preview.height=156;drawPose(preview,item.local,0);box.append(preview);
      }
      else if(item.icon&&item.icon!=="-"&&(item.kind==="app"||item.local))box.append(tile(item));
      else box.append(el("span","",item.kind==="face"?"◷":item.kind==="pet"?"✦":"▦"));
      if(item.preview&&item.preview!=="-")queue.push([box,item]);
      return box;
    }
    function renderDesign(item){
      if(!designGuest||!MicaDesign.packed(item.local)||item.thumbnail)return;
      const picture=el("canvas","shopDesign");
      picture.width=picture.height=466;
      previewLoad(item);previewDraw(picture,0,true);item.thumbnail=picture;
    }
    function connectButton(){
      return action(online?"Actualitza l’enllaç":"Connecta per Bluetooth",()=>online?transact("?"):api("connect").catch(e=>tell(e.message,true)),"primary wide","shopConnect");
    }
    // Keep the picker outside the inventory view. A connection change may
    // refresh the view while DocumentsUI is open.
    const picker=el("input");
    picker.id="shopFile";picker.type="file";picker.hidden=true;
    picker.setAttribute("aria-label","Tria un paquet local");panel.append(picker);
    picker.onchange=async()=>{
      const file=picker.files[0];picker.value="";
      if(!file||saving||busy||!activeScreen())return;
      let item,valid=false;
      await operate("Llegint el fitxer…",async()=>{
        if(!file.size||file.size>20*1024*1024)throw Error("Tria una app o una esfera de fins a 64 KiB, una mascota de fins a 768 KiB o un full de fins a 20 MiB.");
        const data=new Uint8Array(await file.arrayBuffer());
        if(dimensions(data).length||data[0]===77&&data[1]===80){
          const sheet=!!dimensions(data).length;
          const bytes=sheet?await fromAtlas(data,false,$("importStyle").value==="smooth"?12:3):data;
          const info=mpxInfo(bytes);
          const stem=trimName(file.name.replace(/\.[^.]+$/,""));
          const title=sheet&&label(stem,24)&&!/chatgpt/i.test(stem)?stem:info.name;
          const local=title===info.name?bytes:named(bytes,title,info.nature);
          item={title,kind:"pet",tint:0,subtitle:info.count+" fotogrames",size:local.length,crc:crc(local),local};
          if(sheet)item.sheet={source:data};
        }else{
          if(data.length>MicaDesign.maxSource)throw Error("L’app o l’esfera pot ocupar fins a 64 KiB.");
          const source=MicaDesign.packed(data)?null:text.decode(data);
          const info=source===null?MicaDesign.info(data):source.trimStart().startsWith("{")?
            MicaDesign.compile(source):parseApp(data);
          item={...info,kind:info.kind||"app",local:info.bytes};
        }
        validate(item,item.local);renderDesign(item);valid=true;
      });
      if(valid&&activeScreen()&&!busy){kind=item.kind;query="";navigate("detail",item)}
    };
    function browse(){
      const top=el("div","shopLinks");
      const choose=action("Repositoris",()=>navigate("repos"),"link","shopRepos");
      choose.prepend(el("span","plus","＋"));
      const here=action("Instal·lats",()=>navigate("installed"),"ghost","shopInstalled");
      top.append(choose,here);place.append(top);
      const local=textButton("Instal·la des d’un fitxer",service.web?"Apps, esferes i mascotes del dispositiu":"Apps, esferes i mascotes del mòbil",()=>picker.click());
      local.id="shopLocal";place.append(local);
      if(!repo){place.append(el("p","tip","Obrint el catàleg…"));return;}
      const tabs=el("div","shopTabs");tabs.setAttribute("role","group");tabs.setAttribute("aria-label","Tipus de contingut");
      for(const [code,name] of Object.entries(kinds)){
        const b=action(name,()=>{kind=code;query="";tell("");render()},"","shop-"+code);
        b.setAttribute("aria-pressed",String(code===kind));tabs.append(b);
      }
      const source=el("div","shopLine");
      const pick=action(repo.name+" ⌄",()=>navigate("repos"),"link","shopSource");
      pick.setAttribute("aria-label","Tria el repositori · "+repo.name);
      source.append(pick,el("small","",repo.builtin?(service.web?"Inclòs":"Inclòs a Pocket"):new URL(repo.url).host));
      place.append(tabs,source);
      if(kind==="pet"&&!origin){
        const local=textButton("Importa de ChatGPT Pets","PNG o WebP · Tria el full d’animacions",()=>{
          if(busy||saving)return;
          fromShop=true;changeTab("pets");
          if(tab!=="pets")return;
          editView("file");window.scrollTo(0,0);
          $("petSheetFile").click();
        });
        local.id="shopImportPet";
        place.append(local);
      }
      const results=el("div","shopGrid");results.id="shopGrid";
      if(repo.items.filter(x=>x.kind===kind).length>5){
        const input=el("input");input.type="search";input.id="shopSearch";input.placeholder="Cerca "+kinds[kind].toLowerCase();
        input.setAttribute("aria-label",input.placeholder);input.value=query;
        input.oninput=()=>{query=input.value;results.replaceChildren();queue=[];++token;fill();drain(token)};
        place.append(input);
      }
      function fill(){
        const norm=s=>s.toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g,"");
        for(const item of repo.items){
          if(item.kind!==kind||!norm(item.title+" "+item.subtitle).includes(norm(query.trim())))continue;
          const card=action("",()=>navigate("detail",item),"shopCard");
          card.dataset.item=item.id;card.setAttribute("aria-label",item.title);
          const badge=state(item).badge;
          const text=el("div","shopCopy");
          text.append(el("b","",item.title),el("small",badge?"on":"",badge||(kind==="app"?item.subtitle:format(item.size))));
          card.append(art(item),text);results.append(card);
        }
        if(!results.children.length)results.append(el("p","shopEmpty",query?"No hi ha cap coincidència.":"Aquest repositori no té "+kinds[kind].toLowerCase()+"."));
      }
      fill();place.append(results);
      if(!online)place.append(el("p","tip","Pots explorar el catàleg sense connexió. Per instal·lar, connecta la Mica per Bluetooth."));
    }
    function confirmRemoval(item){
      const why=item.slot===8?"La Mica recuperarà el personatge original.":item.slot>=10?
        "L’esfera deixarà d’estar disponible a l’inici.":"S’esborraran l’app i les seves dades del rellotge.";
      const note=el("div","shopConfirm");
      note.append(el("b","","Desinstal·la "+item.title+"?"),el("p","",why+" Confirma-ho al rellotge."));
      const actions=el("div","shopLine");
      actions.append(action("Cancel·la",()=>{danger=null;render()},"link","keepInstalled"),
        action("Desinstal·la",()=>{danger=null;discard(item)},"danger","confirmRemove"));
      note.append(actions);return note;
    }
    function remove(item){
      const b=action("Desinstal·la",()=>{danger=item;render();$("confirmRemove")?.scrollIntoView({block:"center"})},"danger");
      b.dataset.remove=String(item.slot);b.setAttribute("aria-label","Desinstal·la · "+item.title);return b;
    }
    function onWatch(){
      header("Instal·lats",()=>navigate("browse"),action("Actualitza",()=>transact("?"),"link","shopSync"));
      $("shopSync").disabled=!online;
      if(!device?.ready){
        place.append(el("p","tip","Desbloqueja la Mica i connecta-la per Bluetooth per veure què hi tens instal·lat."),connectButton());return;
      }
      for(const [k,rows,max] of [["face",device.faces,4],["pet",device.pets.filter(Boolean),device.pets.length],["app",device.items,8]]){
        const line=el("div","shopLine");line.append(el("h3","",kinds[k]),el("span","code",rows.length+" / "+max));place.append(line);
        if(!rows.length)place.append(el("p","tip",k==="pet"?"Personatge de fàbrica.":"Cap instal·lació pròpia."));
        for(const original of rows){
          const item={kind:k,...original},listed=repo?.items.find(i=>match(i,item));
          const card=el("div","shopLocal"),info=el("div","shopInfo"),words=el("div");
          words.append(el("b","",item.title),el("small","",format(item.size)+(item.active?" · Activa":k==="pet"?" · "+profileLabel(petSlots.indexOf(item.slot)):"")));
          info.append(art(listed||item),words);
          const actions=el("div","shopLine");
          if(k==="face"&&!item.active)actions.append(action("Activa",()=>transact("S",hex(item.slot,1)+item.crc),"ghost"));
          actions.append(remove(item));card.append(info,actions);
          if(danger&&danger.slot===item.slot&&danger.crc===item.crc)card.append(confirmRemoval(item));
          place.append(card);
        }
      }
      if(device.damage){
        place.append(el("h3","","Fitxers malmesos"));
        for(let i=0;i<16;i++)if(i!==9&&(device.damage&(1<<i))){
          const item={slot:i,crc:"00000000",title:(i<8?"App "+(i+1):petSlots.includes(i)?"Mascota "+(petSlots.indexOf(i)+1):"Esfera "+(i-9))};
          const line=el("div","shopLine");line.append(el("b","",item.title),remove(item));place.append(line);
          if(danger?.slot===i)place.append(confirmRemoval(item));
        }
      }
      place.append(el("p","tip","Les opcions de fàbrica es conserven. Desinstal·lar no elimina cap repositori."));
    }
    function validate(item,bytes){
      const mismatch=()=>Error("El paquet no coincideix amb la fitxa. Actualitza el repositori.");
      if(bytes.length!==item.size||crc(bytes)!==item.crc)throw mismatch();
      if(item.kind==="pet"){if(mpxInfo(bytes).name!==item.title)throw mismatch();return;}
      const info=item.kind==="face"?MicaDesign.info(bytes):parseApp(bytes);
      if((item.kind==="face"&&info.kind!=="face")||info.id!==item.id||info.revision!==item.revision||
         info.title!==item.title||info.tint!==item.tint||info.subtitle!==item.subtitle)throw mismatch();
    }
    function install(item){
      if(!device?.ready||busy||!online||saving)return;
      const status=state(item);
      if(status.disabled)return;
      if(status.same)return transact("S",hex(status.target.slot,1)+status.target.crc);
      const owner=device;
      operate("Comprovant el paquet…",async()=>{
        const bytes=item.local||decode(await api("read",{url:repo.url,digest:item.digest}));
        validate(item,bytes);
        if(!activeScreen()||busy||!online||device!==owner||selection!==item)
          throw Error("L’enllaç ha canviat. Comprova la Mica i torna-hi.");
        tell("");await transact({app:"A",face:"F",pet:petOps[petProfile]}[item.kind],"",bytes);
      });
    }
    function detail(){
      const item=selection,stateNow=state(item);
      if(item.creation)renderDesign(item);
      header(kinds[kind],()=>navigate("browse"),action("Instal·lats",()=>navigate("installed"),"link"));
      const focus=el("div","shopFocus");
      focus.append(art(item),el("h2","",item.title),el("p","",item.subtitle));
      focus.append(el("small","",(item.revision?"v"+item.revision+"  ·  ":"")+format(item.size)+"  ·  "+(item.creation?"Taller":item.local?"Fitxer local":repo.name)));
      place.append(focus);
      if(item.kind==="pet"&&item.local){
        const smooth=detailed(item.local);
        if(item.sheet){
          const toggle=action(smooth?"Veure en píxel":"Veure en suau",()=>operate("Preparant la mascota…",async()=>{
            const sheet=item.sheet;
            const bytes=sheet[smooth?"pixel":"smooth"]||named(await fromAtlas(sheet.source,false,smooth?3:12),item.title,"0");
            if(!activeScreen()||selection!==item)return;
            sheet[smooth?"smooth":"pixel"]=item.local;sheet.source=null;
            Object.assign(item,{local:bytes,crc:crc(bytes),size:bytes.length});
            tell("");render();
          }),"ghost wide","shopPetStyle");
          place.append(toggle);
        }
        place.append(el("p","tip",smooth?
          "Suau · Més detall. L’enviament triga més i cal la beta 10 o posterior al rellotge.":
          "Píxel · Ocupa menys i s’envia més de pressa."));
      }
      if(item.creation){
        place.append(el("p","tip","Pots tornar al Taller per continuar editant el projecte."));
      }else if(item.local){
        place.append(el("p","tip","Fitxer local · "+item.crc+". Instal·la’l només si en coneixes l’origen."));
        place.append(action("Tria un altre fitxer",()=>picker.click(),"link","shopOther"));
      }else if(!repo.builtin)place.append(el("p","tip","Origen extern · "+new URL(repo.url).host));
      if(!device?.ready){
        place.append(connectButton(),el("p","tip","Per enviar aquest paquet, connecta la Mica i desbloqueja-la."));
        return;
      }
      if(item.kind==="pet"){
        const targets=el("div","petTarget");
        renderPetTargets(targets,render);place.append(targets);
        if(petProfile>=device.pets.length)return;
      }
      if(stateNow.full){
        place.append(action("Allibera una plaça",()=>navigate("installed"),"primary wide","shopFull"));
      }else{
        const run=action(stateNow.label,()=>install(item),"primary wide","shopInstall");
        run.disabled=!!stateNow.disabled;place.append(run);
        if(!run.disabled){
          const warning=kind==="pet"&&stateNow.target?"Substituirà la mascota actual. ":
            kind==="app"&&stateNow.target?"En actualitzar es reiniciaran les dades de l’app. ":"";
          place.append(el("p","tip",warning+"Confirma el codi "+item.crc+" a la Mica."));
        }
        if(stateNow.same)place.append(remove(stateNow.target));
        if(danger&&danger===stateNow.target)place.append(confirmRemoval(danger));
      }
    }
    async function openRepo(url,initial=false){
      const fresh=await api("open",url?{url}:{});
      if(initial){
        if(removed)return;
        repo=fresh;
        if(activeScreen())render();
        return;
      }
      if(!activeScreen())return;
      repo=fresh;selection=null;query="";screen="browse";kind=["face","pet","app"].find(k=>fresh.items.some(x=>x.kind===k));
      render();window.scrollTo(0,0);tell("");
    }
    function repos(){
      header("Repositoris",()=>navigate("browse"));
      const form=el("div","shopLocal");
      const field=el("input");field.id="repoUrl";field.type="url";field.placeholder="https://…/index.micarepo";
      field.autocomplete="off";field.spellcheck=false;field.maxLength=192;
      const name=el("label","","Afegeix un repositori per URL");name.htmlFor=field.id;
      const add=action("Afegeix",()=>operate("Llegint l’índex…",async()=>{
        const fresh=await api("add",{url:field.value.trim()});
        pendingURL="";sources=await api("list");await openRepo(fresh.url);tell("Repositori afegit · "+fresh.name);
      }),"primary wide","repoAdd");
      field.value=pendingURL;add.disabled=!pendingURL.trim();
      field.oninput=()=>{pendingURL=field.value;add.disabled=!pendingURL.trim()};
      field.onkeydown=e=>{if(e.key==="Enter"&&!add.disabled)add.click()};
      if(service.web?.offline){
        const title=el("input");title.id="repoName";title.maxLength=36;
        title.autocomplete="off";title.placeholder="Nom del repositori";
        const caption=el("label","","Nom al rellotge");caption.htmlFor=title.id;
        add.textContent="Envia l’adreça a la Mica";
        add.onclick=()=>{
          if(!device?.ready||!online||busy||saving){tell("Connecta la Mica per enviar-li l’adreça.",true);return}
          try{
            const url=MicaRepositories.address(field.value),alias=title.value.trim();
            if(!MicaRepositories.valid(alias,36))throw Error("Tria un nom curt per al repositori.");
            transact("R","",enc.encode("R1|"+alias+"|"+url));
          }catch(e){tell(e.message,true)}
        };
        field.onkeydown=e=>{if(e.key==="Enter"&&!add.disabled)add.click()};
        form.append(name,field,caption,title,add,el("small","",
          "La Mica llegirà el repositori quan obris Apps → Catàleg amb connexió a internet. Confirma l’adreça al canell. El catàleg inclòs funciona sense internet."));
        if(service.web.virtual||service.pets?.wired)form.replaceChildren(el("p","tip","Connecta una Mica per Bluetooth per afegir-hi un repositori per URL. També pots instal·lar des d’un fitxer."));
      }else{
        form.append(name,field,add,el("small","","Només HTTPS. El servidor veu les peticions d’índex, miniatures i paquets. Afegeix només fonts de confiança."));
        if(service.web)form.append(el("small","","El navegador conserva les fonts afegides durant aquesta sessió. Per desar-ne una al rellotge, envia-li l’adreça per Bluetooth."));
      }
      place.append(form);
      for(const source of sources){
        const {url,builtin}=source;
        const box=el("div","shopLocal");
        const pick=textButton(source.name,(builtin?"Inclòs · ":"Extern · ")+source.count+" elements",
          ()=>operate("Obrint…",()=>openRepo(url)));
        pick.dataset.repo=url;
        box.append(pick,el("small","shopUrl",url));
        const tools=el("div","shopLine");
        tools.append(action("Actualitza",()=>operate("Actualitzant…",async()=>{
          const fresh=await api("refresh",{url});sources=await api("list");
          if(repo?.url===url){
            repo=fresh;query="";
            if(!repo.items.some(i=>i.kind===kind))kind=repo.items[0].kind;
          }
          render();tell("Índex actualitzat · "+fresh.items.length+" elements.");
        }),"ghost"));
        tools.append(action(builtin?"Còpia inclosa":"Treu de "+client,()=>{danger=source;render();$("repoDelete").scrollIntoView({block:"nearest"})},builtin?"link":"danger"));
        if(!service.web?.offline)box.append(tools);
        if(!builtin&&device?.ready&&!service.web?.virtual&&!(service.web&&service.pets?.wired)){
          box.append(action("Envia l’adreça a la Mica",()=>transact("R","",enc.encode("R1|"+source.name+"|"+url)),"ghost wide"),
             el("small","","Confirma l’adreça al rellotge per consultar el repositori sense mòbil."));
        }
        if(danger===source){
          const note=el("div","shopConfirm");
          note.append(el("p","",builtin?"Torna al catàleg inclòs?":"Vols treure aquesta font de "+client+"? El contingut instal·lat i els repositoris de la Mica es conserven."));
          const buttons=el("div","shopLine");
          buttons.append(action("Cancel·la",()=>{danger=null;render()},"link"),
            action(builtin?"Restaura":"Treu",()=>operate("Desant…",async()=>{
              sources=await api(builtin?"reset":"remove",{url});
              if(repo?.url===url){repo=await api("open");kind="face";query="";}
              danger=null;render();tell(builtin?"Catàleg restaurat.":"Repositori retirat de "+client+".");
            }),"danger","repoDelete"));
          note.append(buttons);box.append(note);
        }
        place.append(box);
      }
    }
    function render(){
      if(removed)return;
      queue=[];++token;place.replaceChildren();
      if(screen==="repos")repos();
      else if(screen==="installed")onWatch();
      else if(screen==="detail")detail();
      else browse();
      drain(token);
    }
    let shopping=false;
    async function refresh(){
      if(service.web){
        if(tab!=="pets")fromShop=false;
        const visible=["pets","designs"].includes(tab)?["pets","designs"]:
          ["apps","menu","arrange"].includes(tab)?["apps","menu","arrange"]:[];
        root.querySelector(".seg").hidden=!visible.length;
        for(const name of workshopTabs)$(name+"Tab").hidden=!visible.includes(name);
        $("designsTab").textContent="Esferes i apps";
        $("designImport").textContent="Obre per editar";
        service.web.section(tab);
      }
      const inside=tab==="store"||(service.web?fromShop:service.tab==="store");
      if(inside!==shopping){
        shopping=inside;studio.classList.toggle("shopping",inside);
        if(service.tab!=="store")api("section",{catalogue:inside}).catch(()=>{});
      }
      back.hidden=!inside;
      if(!activeScreen()){
        if(service.web&&!inside){
          ++token;queue=[];place.replaceChildren();danger=null;
          origin="";leave.hidden=true;selection=null;screen="browse";
        }
        return;
      }
      danger=null;
      if(started){render();return;}
      started=true;
      render();
      try{
        sources=await api("list");await openRepo(null,true);
      }catch(e){started=false;tell(e.message,true)}
    }
    function openList(){
      if(removed||busy||saving||tab!=="store")return;
      origin="";leave.hidden=true;query="";danger=null;selection=null;
      screen="browse";tell("");render();
    }
    return {refresh,enter,openList};
  })();
}
