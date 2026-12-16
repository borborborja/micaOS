// Isolated single-threaded WASI reactor. No filesystem, microphone,
// network, environment or USB APIs are provided to the guest.
async function createSimulator(bytes,epoch,camera=false) {
  let guest;
  const memory=()=>new DataView(guest.memory.buffer);
  const shim={
    environ_get:()=>0,
    environ_sizes_get:(n,size)=>{const m=memory();m.setUint32(n,0,true);m.setUint32(size,0,true);return 0},
    clock_time_get:(id,precision,p)=>{memory().setBigUint64(p,BigInt(Date.now())*1000000n,true);return 0},
    fd_write:(fd,vec,count,ptr)=>{
      if(fd!==1 && fd!==2)return 8;
      const m=memory();
      let total=0;
      for(let i=0;i<count;i++)total+=m.getUint32(vec+8*i+4,true);
      m.setUint32(ptr,total,true);return 0;
    },
    fd_close:()=>8,fd_seek:()=>8,
    proc_exit:()=>{throw new Error("S’ha aturat el simulador.")},
    random_get:(offset,count)=>{
      const dest=new Uint8Array(guest.memory.buffer,offset,count);
      // A repeatable seed for the simulated sensor model. No keys are generated.
      let s=25903;
      for(let i=0;i<dest.length;i++)dest[i]=(s=Math.imul(s,1664525)+1013904223)>>>24;
      return 0;
    }
  };
  const {instance}=await WebAssembly.instantiate(bytes,{wasi_snapshot_preview1:shim});
  guest=instance.exports;
  guest._initialize();guest.init(epoch,Number(camera));
  return guest;
}
if(typeof module==="object")module.exports=createSimulator;
