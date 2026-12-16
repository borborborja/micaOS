#pragma once
#include "device.h"
#include <stdlib.h>

// W<nonce>,<first Unix hour>,<temperature>,<WMO code> × 4.
// A single reply contains no place name and never changes the saved location.
namespace Mica {
inline bool decodeForecast(const char *text,uint32_t nonce,uint32_t now,Forecast &out) {
  if (!nonce || !validTime(now) || !text || !*text) return false;
  int64_t values[10];
  for (int i=0;i<10;i++) {
    if (*text!='-' && (*text<'0' || *text>'9')) return false;
    char *end;
    values[i]=strtoll(text,&end,10);
    if (text==end || end-text>10 || *end!=(i==9 ? '\0':',')) return false;
    text=end+1;
  }
  if (values[0]!=nonce || values[1]>int64_t(now)+90 || values[1]<int64_t(now)-3700) return false;
  Forecast f;
  f.updated=now;
  for (int i=0;i<4;i++) {
    auto t=values[2+i*2],w=values[3+i*2];
    if (t<-100 || t>80 || w<0 || w>99) return false;
    f.temperature[i]=t;
    f.icon[i]=weatherIcon(w);
    f.times[i]=values[1]+3600*i;
  }
  out=f;
  return true;
}
}
