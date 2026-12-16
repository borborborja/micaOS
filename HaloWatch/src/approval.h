#pragma once
#include "model.h"
#include <mutex>

// A local tool request is separate from captions and model output. At most
// one pending request exists. Success requires touching the displayed offer.
namespace Mica {
struct Offer {
  uint32_t token=0,at=0;
  bool mobile=false;
  char kind=0, text[79]={};
  unsigned minutes=0;
};
class Approval final {
  std::mutex mutex;
  Offer pending;
  char result=0;
public:
  bool receive(bool phone,const uint8_t *p,size_t n,uint32_t now) {
    if (n<10 || n>87 || memchr(p,0,n)) return false;
    Offer next;
    for (int i=0;i<8;i++) {
      if (!(p[i]>='0' && p[i]<='9') && !(p[i]>='a' && p[i]<='f')) return false;
      next.token=(next.token<<4)|(p[i]<='9'?p[i]-'0':p[i]-'a'+10);
    }
    if (!next.token || !strchr("SMRDTEBAKC",p[8])) return false;
    next.kind=p[8];
    next.at=now;
    next.mobile=phone;
    bool content=false;
    for (size_t i=9;i<n;i++) {
      if (p[i]<32 || p[i]==127) return false;
      if (p[i]!=' ') content=true;
      if (next.kind=='T') {
        if (p[i]<'0' || p[i]>'9' || n>12) return false;
        next.minutes=10*next.minutes+(p[i]-'0');
      }
    }
    if (!content || (next.kind=='T' && (!next.minutes || next.minutes>180))) return false;
    if(next.kind=='K'||next.kind=='A') {
      if(n!=14||p[11]!=':')return false;
      for(size_t i=9;i<14;++i)if(i!=11&&(p[i]<'0'||p[i]>'9'))return false;
      const unsigned hour=(p[9]-'0')*10+(p[10]-'0');
      const unsigned minute=(p[12]-'0')*10+(p[13]-'0');
      if(hour>=24||minute>=60)return false;
      next.minutes=hour*60+minute;
    }
    if(next.kind=='C' && (n!=10 || p[9]!='-'))return false;
    size_t off=9;
    if(next.kind=='B') {
      while(off<n && p[off]>='0' && p[off]<='9'){
        if(off>=13)return false;
        next.minutes=10*next.minutes+(p[off++]-'0');
      }
      if(!next.minutes || next.minutes>1440 || off>=n || p[off++]!=' ')return false;
    }
    if(off==n)return false;
    const bool visible=watchText(reinterpret_cast<const char *>(p+off),n-off);
    memcpy(next.text,p+off,n-off);
    std::lock_guard<std::mutex> hold(mutex);
    if (pending.token) return false;
    pending=next;
    // Do not offer to approve invisible, truncated or unsupported glyphs.
    result=visible?0:'!';
    return true;
  }
  Offer view() {
    std::lock_guard<std::mutex> hold(mutex);
    return result ? Offer{} : pending;
  }
  bool choose(uint32_t token,bool accept,uint32_t now,bool (*schedule)(const Offer &)=nullptr) {
    std::lock_guard<std::mutex> hold(mutex);
    if (!token || token!=pending.token || result || now-pending.at<350 || now-pending.at>=45000) return false;
    if(!accept)result='-';
    else if(strchr("BAKC",pending.kind))result=schedule && schedule(pending)?'+':'!';
    else result='+';
    return true;
  }
  bool response(bool phone,uint32_t now,char (&wire)[11]) {
    std::lock_guard<std::mutex> hold(mutex);
    if (!pending.token || phone!=pending.mobile) return false;
    if (!result && now-pending.at>=45000) result='-';
    if (!result) return false;
    wire[0]='J';
    for (int i=0;i<8;i++) wire[1+i]="0123456789abcdef"[(pending.token>>(28-4*i))&15];
    wire[9]=result;wire[10]=0;
    pending={};
    result=0;
    return true;
  }
  void clear(bool phone) {
    std::lock_guard<std::mutex> hold(mutex);
    if (phone==pending.mobile) {pending={};result=0;}
  }
};
inline Approval approval;
}
