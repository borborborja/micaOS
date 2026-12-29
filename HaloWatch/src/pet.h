#pragma once
#include "model.h"
#include <memory>
#include <stdlib.h>

namespace Pet {
// MPX1 = 80 byte header, then 57 or 73 frames at 36x39, 4 bits/pixel.
// Frame n occupies exactly 702 bytes. Pixel 0 is transparent. No decoders
// for PNG, WebP or executable assets on the wrist.
constexpr unsigned width=36,height=39, stride=width*height/2,header=80;
constexpr unsigned base=57, full=73, smallBytes=header+stride*base, pixelBytes=header+stride*full;
// MPX2 keeps the name, mood and frame positions of MPX1. A variable-size
// packet contains independently compressed cells, not a decoded atlas.
constexpr unsigned detailHeader=224, maxPixels=144*156, maxBytes=768*1024;
constexpr unsigned minBytes=detailHeader+base*306;
inline bool packetSize(unsigned n){return n>=minBytes && n<=maxBytes;}
constexpr uint8_t offsets[]={0,6,14,22,26,31,39,45,51,57,65,73};
struct Info {
  char name[25]{};
  uint8_t frames=0,nature=0,unit=0;
  uint32_t bytes=0;
  uint32_t crc=0;
};
struct Plane {
  uint16_t rgb[maxPixels],palette[256];
  uint8_t alpha[maxPixels/2],bounds[2*156];
  uint32_t crc;
  uint8_t width,height,index;
};
struct DeletePlane {void operator()(Plane *p)const{free(p);}};
struct Pose {
  uint32_t color[16]{};
  uint8_t pixels[stride]{};
  uint32_t key=0;
  std::unique_ptr<Plane,DeletePlane> detail;
};
inline unsigned length(const uint8_t *raw,unsigned frame){
  const auto *p=raw+detailHeader+frame*2;
  return p[0]+unsigned(p[1])*256;
}
// All copy references are strictly backwards within this frame. Even
// overlapping copies advance towards a fixed output size. No recursion.
inline bool expand(const uint8_t *src,unsigned n,uint8_t *dst,unsigned capacity){
  unsigned at=0,k=0;
  while(at<n){
    const unsigned tag=src[at++],len=tag<128?tag+1:(tag&63)+3;
    if(len>capacity-k)return false;
    if(tag<128){
      if(len>n-at)return false;
      memcpy(dst+k,src+at,len);at+=len;
    }else if(tag<192){
      if(at==n)return false;
      memset(dst+k,src[at++],len);
    }else{
      if(n-at<2)return false;
      const unsigned distance=src[at]+unsigned(src[at+1])*256;at+=2;
      if(!distance || distance>k)return false;
      for(unsigned j=0;j<len;++j)dst[k+j]=dst[k+j-distance];
    }
    k+=len;
  }
  return k==capacity;
}
struct Scratch {uint8_t indices[maxPixels];};
inline bool read(const uint8_t *raw,size_t size,uint32_t crc,Info &info,Scratch *scratch=nullptr) {
  if(!raw || size>maxBytes || size<minBytes || memcmp(raw,"MPX",3) ||
     (raw[4]!=base && raw[4]!=full) || raw[5]>3 ||
     !Mica::watchName(reinterpret_cast<const char *>(raw+8),raw[6]))return false;
  for(unsigned i=8+raw[6];i<32;i++)if(raw[i])return false;
  if(raw[3]=='2'){
    if(!scratch || (raw[7]!=8 && raw[7]!=12))return false;
    const auto pixels=156u*raw[7]*raw[7];
    unsigned at=detailHeader+raw[4]*2;
    for(unsigned f=0;f<raw[4];++f){
      const auto n=length(raw,f);
      if(n>size-at || !expand(raw+at,n,scratch->indices,pixels))return false;
      unsigned ink=0;
      for(unsigned i=0;i<pixels;++i){
        const auto v=scratch->indices[i];
        if(v && !(v&63))return false;
        if(v)++ink;
      }
      if(ink<8 || ink==pixels)return false;
      at+=n;
    }
    if(at!=size)return false;
  }else if(raw[3]!='1' || raw[7]!=0 || size!=header+unsigned(raw[4])*stride)return false;
  else for(unsigned f=0;f<raw[4];++f) {
    // Reject empty or flat opaque input instead of putting a square on the watch.
    auto *cell=raw+header+f*stride;
    unsigned ink=0;
    for(unsigned i=0;i<stride;++i)ink+=!!(cell[i]&15)+!!(cell[i]>>4);
    if(ink<8 || ink>=stride*2)return false;
  }
  info={};
  memcpy(info.name,raw+8,raw[6]);
  info.frames=raw[4];info.nature=raw[5];info.unit=raw[7];info.bytes=uint32_t(size);info.crc=crc;
  return true;
}
inline uint8_t frame(const Info &info,Mica::Mood mood,Mica::Tone tone,uint32_t ms,int direction=-1) {
  using namespace Mica;
  if(direction>=0 && direction<16 && info.frames==full)return uint8_t(base+direction);
  unsigned row=0;
  if(mood==Oops || tone==Tone::Gentle)row=5;
  else if(mood==Listening || tone==Tone::Question)row=6;
  else if(mood==Thinking)row=7;
  else if(mood==Speaking || mood==Reading)row=8;
  else if(mood==Joy || mood==Bubbles || tone==Tone::Excited)row=4;
  else if(mood==Spark || mood==Sunrise || mood==Hum || tone==Tone::Joyful)row=3;
  else if(mood==Orbit)row=1+(ms/1280)%2;
  else if((mood==Curious || mood==Stargaze) && info.frames==full)
    return uint8_t(base+((mood==Stargaze?0:4)+(ms/750)%3+15)%16);
  else if(mood==Curious)row=6;
  const unsigned period=mood==Drowsy?470:row==0?245:row==4?115:row==3?175:145;
  const unsigned pace=info.nature==1?80:info.nature==2?135:info.nature==3?92:100;
  const auto length=offsets[row+1]-offsets[row];
  return uint8_t(offsets[row]+(ms/(period*pace/100))%length);
}
inline bool smooth(Plane &plane,const Info &info,const uint8_t *raw,unsigned index){
  const unsigned w=12*info.unit,h=13*info.unit;
  if(plane.width==w && plane.crc==info.crc && plane.index==index)return true;
  unsigned at=detailHeader+2*info.frames;
  for(unsigned i=0;i<index;++i)at+=length(raw,i);
  const auto n=length(raw,index);
  // Decode into the first half of the 565 plane. Expand from the end so
  // no unread index is overwritten. No separate uncompressed animation.
  auto *indices=reinterpret_cast<uint8_t *>(plane.rgb);
  if(w*h>maxPixels || at>info.bytes || n>info.bytes-at ||
     !expand(raw+at,n,indices,w*h))return false;
  constexpr uint8_t coverage[]={4,8,11,15};
  if(plane.width!=w || plane.crc!=info.crc){
    // Halo's bilinear sampler expects premultiplied colours in panel order.
    for(unsigned i=1;i<256;++i){
      const auto *c=raw+32+3*(i&63);
      const unsigned a=coverage[i>>6];
      const auto mul=[a](unsigned v){return (v*a+7)/15;};
      plane.palette[i]=__builtin_bswap16(uint16_t(((mul(c[0])>>3)<<11)|
                                                 ((mul(c[1])>>2)<<5)|(mul(c[2])>>3)));
    }
    plane.palette[0]=0;
  }
  for(unsigned y=h;y-->0;){
    unsigned lo=w,hi=0;
    for(unsigned x=w;x-->0;){
      const unsigned pos=y*w+x,v=indices[pos];
      const auto a=v?coverage[v>>6]:0;
      if(v){lo=x;if(!hi)hi=x;}
      plane.rgb[pos]=plane.palette[v];
      if(x&1)plane.alpha[pos/2]=uint8_t(a);
      else plane.alpha[pos/2]|=uint8_t(a<<4);
    }
    plane.bounds[2*y]=uint8_t(lo);plane.bounds[2*y+1]=uint8_t(hi);
  }
  plane.width=uint8_t(w);plane.height=uint8_t(h);plane.crc=info.crc;plane.index=uint8_t(index);
  return true;
}
inline bool copy(Pose &out,const Info &info,const uint8_t *raw,uint8_t index) {
  if(index>=info.frames)index=0;
  out.key=info.crc^index;
  if(info.unit)return out.detail && smooth(*out.detail,info,raw,index);
  out.detail.reset();
  for(unsigned i=0;i<16;++i){
    const auto *c=raw+32+3*i;
    out.color[i]=(uint32_t(c[0])<<16)|(uint32_t(c[1])<<8)|c[2];
  }
  memcpy(out.pixels,raw+header+index*stride,stride);
  return true;
}
}
