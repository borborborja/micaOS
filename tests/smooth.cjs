// Deterministic MPX2 packets exercise all three block types without relying
// on a private sprite sheet or a platform-dependent image resampler.
"use strict";
const fs=require("node:fs");
function smooth(frames=73,unit=12){
  const header=Buffer.alloc(224+frames*2),all=[header];
  header.write("MPX2");header[4]=frames;header[6]=3;header[7]=unit;header.write("Sol",8);
  header[35]=255;header[39]=255;
  for(let f=0;f<frames;f++){
    const block=[3,193,129,65,1,193,4,0];
    for(let i=0;i<36;i++)block.push(127,...Array(128).fill(193+((f+i)&1)));
    for(let left=156*unit*unit-8-128*36;left;){
      const size=Math.min(66,left);
      if(size<3)block.push(size-1,...Array(size).fill(0));
      else block.push(128+size-3,0);
      left-=size;
    }
    header.writeUInt16LE(block.length,224+f*2);
    all.push(Buffer.from(block));
  }
  return Buffer.concat(all);
}
module.exports=smooth;
if(require.main===module)fs.writeFileSync(process.argv[2],smooth());
