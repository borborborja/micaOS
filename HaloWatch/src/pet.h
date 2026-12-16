#pragma once
#include "model.h"

namespace Pet {
// MPX1 = 80 byte header, then 57 or 73 frames at 36x39, 4 bits/pixel.
// Frame n occupies exactly 702 bytes. Pixel 0 is transparent. No decoders
// for PNG, WebP or executable assets on the wrist.
constexpr unsigned width=36,height=39, stride=width*height/2,header=80;
constexpr unsigned base=57, full=73, smallBytes=header+stride*base, maxBytes=header+stride*full;
constexpr uint8_t offsets[]={0,6,14,22,26,31,39,45,51,57,65,73};
struct Info {
  char name[25]{};
  uint8_t frames=0,nature=0;
  uint16_t bytes=0;
  uint32_t crc=0;
};
struct Pose {
  uint32_t color[16]{};
  uint8_t pixels[stride]{};
  uint32_t key=0;
};
inline bool read(const uint8_t *raw,size_t size,uint32_t crc,Info &info) {
  if(!raw || (size!=smallBytes && size!=maxBytes) || memcmp(raw,"MPX1",4) ||
     size!=header+unsigned(raw[4])*stride || raw[5]>3 || raw[7]!=0 ||
     !Mica::watchName(reinterpret_cast<const char *>(raw+8),raw[6]))return false;
  for(unsigned i=8+raw[6];i<32;i++)if(raw[i])return false;
  for(unsigned f=0;f<raw[4];++f) {
    // Reject empty or flat opaque input instead of putting a square on the watch.
    auto *cell=raw+header+f*stride;
    unsigned ink=0;
    for(unsigned i=0;i<stride;++i)ink+=!!(cell[i]&15)+!!(cell[i]>>4);
    if(ink<8 || ink>=stride*2)return false;
  }
  info={};
  memcpy(info.name,raw+8,raw[6]);
  info.frames=raw[4];info.nature=raw[5];info.bytes=uint16_t(size);info.crc=crc;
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
inline void copy(Pose &out,const Info &info,const uint8_t *raw,uint8_t index) {
  if(index>=info.frames)index=0;
  for(unsigned i=0;i<16;++i){
    const auto *c=raw+32+3*i;
    out.color[i]=(uint32_t(c[0])<<16)|(uint32_t(c[1])<<8)|c[2];
  }
  memcpy(out.pixels,raw+header+index*stride,stride);
  out.key=info.crc^index;
}
}
