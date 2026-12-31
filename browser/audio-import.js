// A file from the AP, USB or a permissioned GATT transfer can use the same
// transcript editor. This single, ephemeral workspace is never a profile field.
const audioImport=(()=>{
  let entry=null,url="",revision=0;
  const kindNames=["Nota de veu","Reunió","Idea","Somni","Estèreo"];
  const dirty=()=>!!(entry?.textDirty||entry?.summaryDirty);
  const title=meta=>kindNames[meta.kind]||"Nota de veu";
  const label=meta=>"R"+String(meta.id).padStart(3,"0");
  const clear=()=>{
    ++revision;entry=null;hide();
    show("fileAgain",false);$("noteSource").value="";
    feedback("fileStatus");
  };
  function hide(){
    const audio=$("filePlayer");audio.pause();
    if(url){audio.removeAttribute("src");audio.load();URL.revokeObjectURL(url);url=""}
    $("fileLabel").textContent="";show("fileReview",false);
  }
  function reveal(){
    if(!entry||document.hidden||notes.busy()||g.state()&(4096|(1<<19))||btBusy())return;
    showTab("paper");
    if(tab==="paper")paper.open(0,entry);
  }
  function display(){
    if(!entry)return;
    const audio=$("filePlayer");
    url=URL.createObjectURL(entry.wav);audio.src=url;
    $("fileLabel").textContent=entry.name;
    show("fileReview",true);show("fileMarks",!!entry.marks.length);
    show("fileOriginal",!!entry.watch);
    $("paperTag").textContent=entry.watch?"Canell · "+label(entry):"Fitxer · "+entry.ext.toUpperCase();
    $("paperTitle").textContent=title(entry);
  }
  function replace(){
    return !dirty()||confirm("Obrir un altre àudio esborrarà el text i el resum de l’última importació. Vols continuar?");
  }
  function download(csv){
    if(!entry?.watch||g.state()&4096)return;
    const blob=csv?new Blob(["marca,mil·lisegons\n",entry.marks.map((ms,i)=>(i+1)+","+ms+"\n").join("")],{type:"text/csv;charset=utf-8"}):entry.wav;
    const link=document.createElement("a"),source=URL.createObjectURL(blob);
    link.href=source;link.download="Mica-"+label(entry)+(csv?"-marques.csv":"."+entry.ext);
    link.click();setTimeout(()=>URL.revokeObjectURL(source),20000);
  }
  // Match the native importer. A file extension or a reported MIME type alone
  // is never sufficient. Local Whisper also validates the full container.
  function formatOf(b,size){
    const tag=(i,n)=>String.fromCharCode(...b.subarray(i,i+n));
    if(size>=44&&size<=87000000&&tag(0,4)==="RIFF"&&tag(8,4)==="WAVE"&&
      new DataView(b.buffer,b.byteOffset,b.byteLength).getUint32(4,true)===size-8)return "wav";
    if(size>=47&&size<=18000000&&tag(0,4)==="OggS"&&b[4]===0&&b[5]===2&&b[26]===1&&b[27]===19&&
       tag(28,8)==="OpusHead"&&b[37]===1)return "ogg";
    throw Error("Tria una nota Ogg Opus mono de micaOS o un WAV PCM de 16 bits compatible.");
  }
  function accepted(next){
    clear();entry=next;
    show("fileAgain",true);reveal();
  }
  function setup(){
    $("fileAgain").onclick=reveal;
    $("fileOpen").onclick=()=>{$("noteSource").value="";$("noteSource").click()};
    $("noteSource").onchange=async e=>{
      const file=e.target.files[0],ticket=++revision;e.target.value="";
      if(!file||g.state()&(4096|(1<<19)))return;
      try{
        if(file.size>87000000)throw Error("La nota supera els 87 MB.");
        const ext=formatOf(new Uint8Array(await file.slice(0,64).arrayBuffer()),file.size);
        if(ticket!==revision||!["voice","notes"].includes(tab)||g.state()&(4096|(1<<19))||!replace())return;
        accepted({wav:file.slice(0,file.size,"audio/"+ext),name:file.name,ext,marks:[]});
      }catch(e){if(ticket===revision)feedback(tab==="notes"?"audioProblem":"fileStatus",e.message,true)}
    };
    $("fileOriginal").onclick=()=>download(false);$("fileMarks").onclick=()=>download(true);
    $("fileDiscard").onclick=()=>{
      if(!entry||!confirm("Tanca l’àudio i esborra el text i el resum de la pestanya? L’original es conserva."))return;
      showTab("voice");clear();feedback("fileStatus","S’ha tancat la còpia temporal.");
    };
    $("filePlayer").onerror=()=>{
      if(url)feedback("paperMessage","El navegador no pot reproduir l’àudio. Prova el dictat local o revisa el fitxer.",true);
    };
  }
  return {setup,accepted,formatOf,replace,display,hide,clear,dirty,title,label,has:()=>!!entry,
          pause:()=>$("filePlayer").pause()};
})();
