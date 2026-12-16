#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// The accessory is the GATT client for ANCS, even though it advertises the
// Pocket service. Every response is keyed to the UID from Notification Source.
namespace Ancs {
inline uint32_t read32(const uint8_t *p) {
  return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;
}
inline void put32(uint8_t *p,uint32_t uid) {
  for (int i=0;i<4;i++) p[i]=uint8_t(uid>>(8*i));
}
struct Event {
  uint32_t uid=0;
  bool remove=false,call=false;
  bool parse(const uint8_t *p,size_t n) {
    if (n!=8 || p[0]>2 || (p[0]!=2 && (p[1]&4))) return false;
    uid=read32(p+4);
    remove=p[0]==2;
    call=p[2]==1 && (p[1]&16);
    return true;
  }
};
struct Access {
  bool enabled=false,preview=false,calls=false;
  char apps[16][100]={};
  unsigned count=0;
  static bool bundle(const char *id) {
    const size_t n=strlen(id);
    if (!n || n>=100 || !strchr(id,'.')) return false;
    for (size_t i=0;i<n;i++) {
      auto c=id[i];
      if (!(c>='a'&&c<='z') && !(c>='A'&&c<='Z') && !(c>='0'&&c<='9') && c!='-' && c!='.') return false;
    }
    return true;
  }
  bool contains(const char *id) const {
    for (unsigned i=0;i<count;i++) if (!strcmp(id,apps[i])) return true;
    return false;
  }
  bool add(const char *id) {
    if (enabled || !bundle(id)) return false;
    if (contains(id)) return true;
    if (count>=16) return false;
    strcpy(apps[count++],id);
    return true;
  }
  void set(uint8_t flags) {
    enabled=flags&1;
    preview=enabled && (flags&2);
    calls=enabled && (flags&4);
    if (!enabled) { memset(apps,0,sizeof(apps)); count=0; }
  }
};
struct Reply {
  enum Result:uint8_t { More, Done, Invalid };
  uint8_t ids[3]={}, expected=0, buf[432]={};
  uint32_t uid=0;
  unsigned filled=0;
  char app[100]={}, title[60]={}, body[182]={}, action[49]={};

  size_t query(uint8_t (&p)[12],uint32_t key,bool details,bool preview=false,bool actionLabel=false) {
    filled=expected=0;
    title[0]=body[0]=action[0]=0;
    p[0]=0;
    put32(p+1,uid=key);
    size_t i=5;
    if (!details) {
      app[0]=0;
      p[i++]=ids[expected++]=0;
    } else {
      if (preview) {
        p[i++]=ids[expected++]=1;p[i++]=59;p[i++]=0;
        p[i++]=ids[expected++]=3;p[i++]=181;p[i++]=0;
      }
      if (actionLabel) p[i++]=ids[expected++]=7;
    }
    return expected ? i : 0;
  }
  Result append(const uint8_t *p,size_t n) {
    if (!expected || !n || n>sizeof(buf)-filled) return Invalid;
    memcpy(buf+filled,p,n);
    filled+=n;
    if (filled<5) return More;
    if (buf[0]!=0 || read32(buf+1)!=uid) return Invalid;
    unsigned i=5;
    for (unsigned k=0;k<expected;k++) {
      if (filled-i<3) return More;
      const uint8_t id=buf[i++];
      const unsigned len=unsigned(buf[i])+unsigned(buf[i+1])*256;
      i+=2;
      if (id!=ids[k] || len>sizeof(buf)-i) return Invalid;
      if (len>filled-i) return More;
      char *dest=nullptr;
      unsigned cap=0;
      switch (id) {
        case 0:dest=app;cap=sizeof(app);break;
        case 1:dest=title;cap=sizeof(title);break;
        case 3:dest=body;cap=sizeof(body);break;
        case 7:dest=action;cap=sizeof(action);break;
        default:return Invalid;
      }
      if (len>=cap || memchr(buf+i,0,len)) return Invalid;
      for (unsigned j=0;j<len;j++) dest[j]=buf[i+j]<32 ? ' ' : char(buf[i+j]);
      dest[len]=0;
      if (!id && !Access::bundle(app)) return Invalid;
      i+=len;
    }
    return i==filled ? Done : Invalid;
  }
};
struct Call {
  uint32_t uid=0,code=0,started=0;
  void issue(uint32_t key,uint32_t nonce,uint32_t now) {
    uid=key;code=nonce|0x80000000u;started=now;
  }
  bool take(uint32_t request,uint32_t now,uint8_t (&p)[6]) {
    if (!code || code!=request || now-started>=60000) return false;
    code=0;
    p[0]=2;put32(p+1,uid);p[5]=1;
    return true;
  }
};
}
