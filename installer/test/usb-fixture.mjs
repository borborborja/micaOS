import { readFile } from "node:fs/promises";
const model = new URL("../../HaloWatch/src/model.h",import.meta.url);
const version = (await readFile(model,"utf8")).match(/char version\[\] = "([^"]+)"/)[1];

export async function setupSerial(page,mode) {
  await page.addInitScript(({mode,version})=>{
    window.log={writes:[],closed:false,opened:false};
    const log=window.log;
    if(mode==="unsupported") {Object.defineProperty(navigator,"serial",{value:undefined});return;}
    Object.defineProperty(navigator,"serial",{value:{
      async requestPort({filters}){
        if(!navigator.userActivation.isActive)throw Error("No gesture");
        log.filters=filters;
        let incoming,body="";
        const reply=s=>{
          const encoder=new TextEncoder();
          incoming.enqueue(encoder.encode("boot noise\r\n"+s.slice(0,3)));
          incoming.enqueue(encoder.encode(s.slice(3)+"\r\n"));
        };
        return {
          async open(options){log.opened=true;log.rate=options.baudRate;},
          async setSignals(){},
          readable:new ReadableStream({start(controller){incoming=controller;}}),
          writable:new WritableStream({write(bytes){
            const s=new TextDecoder().decode(bytes).trim();
            log.writes.push(s);
            if(typeof mode==="object" && s==="mica status"){
              const step=log.writes.length-1;
              const n=mode.frozen?0:step;
              const frames=step && mode.reboot?3:900+20*n;
              const unexpected=mode.broken?" heap=9000":"";
              reply("MICA "+version+" ready clock=1 wifi=1 ai=0 lock=0 battery=85 notes=4 heap=32000 psram=1234567 frames="+frames+
                " ota=0 nvs=1 flash=33554432 ram=8388608 minheap=30353 dma=8546 te="+(1230+60*n)+" touch=1 taps="+(16+n)+
                " pmu=1 usb=1 mv=3960 mic=1 spk=1 imu=1 moves="+(9+n)+" rec=1 error=0 seconds=8066 slot=0 uptime="+
                (100+step)+" reset=1 radio=0 other=291111"+unexpected);
            }
            else if(s==="mica image")reply("MICA IMAGE "+mode.digest);
            else if(s==="mica status")reply("MICA "+version+" ready clock=1 wifi=1 ai=0 lock=0 battery=85 notes=4 heap=32000 psram=1234567 frames=999 ota=0 nvs=1 flash=33554432 ram=8388608 minheap=30353 dma=8546 te=987 touch=1 taps=16 pmu=1 usb=1 mv=3960 mic=1 spk=1 imu=1 moves=4 rec=1 error=0 seconds=8066 slot=0 uptime=108 reset=1 radio=0");
            else if(s==="mica begin")reply(mode==="locked"?"MICA ERR locked or busy":"MICA READY");
            else if(s.startsWith("mica +")){body+=s.slice(6);reply("MICA CHUNK "+body.length);}
            else if(s==="mica end"){
              log.data=JSON.parse(new TextDecoder().decode(Uint8Array.from(atob(body),x=>x.charCodeAt(0))));
              reply(mode==="invalid"?"MICA ERR config":"MICA SAVED");
            }
          }}),
          async close(){log.closed=true;},
        };
      }
    }});
  },{mode,version});
}
