// The same dashboard runs inside the local access point and Mica Web.
// Action handlers and live device state belong to each transport.
const MicaDesk=(()=>{
  const by=id=>document.getElementById(id);
  const el=(kind,cls,value)=>{
    const node=document.createElement(kind);
    if(cls)node.className=cls;
    if(value!=null)node.textContent=value;
    return node;
  };
  function icon(id){
    const ns="http://www.w3.org/2000/svg";
    const svg=document.createElementNS(ns,"svg"),use=document.createElementNS(ns,"use");
    use.setAttribute("href","#"+id);svg.append(use);svg.setAttribute("aria-hidden","true");return svg;
  }
  function button(title,act,cls="pk-primary"){
    const b=el("button",cls,title);
    b.type="button";b.onclick=act;return b;
  }
  function row(key,art,tone,title,detail,act){
    const b=button(null,act,"pk-row "+tone);
    b.dataset.action=key;
    const mark=el("span","pk-mark"),label=el("span","pk-label");
    mark.append(icon(art));label.append(el("b","",title),el("small","",detail));
    b.append(mark,label,icon("i-next"));return b;
  }
  const groups=[
    ["",["notifications","i-bell","sky","Notificacions del mòbil","Tria les aplicacions des de Pocket"]],
    ["Contingut",
      ["catalogue","pk-library","","Catàleg","Instal·la des de repositoris o fitxers"],
      ["workshop","pk-brush","lilac","Taller","Crea i edita mascotes, esferes i apps"]],
    ["Sistema",
      ["update","i-usb","peach","Actualització i formatatge","Actualitza micaOS i conserva les dades"],
      ["backup","pk-archive","sky","Còpies i restauració","Desa o recupera la configuració"],
      ["diagnosis","pk-health","","Diagnòstic","Consulta l’estat i exporta l’informe"]],
    ["Configura el rellotge",
      ["display","pk-moon","","Pantalla i repòs","Brillantor, volum i activació amb el canell"],
      ["lock","i-lock","sky","Bloqueig de pantalla","PIN, patró i temps de bloqueig"],
      ["appearance","i-watch","lilac","Esfera i aparença","Nom, color, personatge i idioma"],
      ["wifi","i-wifi","sky","Wi-Fi i punt d’accés","Xarxes i prioritat de connexió"],
      ["arrange","i-tiles","","Inici, ginys i menú","Ordena les pàgines i les dreceres"],
      ["apps","i-home","lilac","Apps del rellotge","Configura Casa, Tasques i els ginys"],
      ["alarm","pk-clock","peach","Hora i alarmes","Zona horària, alarma i so"],
      ["weather","i-sun","sky","Previsió del temps","Municipi i coordenades"],
      ["buttons","pk-power","peach","Botons i apagada","Personalitza el botó BOOT"]]
  ];
  function mount(act){
    const board=by("pkBoard"),rows=new Map();
    document.body.prepend(board.querySelector("svg.icons"));
    const quick=by("pkBelow"),other=by("pkSections");
    for(const [title,...items] of groups){
      const section=el("div","pk-group");
      if(title)section.append(el("h2","",title));
      for(const item of items){
        const b=row(...item,()=>act(item[0]));
        rows.set(item[0],b);section.append(b);
      }
      (title?other:quick).append(section);
    }
    const label=(key,detail)=>{rows.get(key).querySelector("small").textContent=detail};
    function state(mode,name,description,connected){
      by("pkName").textContent=name;
      by("pkLead").textContent=description;
      by("pkMode").textContent=mode;
      board.classList.toggle("pk-connected",!!connected);
    }
    function current(section){
      for(const b of by("pkNav").querySelectorAll("button")){
        if(b.dataset.tab===section)b.setAttribute("aria-current","page");
        else b.removeAttribute("aria-current");
      }
    }
    return {rows,label,state,current};
  }
  const sectionName={
    catalogue:"Catàleg",workshop:"Taller",arrange:"Inici, ginys i menú",apps:"Apps del rellotge",
    backup:"Còpies i restauració",update:"Actualització i formatatge",diagnosis:"Diagnòstic",
    notifications:"Notificacions del mòbil",display:"Pantalla i repòs",lock:"Bloqueig de pantalla",
    appearance:"Esfera i aparença",wifi:"Wi-Fi i punt d’accés",buttons:"Botons i apagada",
    weather:"Previsió del temps",alarm:"Hora i alarmes",notes:"Notes",agenda:"Agenda",voice:"Xat i assistent",
    settings:"Ajustos",profile:"Ajustos",system:"Sistema",studio:"Taller",menu:"Menú i gestos"
  };
  return {el,button,row,icon,mount,sectionName};
})();
