#pragma once
#include "model.h"

namespace Mica {
// Authenticated characteristic. H? requests the current appearance. A write
// and its acknowledgement both use H + four decimal digits + ':' + name.
inline bool appearance(const char *s,size_t n,Options &options,uint8_t &language) {
  if (n<7 || n>30 || *s!='H' || s[5]!=':' || !watchName(s+6,n-6)) return false;
  for (int i=1;i<=4;i++) if (s[i]<'0' || s[i]>"1473"[i-1]) return false;
  options.pixel=s[1]-'0';
  options.color=s[2]-'0';
  options.face=s[3]-'0';
  language=s[4]-'0';
  memset(options.name,0,sizeof(options.name));
  memcpy(options.name,s+6,n-6);
  return true;
}
inline void packAppearance(char (&out)[31],const Options &o,uint8_t language) {
  out[0]='H';out[1]='0'+o.pixel;out[2]='0'+o.color;
  out[3]='0'+o.face;out[4]='0'+language;out[5]=':';
  memcpy(out+6,o.name,sizeof(o.name));
}
}
