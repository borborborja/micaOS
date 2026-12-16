#pragma once
#include <stdint.h>

// Self-contained IMA ADPCM frames. Each block carries the initial predictor,
// step index and a sequence number, so loss cannot corrupt a later block.
namespace VoicePacket {
constexpr int pcm = 320, bytes = 165;
struct Codec {
  int value = 0, index = 0;
  static constexpr int steps[] = {
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,
    97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,
    724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,
    4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,
    18500,20350,22385,24623,27086,29794,32767
  };
  int16_t decode(int code) {
    constexpr int adjust[] = {-1,-1,-1,-1,2,4,6,8};
    int step=steps[index], d=step>>3;
    if (code&4) d+=step;
    if (code&2) d+=step>>1;
    if (code&1) d+=step>>2;
    value += (code&8)?-d:d;
    if (value>32767) value=32767;
    if (value< -32768) value=-32768;
    index+=adjust[code&7];
    if (index>88) index=88;
    if (index<0) index=0;
    return int16_t(value);
  }
  int encode(int sample) {
    int diff=sample-value, code=0;
    if (diff<0) { code=8; diff=-diff; }
    int step=steps[index];
    for (int bit=4;bit;bit>>=1,step>>=1) if (diff>=step) { code|=bit; diff-=step; }
    decode(code);
    return code;
  }
  void pack(uint8_t *out,const int16_t *mono,uint8_t seq) {
    out[0]='V'; out[1]=seq; out[2]=uint8_t(value); out[3]=uint8_t(uint16_t(value)>>8); out[4]=index;
    for (int i=0;i<pcm;i+=2) {
      const auto lo=encode(mono[i]);
      out[5+i/2]=lo | (encode(mono[i+1])<<4);
    }
  }
  bool unpack(int16_t *mono,const uint8_t *in) {
    if (in[4]>88) return false;
    value=int16_t(in[2]|uint16_t(in[3])<<8);
    index=in[4];
    for (int i=0;i<pcm;i++) mono[i]=decode((in[5+i/2]>>((i&1)*4))&15);
    return true;
  }
};
inline void downsample(int16_t *mono,const int16_t *stereo) {
  for (int i=0;i<pcm/2;i++) {
    auto *p=stereo+i*6;
    int a=int(p[0])+p[1],b=int(p[2])+p[3],c=int(p[4])+p[5];
    mono[i*2]=(2*a+b)/6;
    mono[i*2+1]=(2*c+b)/6;
  }
}
inline void upsample(int16_t *out,const int16_t *mono) {
  for (int i=0;i<pcm/2;i++) {
    out[3*i]=mono[2*i];
    out[3*i+1]=(int(mono[2*i])+mono[2*i+1])/2;
    out[3*i+2]=mono[2*i+1];
  }
}
}
