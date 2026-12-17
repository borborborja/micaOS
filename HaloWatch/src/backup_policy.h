#pragma once
#include "casa.h"
#include "recordings.h"
#include <stddef.h>
#include <initializer_list>
#include <stdint.h>
#include <string.h>

// The list of immutable recordings is the queue. Store receipts, never a
// second audio file. A receipt is specific to both a policy and its content.
namespace VoiceBackup {
constexpr uint8_t android=1,dav=2,all=android|dav;
constexpr uint8_t reclaim=1,existing=2,charging=4,whileLocked=8;
constexpr size_t limit=99,maximum=600;
constexpr char hexDigits[]="0123456789abcdef";
enum class Issue : uint8_t {
  Ok, Pending, Transfer, Phone, Wifi, Clock, Connect, Login, Directory,
  Rejected, Mismatch, Storage, Paused, Power, Interrupted, Local
};
struct Policy {
  uint32_t version=1, revision=0, floor=0, generation=0;
  uint8_t targets=0, flags=0, paused=0;
  char key[33]{}, folder[257]{}, login[81]{}, password[161]{};
  uint8_t reserved=0; // include every byte in the CRC, also across struct copies
  uint32_t crc=0;
};
struct Digest {
  uint8_t data[32]{};
  bool same(const Digest &other) const {
    unsigned diff=0;
    for(unsigned i=0;i<32;++i)diff|=data[i]^other.data[i];
    return diff==0;
  }
  void print(char (&out)[65]) const {
    for(unsigned i=0;i<32;++i){out[2*i]=hexDigits[data[i]>>4];out[2*i+1]=hexDigits[data[i]&15];}
    out[64]=0;
  }
};
inline bool parseHex(const char *p,size_t n,uint32_t &value){
  value=0;
  for(size_t i=0;i<n;++i){
    const char *d=strchr(hexDigits,p[i]);
    if(!p[i] || !d)return false;
    value=value*16+unsigned(d-hexDigits);
  }
  return true;
}
inline bool digest(const char *text, Digest &out){
  if(strlen(text)!=64)return false;
  for(unsigned i=0;i<32;++i){
    uint32_t v;
    if(!parseHex(text+2*i,2,v))return false;
    out.data[i]=uint8_t(v);
  }
  return true;
}
// Only an existing HTTPS collection. Restrict its syntax to a single,
// unambiguous authority and an encoded absolute path, also on the device.
inline bool collection(const char *s,char (&host)[81]){
  if(strncmp(s,"https://",8))return false;
  s+=8;
  const char *slash=strchr(s,'/');
  if(!slash || slash==s || slash-s>80 || s[strlen(s)-1]!='/')return false;
  memcpy(host,s,slash-s);host[slash-s]=0;
  char *colon=strchr(host,':');
  if(colon){
    *colon=0;
    unsigned port=0;
    for(const char *p=colon+1;*p;++p){
      if(*p<'0' || *p>'9' || (port=10*port+unsigned(*p-'0'))>65535)return false;
    }
    if(!port)return false;
  }
  if(!Casa::address(host,true))return false;
  if(colon)*colon=':';
  for(s=slash+1;*s;){
    const char *end=strchr(s,'/');
    if(!end || end==s)return false;
    bool dots=true;unsigned length=0;
    while(s!=end){
      unsigned char c=*s++;
      if(c=='%'){
        auto digit=[](char a)->int{return a>='0'&&a<='9'?a-'0':a>='a'&&a<='f'?a-'a'+10:a>='A'&&a<='F'?a-'A'+10:-1;};
        if(end-s<2 || digit(*s)<0 || digit(s[1])<0)return false;
        c=uint8_t(digit(*s)*16+digit(s[1]));s+=2;
        if(c<32 || c==127 || c=='/' || c=='\\' || c=='%')return false;
      }else if(!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~@!$&'()*+,=:",c))return false;
      dots &= c=='.'; ++length;
    }
    if(dots && length<=2)return false;
    ++s;
  }
  return true;
}
inline bool valid(const Policy &p,char (&host)[81]){
  if(p.version!=1 || p.reserved || p.paused>1 || !p.revision || p.targets>all || (p.flags&~(reclaim|charging|whileLocked)) ||
      (!p.targets && (p.flags || p.paused)) || p.key[32] || p.folder[256] || p.login[80] || p.password[160])return false;
  if(p.targets&android){
    if(strspn(p.key,hexDigits)!=32)return false;
  }else if(*p.key)return false;
  if(!(p.targets&dav))return !(*p.folder || *p.login || *p.password);
  if(!collection(p.folder,host) || !*p.login || strchr(p.login,':') || !*p.password)return false;
  for(const char *s:{p.login,p.password})
    for(;*s;++s)if(uint8_t(*s)<32 || *s==127)return false;
  return true;
}
// MAB1 + expected revision (8 hex) + destination and option digits, then
// four LF-delimited fields. '-' retains a secret without reading it back.
inline const char *decode(const uint8_t *raw,size_t n,const Policy &old,bool phone,
                          uint32_t last,Policy &out,char (&host)[81],bool &include){
  if(!raw || n<18 || n>maximum || memcmp(raw,"MAB1",4) || raw[14]!='\n')return "!format";
  uint32_t rev;
  const auto *s=reinterpret_cast<const char *>(raw);
  if(!parseHex(s+4,8,rev) || rev!=old.revision)return "!stale";
  uint32_t options;
  if(s[12]<'0' || s[12]>'3' || !parseHex(s+13,1,options))return "!format";
  out={};out.targets=uint8_t(s[12]-'0');
  include=options&existing;
  out.flags=uint8_t(options&~existing);
  if(!out.targets && include)return "!format";
  out.floor=include?0:last;
  out.revision=old.revision+1;
  if(!out.revision)return "!storage";
  size_t offset=15;
  auto take=[&](auto &dst,bool end=false){
    size_t i=offset;
    for(;i<n && s[i]!='\n';++i)if(uint8_t(s[i])<32 || s[i]==127)return false;
    if((i==n)!=end || i-offset>=sizeof(dst))return false;
    memcpy(dst,s+offset,i-offset);
    offset=i+1;
    return true;
  };
  if(!take(out.key) || !take(out.folder) || !take(out.login) || !take(out.password,true))return "!format";
  if(!strcmp(out.key,"-")){
    if(!(old.targets&android) || !(out.targets&android))return "!format";
    memcpy(out.key,old.key,sizeof(old.key));
  }else if(*out.key && !phone)return "!phone";
  if(!strcmp(out.folder,"-")){
    if(!(old.targets&dav) || !(out.targets&dav) || *out.login || *out.password)return "!format";
    memcpy(out.folder,old.folder,sizeof(old.folder));
    memcpy(out.login,old.login,sizeof(old.login));
    memcpy(out.password,old.password,sizeof(old.password));
  }
  return valid(out,host)?nullptr:"!format";
}
struct Receipt {
  uint32_t id=0;
  Digest proof;
  uint8_t saved=0;
  uint8_t reserved[3]{};
};
struct Ledger {
  uint32_t revision=0,highest=0,count=0,generation=0;
  Receipt rows[limit];
  uint32_t crc=0;
  const Receipt *find(uint32_t id) const {
    for(unsigned i=0;i<count;++i)if(rows[i].id==id)return &rows[i];
    return nullptr;
  }
  uint8_t saved(uint32_t id)const{auto *r=find(id);return r?r->saved:0;}
  bool validFor(const Policy &p)const{
    if(!p.targets || revision!=p.revision || generation!=p.generation || count>limit || highest<p.floor || highest>=UINT32_MAX-1)return false;
    for(unsigned i=0;i<count;++i){
      const auto &r=rows[i];
      if(r.id<=p.floor || r.id>highest || !r.saved || (r.saved&~p.targets) || find(r.id)!=&r)return false;
    }
    return true;
  }
  template<class Present> void prune(Present present){
    unsigned n=0;
    for(unsigned i=0;i<count;++i)if(present(rows[i].id))rows[n++]=rows[i];
    while(count>n)rows[--count]={};
  }
  bool confirm(const Policy &p,uint32_t id,unsigned target,const Digest &proof){
    if(!id || id<=p.floor || revision!=p.revision || generation!=p.generation || !(target&p.targets) ||
       (target!=android && target!=dav))return false;
    unsigned i=0;
    while(i<count && rows[i].id!=id)++i;
    if(i==limit)return false;
    if(i==count)++count;
    auto &r=rows[i];
    if(!r.id || !r.proof.same(proof))r=Receipt{id,proof,0,{}};
    r.saved|=uint8_t(target);
    if(id>highest)highest=id;
    return true;
  }
  bool mayRemove(const Policy &p,uint32_t id,const Digest &live)const{
    auto *r=find(id);
    return revision==p.revision && generation==p.generation && id>p.floor && (p.flags&reclaim) && p.targets &&
           r && r->saved==p.targets && r->proof.same(live);
  }
};
static_assert(sizeof(Receipt)==40 && sizeof(Ledger)==3980 && sizeof(Policy)==556);
struct Backoff {
  uint32_t due=0;
  unsigned errors=0;
  bool ready(uint32_t now)const{return !due || int32_t(now-due)>=0;}
  void reset(){due=0;errors=0;}
  void fail(uint32_t now){
    constexpr uint32_t seconds[]={30,120,300,900,1800};
    due=(now+seconds[errors]*1000)|1;
    if(errors+1<sizeof(seconds)/sizeof(seconds[0]))++errors;
  }
};
} // namespace VoiceBackup
