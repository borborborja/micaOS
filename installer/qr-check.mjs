// Decode the actual RGB565 display bands exported by tests/qemu/portal.py.
import {readFile} from "node:fs/promises";
import {join} from "node:path";
import {spawnSync} from "node:child_process";
import assert from "node:assert/strict";
import jsQR from "jsqr";

const [file,folder]=process.argv.slice(2);
const bytes=await readFile(file);
const size=466,pixels=size*size;
assert.equal(bytes.length,4*pixels);
for (let i=0;i<2;++i){
  const rgb=bytes.subarray(i*2*pixels,(i+1)*2*pixels);
  const rgba=new Uint8ClampedArray(pixels*4);
  let mint=0;
  for(let pixel=0;pixel<pixels;++pixel){
    const c=rgb.readUInt16BE(pixel*2);
    rgba[4*pixel]=(c>>11)*255/31;
    rgba[4*pixel+1]=((c>>5)&63)*255/63;
    rgba[4*pixel+2]=(c&31)*255/31;
    rgba[4*pixel+3]=255;
    if(rgba[4*pixel+1]>210 && rgba[4*pixel+2]>175 && rgba[4*pixel]<170)++mint;
  }
  const sample=join(folder,i?"link.png":"network.png");
  const png=spawnSync("ffmpeg",["-y","-v","error","-f","rawvideo","-pixel_format","rgba","-video_size","466x466","-i","pipe:0","-frames:v","1","-update","1",sample],{input:rgba});
  assert.equal(png.status,0,png.stderr?.toString());
  assert.ok(mint>110,"Unexpected byte order in panel capture");
  const code=jsQR(rgba,size,size);
  assert.equal(code?.data,i?"http://192.168.4.1/":"WIFI:T:WPA;S:micaOS-test;P:disposable;;");
  console.log("Decoded "+(i?"link":"network")+" QR from original 466×466 DMA output");
}
