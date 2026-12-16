// Feed a fully synthetic JPEG into the same file input in WKWebView and
// Android WebView. The distinctive filename must never reach shelf storage.
(()=>{
  const canvas=document.createElement("canvas");
  canvas.width=480;canvas.height=420;
  const pen=canvas.getContext("2d");
  for(const [x,w,colour] of [[0,480,"#393646"],[88,92,"#d46e44"],[228,67,"#f1e5c7"],[320,40,"#777f91"]]){
    pen.fillStyle=colour;pen.fillRect(x,0,w,420);
  }
  const bytes=Uint8Array.from(atob(canvas.toDataURL("image/jpeg",.92).split(",")[1]),c=>c.charCodeAt(0));
  const upload=new DataTransfer();
  upload.items.add(new File([bytes],"PRIVATE_EXAMPLE_17.jpg",{type:"image/jpeg"}));
  const input=$("coatFile");
  input.files=upload.files;
  input.dispatchEvent(new Event("change",{bubbles:true}));
  return true;
})()
