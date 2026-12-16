#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace Mica {
inline bool cleanText(const uint8_t *p,size_t n) {
  for (size_t i=0;i<n;++i) {
    auto c=p[i];
    if(c>=32 && c<127)continue;
    if(c<0xc2 || c>0xf4) return false;
    unsigned more=c<0xe0?1:c<0xf0?2:3;
    if(more>=n-i) return false;
    if ((c==0xe0 && p[i+1]<0xa0) || (c==0xed && p[i+1]>0x9f)
     || (c==0xf0 && p[i+1]<0x90) || (c==0xf4 && p[i+1]>0x8f)) return false;
    while(more--) if((p[++i]&0xc0)!=0x80) return false;
  }
  return true;
}

// cJSON uses recursive calls and returns C strings. Limit the configuration
// to the document and its optional bridge object before it reaches the parser.
// Reject escaped NULs so a stored secret cannot silently lose its suffix.
inline bool configShape(const char *s,size_t n) {
  if (!s || !n || n>4096) return false;
  unsigned depth=0;
  bool quoted=false;
  for(size_t i=0;i<n;++i) {
    const auto c=s[i];
    if(!c) return false;
    if(quoted && c=='\\') {
      if(++i==n || !s[i] || (n-i>=5 && !memcmp(s+i,"u0000",5))) return false;
    } else if(c=='"') quoted=!quoted;
    else if(!quoted) {
      if (c=='[' || c==']') return false;
      if (c=='{' && ++depth>2) return false;
      if (c=='}') {
        if (!depth) return false;
        --depth;
      }
    }
  }
  return !quoted && !depth;
}
}
