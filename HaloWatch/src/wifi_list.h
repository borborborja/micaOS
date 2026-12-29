#pragma once
#include "text_wire.h"

namespace Mica {
// Also the exact layout of the single NVS record in RC1–11.
struct Wifi {
  char ssid[33] = {}, password[65] = {};
};
static_assert(sizeof(Wifi)==98,"Legacy wireless record");
namespace Wireless {
constexpr unsigned limit=5, header=9, maximum=header+limit*(2+32+64);
constexpr uint32_t previousFormat=0x3157464d,format=0x3257464d;
enum class Link : uint8_t { Idle, Trying, Connected, Tried, Failed };
enum Trust:uint8_t { Internet, Trusted, Home };
struct Name {char ssid[33]={};bool secured=false;uint8_t trust=Internet;};
// The only snapshot available to the screen or the app. A revision must
// never serve as a password verifier. It simply increments on each edit.
struct View {
  uint32_t revision=0;
  Name names[limit];
  uint8_t count=0, last=0;  // 1 based, zero if no successful association
  bool enabled=true;
  Link state=Link::Idle;
  bool trusted() const {
    if(!enabled || state!=Link::Connected || !last || last>count || count>limit)return false;
    const auto &row=names[last-1];
    return row.secured && (row.trust==Home || row.trust==Trusted);
  }
  int find(const char *ssid) const {
    for(unsigned i=0;i<count;++i)if(!strcmp(names[i].ssid,ssid))return int(i);
    return -1;
  }
};
inline bool keyValid(const char *s) {
  const size_t n=strnlen(s,65);
  return !n || (n>=8 && n<=64 && cleanText((const uint8_t*)s,n) &&
        (n<64 || strspn(s,"0123456789ABCDEFabcdef")==n));
}
inline bool valid(const Wifi &row){
  const auto n=strnlen(row.ssid,33);
  return n && n<=32 && cleanText((const uint8_t*)row.ssid,n) && keyValid(row.password);
}
inline void wipe(void *addr,size_t n){
  auto *p=(volatile uint8_t *)addr;
  while(n--)*p++=0;
}
struct Table {
  uint32_t schema=format,revision=1;
  uint8_t count=0,enabled=1;
  Wifi rows[limit];
  // Keep the entire 500-byte legacy prefix. NVS commits the credentials
  // and labels atomically. No parallel index which can drift on reorder.
  uint8_t trust[limit]={};
  bool good() const {
    if(schema!=format || !revision || count>limit || enabled>1)return false;
    for(unsigned i=0;i<count;++i)if(!valid(rows[i]) || find(rows[i].ssid)!=int(i))return false;
    for(unsigned i=0;i<limit;++i)
      if(trust[i]>Home || (trust[i] && (i>=count || !rows[i].password[0])))return false;
    return true;
  }
  bool migrate(){
    if(schema!=previousFormat)return false;
    schema=format;
    memset(trust,0,sizeof(trust));
    return good();
  }
  int find(const char *ssid) const {
    for(unsigned i=0;i<count;++i)if(!strcmp(rows[i].ssid,ssid))return int(i);
    return -1;
  }
  View view() const {
    View result;
    result.revision=revision;result.count=count;result.enabled=enabled;
    for(unsigned i=0;i<count;++i) {
      memcpy(result.names[i].ssid,rows[i].ssid,33);
      result.names[i].secured=rows[i].password[0]!=0;
      result.names[i].trust=trust[i];
    }
    return result;
  }
  // Preserve a live association across a label edit or reordering. Its
  // position and permissions always come from the newly saved table.
  void retain(View &next,const Table &before,const View &active) const {
    if(!enabled || active.state!=Link::Connected || active.revision!=before.revision ||
       !active.last || active.last>before.count || next.revision!=revision)return;
    const auto &old=before.rows[active.last-1];
    const int index=find(old.ssid);
    if(index<0 || strcmp(old.password,rows[index].password))return;
    next.last=uint8_t(index+1);
    next.state=Link::Connected;
  }
  void remove(unsigned i) {
    if(i>=count)return;
    memmove(rows+i,rows+i+1,(--count-i)*sizeof(Wifi));
    memmove(trust+i,trust+i+1,count-i);
    trust[count]=Internet;
    rows[count]={};
  }
  // Old clients submit one preferred network. Never evict another entry
  // from a full table, or interpret an old "forget" as a factory reset.
  bool prefer(const Wifi &row){
    if(!row.ssid[0]){if(row.password[0])return false;remove(0);return true;}
    if(!valid(row))return false;
    const int old=find(row.ssid);
    if(old>=0)remove(old);
    if(count==limit)return false;
    memmove(rows+1,rows,count*sizeof(Wifi));rows[0]=row;
    memmove(trust+1,trust,count);trust[0]=Internet;
    ++count;enabled=1;
    return true;
  }
  bool same(const Table &other)const{
    return count==other.count && enabled==other.enabled && !memcmp(rows,other.rows,sizeof(rows)) &&
           !memcmp(trust,other.trust,sizeof(trust));
  }
  void advance(){if(!++revision)revision=1;}
};
constexpr size_t legacySize=offsetof(Table,trust);
static_assert(legacySize==500 && sizeof(Table)==508,"NVS Wi-Fi format");

// W1: header 57 01 mode enabled count revisionLE, followed by counted
// UTF-8 fields. Mode 0 replaces a reviewed list using compare-and-swap.
// Mode 1 prepends a profile without removing any other SSID. Only mode 0
// can refer to an existing credential (length ff) by its exact SSID.
inline const char *decode(const uint8_t *p,size_t n,const Table &saved,Table &next) {
  if(!p || n<header || n>maximum || p[0]!='W' || (p[1]!=1 && p[1]!=2) || p[2]>1 || p[3]>1 || p[4]>limit)
    return "!format";
  // W2 uses the two previously unused high bits of the name length.
  // Only a reviewed replacement can opt in. A W1 edit keeps a label
  // only via an exact saved-credential reference, never a new password.
  const bool labels=p[1]==2;
  const bool merge=p[2];
  if(labels && merge)return "!format";
  const unsigned count=p[4];
  const uint32_t revision=p[5]|(uint32_t(p[6])<<8)|(uint32_t(p[7])<<16)|(uint32_t(p[8])<<24);
  if(merge && (!count || revision || !p[3]))return "!format";
  if(!merge && (!revision || saved.revision!=revision))return "!stale";
  next={};next.enabled=p[3];next.revision=saved.revision;
  n-=header;p+=header;
  for(unsigned i=0;i<count;++i){
    if(n<2)return "!format";
    const unsigned name=labels?(p[0]&63):p[0],key=p[1];
    if(labels)next.trust[i]=p[0]>>6;
    n-=2;p+=2;
    if(!name || name>32 || n<name || !cleanText(p,name))return "!format";
    Wifi &row=next.rows[i];
    memcpy(row.ssid,p,name);p+=name;n-=name;
    if(next.find(row.ssid)>=0)return "!format";
    if(key==255){
      const int slot=saved.find(row.ssid);
      if(merge || slot<0)return "!format";
      memcpy(row.password,saved.rows[slot].password,sizeof(row.password));
      if(!labels)next.trust[i]=saved.trust[slot];
    }else{
      if(key>64 || n<key || !cleanText(p,key))return "!format";
      memcpy(row.password,p,key);p+=key;n-=key;
      if(!keyValid(row.password))return "!format";
    }
    if(next.trust[i]>Home || (next.trust[i] && !row.password[0]))return "!format";
    ++next.count;
  }
  if(n)return "!format";
  if(merge)for(unsigned i=0;i<saved.count;++i){
    if(next.find(saved.rows[i].ssid)>=0)continue;
    if(next.count>=limit)return "!netfull";
    next.trust[next.count]=saved.trust[i];
    next.rows[next.count++]=saved.rows[i];
  }
  return nullptr;
}

// Watch actions use the same validated, revision-bound wire as Pocket.
// Order contains indices in the current snapshot, -1 inserts one new row.
inline size_t encode(uint8_t (&out)[maximum],const View &saved,const int *order,
                     unsigned count,bool enabled,const Wifi *added=nullptr,bool labels=false){
  if(count>limit || !saved.revision)return 0;
  out[0]='W';out[1]=labels?2:1;out[2]=0;out[3]=enabled;out[4]=uint8_t(count);
  for(unsigned i=0;i<4;i++)out[5+i]=uint8_t(saved.revision>>(8*i));
  size_t used=header;
  for(unsigned i=0;i<count;i++){
    const int slot=order[i];
    if(slot<-1 || slot>=int(saved.count) || (slot<0 && (!added||!valid(*added))))return 0;
    const auto *name=slot<0?added->ssid:saved.names[slot].ssid;
    const unsigned len=strlen(name),key=slot<0?strlen(added->password):255;
    const auto label=labels && slot>=0?saved.names[slot].trust:0;
    out[used++]=uint8_t(len|(label<<6));out[used++]=uint8_t(key);
    memcpy(out+used,name,len);used+=len;
    if(key!=255){memcpy(out+used,added->password,key);used+=key;}
  }
  return used;
}

// Passive discovery is only used to skip absent networks. Ranks always
// follow the user's list, never the received signal strength. An SSID
// advertised as open cannot shadow a saved protected network.
struct Candidates {
  unsigned visible=0,incompatible=0;
  void observe(const Table &t,const char *name,bool secured){
    const int i=t.find(name);
    if(i<0)return;
    ((t.rows[i].password[0]!=0)==secured ? visible : incompatible)|=1u<<i;
  }
  int take(const Table &t,unsigned &tried) const {
    if(!t.enabled)return -1;
    for(unsigned pass=0;pass<2;++pass)for(unsigned i=0;i<t.count;++i){
      const unsigned bit=1u<<i;
      if((bit&tried) || !(pass?!(incompatible&bit):bool(visible&bit)))continue;
      tried|=bit;return int(i);
    }
    return -1;
  }
};
View read();
const char *update(const uint8_t *raw,size_t size,View &result,bool apply);
bool join(bool (*stop)(),unsigned timeout,const char *only=nullptr);
void leave();
}
}
