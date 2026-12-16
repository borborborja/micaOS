// The device bridge consumes 24 kHz, signed little-endian mono PCM. Integrate
// each fractional input interval so even 44.1 kHz microphones stay in sync.
class MicaInput extends AudioWorkletProcessor{
  constructor(){
    super();this.raw=new ArrayBuffer(3840);this.out=new DataView(this.raw);
    this.phase=this.weight=this.pos=this.peak=0;this.closed=false;
    this.port.onmessage=()=>{
      if(this.closed)return;
      this.closed=true;this.flush();this.port.postMessage("done");
    };
  }
  flush(){
    if(!this.pos)return;
    const block=this.raw.slice(0,this.pos);
    this.port.postMessage({block,peak:this.peak},[block]);this.pos=this.peak=0;
  }
  process(inputs){
    if(this.closed)return false;
    const input=inputs[0]?.[0];
    if(!input)return true;
    for(const sample of input){
      let left=24000;
      while(left>0){
        const part=Math.min(sampleRate-this.phase,left);
        this.weight+=part*sample;this.phase+=part;left-=part;
        if(this.phase>=sampleRate){
          const value=Math.max(-1,Math.min(1,this.weight/sampleRate));
          this.phase=this.weight=0;
          this.peak=Math.max(this.peak,Math.abs(value));
          this.out.setInt16(this.pos,Math.round(value*32767),true);this.pos+=2;
          if(this.pos>=this.out.byteLength)this.flush();
        }
      }
    }
    return true;
  }
}
registerProcessor("mica-input",MicaInput);
