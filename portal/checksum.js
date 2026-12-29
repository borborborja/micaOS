// File checksums for Pocket ZIPs on http://192.168.4.1, where browsers do
// not expose SubtleCrypto. SHA-256 over bounded, in-memory public records.
// Signing and OTA verification always stay in the trusted firmware.
function panelChecksum(bytes){
  const k=[
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2];
  const digest=new Uint32Array([0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19]);
  const word=new Int32Array(64),rotate=(x,n)=>(x>>>n)|(x<<(32-n));
  function block(view,at){
    for(let i=0;i<16;i++)word[i]=view.getInt32(at+i*4);
    for(let i=16;i<64;i++){
      const x=word[i-15],y=word[i-2];
      word[i]=(rotate(x,7)^rotate(x,18)^x>>>3)+(rotate(y,17)^rotate(y,19)^y>>>10)+word[i-7]+word[i-16];
    }
    let [a,b,c,d,e,f,g,h]=digest;
    for(let i=0;i<64;i++){
      const t=h+(rotate(e,6)^rotate(e,11)^rotate(e,25))+((e&f)^(~e&g))+k[i]+word[i];
      const u=(rotate(a,2)^rotate(a,13)^rotate(a,22))+((a&b)^(a&c)^(b&c));
      h=g;g=f;f=e;e=d+t|0;d=c;c=b;b=a;a=t+u|0;
    }
    digest[0]+=a;digest[1]+=b;digest[2]+=c;digest[3]+=d;
    digest[4]+=e;digest[5]+=f;digest[6]+=g;digest[7]+=h;
  }
  if(bytes.length>32*1024*1024)throw Error("El fitxer és massa gran.");
  const view=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
  const rest=bytes.length%64,end=bytes.length-rest;
  for(let at=0;at<end;at+=64)block(view,at);
  const tail=new Uint8Array(rest<56?64:128),pad=new DataView(tail.buffer);
  tail.set(bytes.subarray(end));tail[rest]=128;pad.setUint32(tail.length-4,bytes.length*8);
  block(pad,0);if(tail.length>64)block(pad,64);
  return Array.from(digest,n=>n.toString(16).padStart(8,"0")).join("");
}
