// An original layered pixel rig. Build the final low-resolution poses on
// the phone. The preview and the watch use exactly the same packed bytes.
const species=[
  ["gat","Gat","#f3a156","Xispa"],["guineu","Guineu","#ec8044","Flama"],
  ["gos","Gos","#cd9065","Nuc"],["conill","Conill","#dfc9fa","Lluna"],
  ["os","Os","#bc8461","Bruc"],["panda","Panda","#ebeee7","Neu"],
  ["drac","Drac","#84d2a4","Drac"],["granota","Granota","#9ccc52","Salt"],
  ["mussol","Mussol","#9786d5","Duc"],["pingui","Pingüí","#6594bf","Gel"],
  ["robot","Robot","#a6d9fc","Bit"],["brot","Brot","#8be8c5","Bri"],
  ["fantasma","Fantasma","#c4c0f1","Boo"],["axolot","Axolot","#f3a2ba","Corall"]
];
const choices={
  species:species.map(x=>[x[0],x[1]]),
  pattern:[["llis","Llis"],["ratlles","Ratlles"],["taques","Taques"],["bicolor","Bicolor"]],
  hat:[["cap","Sense barret"],["flor","Flor"],["corona","Corona"],["auriculars","Auriculars"],["fulla","Fulleta"],["barret","Barret"],["estel","Estrella"]],
  wear:[["cap","Cap"],["mocador","Mocador"],["llac","Llaç"],["capa","Capa"],["jersei","Jersei"]],
  eyes:[["oberts","Brillants"],["ulleres","Ulleres"],["tranquils","Relaxats"],["rodons","Rodons"]],
  mark:[["cap","Sense marca"],["cor","Cor"],["pigues","Pigues"],["lluna","Lluna"],["estel","Estel"]],
  nature:[["0","Amable"],["1","Juganera"],["2","Tranquil·la"],["3","Curiosa"]]
};
const offsets=[0,6,14,22,26,31,39,45,51,57,65,73];
const colors=["#f59f57","#d66a42","#f9d060","#8ddd98","#69c5c6","#82adf0","#ba9efa","#ee86b0","#e7e4dc","#475269"];
const defaults={species:"guineu",bodyColor:"#f38c4b",accentColor:"#74d6d3",pattern:"llis",hat:"cap",wear:"mocador",eyes:"oberts",mark:"cap",nature:"3"};
function rgb(code){return [1,3,5].map(i=>parseInt(code.slice(i,i+2),16))}
function webColor(c){return "#"+Array.from(c,n=>hex(Math.max(0,Math.min(255,Math.round(n))),2)).join("")}
function mix(a,b,t){return a.map((v,i)=>Math.round(v+(b[i]-v)*t))}
function palette(spec) {
  const b=rgb(spec.bodyColor),a=rgb(spec.accentColor);
  const dark=[24,25,40],white=[255,251,236];
  const result=[[0,0,0],dark,mix(b,dark,.52),mix(b,dark,.23),b,mix(b,white,.43),
    [255,238,204],white,[255,146,153],[190,83,106],mix(a,dark,.44),a,mix(a,white,.54),
    [255,207,88],[66,76,92],[250,255,255]];
  if(spec.coat) {
    // Recolour the four sampled shades together. Keep the outline, eyes
    // and accessory palette independent of the photograph.
    const reference=rgb("#"+spec.coat.slice(12,18));
    for(let i=0;i<4;i++){
      const origin=rgb("#"+spec.coat.slice(i*6,i*6+6));
      result[2+i]=origin.map((c,j)=>Math.max(0,Math.min(255,Math.round(c+(b[j]-reference[j])*[.38,.8,1,.6][i]))));
    }
  }
  return result;
}
function rig(d,row,k,pivotOnly=false) {
  const s=d.species,cat=s==="gat",fox=s==="guineu",dog=s==="gos",rabbit=s==="conill";
  const panda=s==="panda",bear=s==="os"||panda,dragon=s==="drac",frog=s==="granota",owl=s==="mussol";
  const penguin=s==="pingui",bird=owl||penguin,bot=s==="robot"||s==="brot",ghost=s==="fantasma",axolotl=s==="axolot";
  const run=row===1||row===2,wave=row===3,jump=row===4,sad=row===5,ask=row===6,work=row===7,book=row===8;
  const looking=row>=9,dir=((row-9)*8+k)*Math.PI/8;
  const gx=looking?Math.round(Math.sin(dir)*2):run?2:book?(k%3-1):work?(k<3?-1:1):ask?1:0;
  const gy=looking?-Math.round(Math.cos(dir)*2):sad||book?2:work?1:ask?-1:0;
  const wag=looking?Math.round(Math.sin(dir)):([0,1,1,0,-1,-1,0,1][k]);
  const bounce=jump?[0,1,-2,-3,0][k]:run?-(k%2):0;
  const pulse=looking?0:run?0:jump?(k===1?1:0):sad?1:([0,0,0,-1,-1,0,0,0][k]);
  const base=(ghost?34:35)+bounce;
  const center=18;
  const fy=base-16+pulse,fx=center+Math.sign(gx),maskY=fy+Math.sign(gy),maskX=fx+Math.sign(gx);
  if(pivotOnly)return {x:row===2?35-maskX:maskX,y:maskY,side:row===2?-1:1};
  const area=new Uint8Array(36*39);
  function put(x,y,c){if(x>=0&&x<36&&y>=0&&y<39)area[y*36+x]=c}
  function box(x,y,w,h,c){for(let j=y;j<y+h;j++)for(let i=x;i<x+w;i++)put(i,j,c)}
  function oval(x,y,rx,ry,c) {
    for(let j=-ry;j<=ry;j++){
      const n=Math.max(0,Math.round(rx*Math.sqrt(Math.max(0,1-j*j/((ry+.25)*(ry+.25))))));
      box(x-n,y+j,n*2,1,c);
    }
  }
  function disc(x,y,r,c){for(let j=-r;j<=r;j++){
    const n=Math.floor(Math.sqrt((r+.39)*(r+.39)-j*j));box(x-n,y+j,2*n+1,1,c);
  }}
  function round(x,y,w,h,r,c) {
    for(let i=0;i<h;i++){
      const side=Math.max(0,r-Math.min(i,h-i-1)),cut=side===r?r:Math.max(0,side-1);
      box(x+cut,y+i,w-cut*2,1,c);
    }
  }
  function line(x,y,x1,y1,w,c) {
    const n=Math.max(Math.abs(x1-x),Math.abs(y1-y),1);
    for(let i=0;i<=n;i++)disc(Math.round(x+(x1-x)*i/n),Math.round(y+(y1-y)*i/n),w,c);
  }
  function heart(x,y,c) {
    box(x-2,y-1,2,2,c);box(x+1,y-1,2,2,c);box(x-1,y,3,2,c);put(x,y+2,c);
  }
  function star(x,y,c){box(x-2,y,5,1,c);box(x,y-2,1,5,c);put(x,y,7)}
  const darkFur=panda?14:3;
  // Tail and clothing swing behind the torso. Legs exchange their contact
  // with the ground twice per cycle and fold toward the body while airborne.
  if(cat||dog||fox||dragon||rabbit) {
    const tipY=base-(fox||cat?10:7)-wag;
    const w=fox?3:dog||dragon?2:1;
    if(rabbit)disc(10,base-3,3,7);
    else {
      line(13,base-3,6,base-4,w,2);
      line(6,base-4,5,tipY,w,2);
      line(13,base-4,6,base-5,w,4);
      line(6,base-5,5,tipY-1,w,4);
      if(fox){disc(5,tipY-1,3,6);box(4,tipY-4,2,4,7)}
      if(cat)line(5,tipY,6,tipY-1,1,d.pattern==="ratlles"?2:5);
      if(dragon)box(3,tipY-3,2,3,13);
    }
  }
  if(d.wear==="capa"){
    line(16,base-10,7,base-5+wag,3,10);
    line(9,base-6+wag,5,base-9+wag,1,11);
    line(15,base-9,8,base-6+wag,2,11);
  }
  for(const sign of [-1,1]) {
    const step=run?[0,2,3,2,0,-2,-3,-2][k]*sign:0;
    const x=center+sign*4+step;
    const lift=(run&&((sign===1&&k>=4)||(sign===-1&&k<4)))?2:jump&&k===3?1:0;
    if(!ghost){
      round(x-3,base-4-lift,6,5,1,1);
      round(x-2,base-4-lift,4,4,1,bird?13:darkFur);
      box(x-1,base-2-lift,3,2,bird?13:5);
    }
  }
  oval(center,base-7,8,6,2);
  oval(center,base-8,8,6,4);
  oval(center,base-6,5,4,6);
  if(panda)box(center-6,base-10,12,4,14);
  if(ghost)for(let i=-1;i<=1;i++)disc(center+i*5,base-3+((k+i+2)%2),2,4);
  if(d.wear==="jersei") {
    round(center-7,base-10,14,9,2,10);round(center-7,base-11,14,8,2,11);
    box(center-6,base-6,12,2,12);
  }
  if(bot){round(13,base-9,10,7,1,2);box(15,base-7,6,2,11)}
  function paw(sign,front=false){
    const waving=wave&&sign===1;
    const raised=waving||jump&&k>=2&&k<=3;
    const lean=waving?[0,2,0,2][k]:0;
    const sx=center+sign*6,sy=base-8,ex=center+sign*(raised?13+lean:8);
    const ey=raised?base-14+lean:base-6+(run?Math.round(sign*2*Math.sin(Math.PI*k/4)):wag);
    if(front!==!!raised)return;
    const fill=d.wear==="jersei"?11:panda?14:4;
    line(sx,sy,ex,ey,2,2);line(sx,sy-1,ex,ey-1,1,fill);
    disc(ex,ey-1,2,fill);box(ex-1,ey-2,2,1,5);
    if(waving){box(ex-1,ey-1,2,2,8);put(ex-2,ey-2,8);put(ex+1,ey-2,8)}
  }
  paw(-1);paw(1);
  // Ears, fins, gills, antennae and separated eye sockets.
  for(const sign of [-1,1]){
    const x=fx+sign*8,earY=fy-6;
    if(cat||fox||owl) {
      const h=owl?4:fox?8:7;
      const tip=x+sign*(fox?2:1);
      for(let j=0;j<h;j++){
        const span=Math.min(4,1+Math.floor(j*.62)),cx=tip-sign*Math.floor(j/3);
        box(cx-span+(sign===1?-1:0),earY-h+j+1,span*2,1,j<2&&fox?2:3);
        if(j>=2)box(cx-span+1+(sign===1?-1:0),earY-h+j+1,span*2-2,1,owl?5:8);
      }
    }
    if(dog){
      const swing=run?wag:jump&&k===3?-1:0;
      line(x,earY,x+sign*4,earY+6+swing,3,2);
      line(x,earY,x+sign*4,earY+4+swing,2,3);
      disc(x+sign*4,earY+5+swing,2,9);
    }
    if(rabbit) {
      const tipX=fx+sign*(6+(sad?4:1)+wag);
      const tipY=fy-(sad?10:14);
      line(fx+sign*5,earY,tipX,tipY,2,3);line(fx+sign*5,earY-1,tipX,tipY,1,5);
      line(fx+sign*5,earY,tipX,tipY+2,1,8);
    }
    if(bear){disc(x,earY-1,4,darkFur);disc(x,earY-1,2,panda?1:8)}
    if(dragon){
      line(x,earY,x+sign,earY-5,1,13);put(x+sign,earY-7,6);
      line(x,earY+3,x+sign*5,earY+1,2,3);line(x,earY+3,x+sign*4,earY+2,1,11);
    }
    if(axolotl)for(let i=-1;i<=1;i++){
      line(fx+sign*10,fy+i*3,fx+sign*(14-Math.abs(i)),fy+i*6+wag,1,9);
      disc(fx+sign*(14-Math.abs(i)),fy+i*6+wag,1,8);
    }
    if(frog)disc(fx+sign*6,fy-5,5,4);
    if(s==="robot") {
      round(fx+sign*12-2,fy-3,4,7,1,10);
      box(fx+sign*12-1,fy-2,2,4,11);
    }
  }
  if(s==="robot"){
    box(fx-1,fy-12,2,6,14);disc(fx,fy-12,2,11);put(fx,fy-13,12);
  }
  if(s==="brot"||d.hat==="fulla") {
    line(fx,fy-7,fx+wag,fy-11,1,10);
    oval(fx-3+wag,fy-12,4,2,11);oval(fx+3+wag,fy-13,3,2,12);
    put(fx+6+wag,fy-14,12);
  }
  if(ghost)oval(fx,fy-4,10,6,5);
  // Head shape and chin register to the eyes and muzzle, with features
  // travelling further than the outside contour in a directional glance.
  if(bot) {
    round(fx-12,fy-8,24,17,4,2);round(fx-12,fy-8,24,15,4,4);
    round(fx-11,fy-8,22,14,4,5);round(fx-10,fy-7,20,13,3,4);
  } else {
    oval(fx,fy+1,12,8,3);oval(fx,fy,12,8,4);
    if(fox||cat||dragon) {
      for(const sign of [-1,1]) {
        const x=fx+(sign<0?-13:9);
        box(x,fy+1,4,3,4);box(x+sign,fy+1,4,1,4);
      }
    }
    if(d.coat){
      // Project the marking grid on the head before its expressive layers.
      // It follows the gaze partway and is clipped to the face contour.
      for(let y=-8;y<=8;y++)for(let x=-12;x<=12;x++){
        if((x/12.3)**2+(y/8.2)**2>1)continue;
        const u=Math.max(-12,Math.min(12,x-Math.round(gx*.52*(1-(x/12)**2))));
        const v=Math.max(-8,Math.min(8,y-Math.round(gy*.52*(1-(y/8)**2))));
        const ink=Number(d.coat[24+(v+8)*25+u+12]);
        if(ink)put(fx+x,fy+y,ink);
      }
    }
    if(d.pattern==="bicolor")oval(fx-5,fy-3,6,4,5);
    if(d.pattern==="taques"){oval(fx-6,fy-3,5,4,3);disc(fx+7,fy+1,3,2)}
    if(d.pattern==="ratlles") {
      for(const offset of [-4,0,4])box(fx+offset-1,fy-7,2,offset?3:5,3);
      for(const sign of [-1,1])box(fx+(sign<0?-11:8),fy+1,3,2,3);
    }
    box(fx-5,fy-7,4,1,5);box(fx-8,fy-6,3,1,5);
    if(fox||bird) {
      oval(maskX,maskY+4,10,4,6);
      for(const sign of [-1,1])oval(maskX+sign*5,maskY+(bird?0:3),5,bird?5:3,7);
    } else if(!ghost&&!frog&&!axolotl)oval(maskX,maskY+4,dragon?8:6,3,dragon?5:6);
  }
  if(bot)round(maskX-9,maskY-5,18,11,3,1);
  if(panda)for(const sign of [-1,1])disc(maskX+sign*5,maskY,4,14);
  if(frog)for(const sign of [-1,1])disc(maskX+sign*6,maskY-5,4,7);
  const eyeY=maskY-(frog?5:1)+Math.sign(gy);
  for(const sign of [-1,1]) {
    const cx=maskX+sign*(frog?6:5)+(gx===2?1:gx===-2?-1:0),cy=eyeY;
    const blink=(row===0&&k===4)||(row===6&&k===2)||(sad&&k>2&&k<6);
    const shine=bot?11:1;
    if(d.coat&&!bot&&!frog&&!panda) {
      // A light rim makes the pupils legible even on a dark patch.
      if(blink||d.eyes==="tranquils"||jump&&k>=2&&k<=3)round(cx-3,cy-1,6,3,1,6);
      else round(cx-3,cy-3,6,7,2,6);
    }
    if(d.eyes==="rodons"||panda)disc(cx,cy,3,7);
    if(blink||d.eyes==="tranquils"||jump&&k>=2&&k<=3) {
      box(cx-2,cy,4,1,shine);
      for(const i of [-2,1])put(cx+i,cy+(jump||sad?1:-1),shine);
    } else {
      round(cx-2,cy-2,4,5,1,shine);
      box(cx-1,cy-1,1,2,15);put(cx,cy+1,bot?12:14);
    }
    if(sad) {
      put(cx-sign,cy-4,2);box(cx-1,cy-3,2,1,2);
      if(k>2 && k<7)box(cx+sign,cy+2+(k-3),1,2,12);
    }
    box(maskX+sign*8-2,maskY+3,3,1,8);
    if(d.mark==="pigues")for(const a of [-1,1])put(maskX+sign*7+a,maskY+2,9);
    if(cat){
      line(maskX+sign*9,maskY+3,maskX+sign*13,maskY+2,0,2);
      line(maskX+sign*9,maskY+4,maskX+sign*12,maskY+5,0,2);
    }
    if(d.eyes==="ulleres") {
      const c=bot?12:1;
      box(cx-4,cy-4,8,1,c);box(cx-4,cy+3,8,1,c);
      box(cx-4,cy-3,1,6,c);box(cx+3,cy-3,1,6,c);
      put(cx-3,cy-3,15);box(maskX-2,cy-1,4,1,c);
    }
  }
  const nose=maskY+(frog?0:2);
  if(bird) {
    box(maskX-2,nose-1,4,2,13);box(maskX-1,nose+1,2,1,9);
  }else if(bot||ghost||frog||axolotl) {
    const c=bot?11:1;
    box(maskX-2,nose+1,4,1,c);
    put(maskX-3,nose+(sad?2:0),c);put(maskX+2,nose+(sad?2:0),c);
  } else {
    box(maskX-2,nose-1,4,1,cat||rabbit?9:1);box(maskX-1,nose,2,1,1);
    if(!sad){put(maskX,nose+1,1);box(maskX-2,nose+2,2,1,1);box(maskX+1,nose+2,2,1,1)}
    if((dog||jump||wave)&&!sad)box(maskX-1,nose+2,2,2,9);
  }
  if(d.mark==="cor")heart(maskX,maskY-5,9);
  if(d.mark==="estel")star(maskX,maskY-5,13);
  if(d.mark==="lluna"){disc(maskX,maskY-5,2,13);disc(maskX+1,maskY-6,1,4)}
  if(d.hat==="auriculars"){
    box(fx-7,fy-9,14,2,10);box(fx-7,fy-9,14,1,12);
    for(const sign of [-1,1]){
      line(fx+sign*6,fy-8,fx+sign*11,fy-3,1,10);
      round(fx+sign*11-2,fy-3,4,8,1,10);round(fx+sign*11-2,fy-3,4,6,1,11);
    }
  }
  if(d.hat==="barret"){
    round(fx-6,fy-12,12,6,2,10);box(fx-5,fy-11,9,3,11);
    box(fx-8,fy-8,16,2,11);box(fx-5,fy-9,10,1,13);
  }
  if(d.hat==="flor"){
    for(const [a,b] of [[-2,0],[0,-2],[2,0],[0,2]])disc(fx+6+a,fy-6+b,1,11);
    disc(fx+6,fy-6,1,13);
  }
  if(d.hat==="corona"){
    box(fx-5,fy-10,10,4,13);box(fx-5,fy-7,10,1,9);
    for(let i=-1;i<=1;i++)box(fx+i*4-1,fy-(i?12:13),2,i?2:3,13);
    box(fx-1,fy-10,2,2,11);
  }
  if(d.hat==="estel")star(fx-7,fy-7,13);
  if(d.wear==="mocador"||d.wear==="capa"){
    const scarf=base-8+pulse;
    line(center-4,scarf,center-9-wag,scarf+4,1,10);
    line(center-4,scarf-1,center-9-wag,scarf+3,1,11);
    round(center-8,scarf-1,16,4,1,10);round(center-8,scarf-1,16,3,1,11);
    box(center-6,scarf-1,7,1,12);box(center-7,scarf,3,2,12);
  } else if(d.wear==="llac"){
    for(const sign of [-1,1])disc(center+sign*3,base-7,2,11);
    box(center-1,base-8,2,3,10);
  }
  paw(-1,true);paw(1,true);
  if(work) {
    round(11,base-6,14,8,2,1);round(12,base-5,12,6,1,14);
    for(let i=0;i<3;i++)box(15+i*3,base-3,2,2,i===Math.floor(k/2)?11:3);
    box(10,base,16,1,12);
  }
  if(book){
    for(let i=0;i<2;++i){
      const x=11+i*7;
      box(x,base-5,7,7,10);box(x+1,base-5,6,6,7);
      box(x+2,base-4,4,1,3);box(x+2,base-2,3,1,3);
      disc(x+(i?7:0),base-2,1,4);
    }
    if(k===3||k===4)line(18,base,18+(k===3?3:-2),base-6,0,6);
  }
  // Outline after all layers, so no accidental seams around overlapping limbs.
  const snapshot=area.slice();
  for(let y=1;y<38;y++)for(let x=1;x<35;x++){
    const pos=y*36+x;
    if(snapshot[pos])continue;
    if(snapshot[pos-1]||snapshot[pos+1]||snapshot[pos-36]||snapshot[pos+36])area[pos]=1;
  }
  for(let i=0;i<36;i++){area[i]=0;area[38*36+i]=0}
  for(let i=0;i<39;i++){area[i*36]=0;area[i*36+35]=0}
  return area;
}
function generate(spec) {
  const bytes=new Uint8Array(80+73*702);
  bytes.set([77,80,88,49,73,+spec.nature]);bytes.set(palette(spec).flat(),32);
  for(let r=0;r<11;++r)for(let k=0;k<offsets[r+1]-offsets[r];k++) {
    const frame=rig(spec,r,k),offset=80+(offsets[r]+k)*702;
    for(let y=0;y<39;y++)for(let x=0;x<36;x+=2) {
      const i=36*y+(r===2?35-x:x);
      bytes[offset+y*18+x/2]=(frame[i]<<4)|frame[i+(r===2?-1:1)];
    }
  }
  return bytes;
}
