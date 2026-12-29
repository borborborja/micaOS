#pragma once
#include "portable_wire.h"
#include <stdio.h>

// Only the documented music container and finalized voice recordings can
// enter a portable archive. Padding outside tracks is never read from flash.
namespace Mica::Portable {
inline bool recordingName(const char *name,uint32_t &id,bool &compact){
  if(!name || *name!='R')return false;
  const char *p=name+1;
  uint64_t value=0;
  while(*p>='0' && *p<='9'){
    value=value*10+unsigned(*p++-'0');
    if(value>=UINT32_MAX)return false;
  }
  compact=!strcmp(p,".mca");
  if(!value || (!compact && strcmp(p,".pcm")))return false;
  id=uint32_t(value);
  char expected[24];
  snprintf(expected,sizeof(expected),"R%03lu.%s",(unsigned long)id,compact?"mca":"pcm");
  return !strcmp(name,expected);
}
struct Library {
  static constexpr unsigned maxTracks=8,base=16,track=128,headerBytes=base+maxTracks*track;
  struct Segment {uint32_t begin=0,end=0;};
  Segment ranges[maxTracks+1]{};
  unsigned count=0;
  uint32_t size=0;
  bool parse(const uint8_t *h,unsigned n,uint32_t capacity){
    count=size=0;
    if(n<headerBytes || memcmp(h,"HWM1\1\0",6) || h[7] || !h[6] || h[6]>maxTracks ||
       get(h+8)<8000 || get(h+8)>48000 || h[12] || h[13]!=1 || h[14]!=249 || h[15]!=1)return false;
    ranges[0]={0,unsigned(base+track*h[6])};
    size=ranges[0].end;
    for(unsigned i=0;i<h[6];++i){
      auto *p=h+base+track*i;
      const uint32_t at=get(p),bytes=get(p+4),samples=get(p+8);
      if(at!=((size+65535u)&~65535u) || at>capacity || bytes>capacity-at || !bytes ||
         (bytes%256) || !samples || samples>bytes/256*505 ||
         !memchr(p+12,0,56) || !memchr(p+68,0,56))return false;
      ranges[i+1]={at,at+bytes};size=at+bytes;
    }
    count=h[6]+1;
    return true;
  }
  template<class Reader> bool read(Reader reader,uint32_t at,uint8_t *dest,unsigned n)const{
    if(!count || at>size || n>size-at)return false;
    memset(dest,at<4096?0:255,n);
    if(at<4096 && at+n>4096)memset(dest+4096-at,255,at+n-4096);
    for(unsigned i=0;i<count;++i){
      const auto &s=ranges[i];
      if(at>=s.end || at+n<=s.begin)continue;
      const unsigned first=at>s.begin?at:s.begin;
      const unsigned last=at+n<s.end?at+n:s.end;
      if(!reader(first,dest+(first-at),last-first))return false;
    }
    return true;
  }
};
}
