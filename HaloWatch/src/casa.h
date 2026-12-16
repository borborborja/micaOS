#pragma once
#include "mini.h"

// Casa is a native capability with a fixed set of operations. No URLs,
// templates, scripts or action names come from a miniapp or a server reply.
namespace Casa {
constexpr unsigned limit=6,maxBytes=4096,tokenMax=768,caMax=2450;
constexpr unsigned pinOffset=5;
inline void wipe(void *data,size_t size) {
  auto *p=static_cast<volatile uint8_t *>(data);
  while(size--)*p++=0;
}
struct Tile {
  char entity[73]{},label[23]{};
  bool control=false,still=false;
  bool camera() const {return !strncmp(entity,"camera.",7);}
  unsigned permission() const {return still?2u:unsigned(control);}
};
struct View {
  char host[81]{};
  uint16_t port=0;
  bool tls=true,pinned=false,custom=false;
  uint8_t count=0;
  Tile tiles[limit]{};
};
inline constexpr View emptyView{};
struct Profile {
  View view;
  char token[tokenMax+1]{},ca[caMax+1]{};
  uint32_t wifi=0;
  ~Profile(){wipe(token,sizeof(token));}
};
inline const char *domain(const char *id,bool writable) {
  const char *dot=strchr(id,'.');
  if(!dot || !dot[1] || dot[1]=='_' || id[strlen(id)-1]=='_' ||
     strspn(dot+1,"abcdefghijklmnopqrstuvwxyz0123456789_")!=strlen(dot+1) || strstr(dot+1,"__"))return nullptr;
  constexpr const char *names[]={"light","switch","input_boolean","fan","sensor","binary_sensor","camera"};
  for(unsigned i=0;i<(writable?4u:7u);++i)
    if(size_t(dot-id)==strlen(names[i]) && !memcmp(id,names[i],dot-id))return names[i];
  return nullptr;
}
inline bool ipv4(const char *host,uint32_t &out) {
  out=0;
  for(unsigned i=0;i<4;i++) {
    unsigned n=0;const char *from=host;
    while(*host>='0' && *host<='9') {
      n=n*10u+unsigned(*host++-'0');
      if(n>255 || (host-from>1 && *from=='0'))return false;
    }
    if(host==from || (i==3?*host!=0:*host++!='.'))return false;
    out=(out<<8)|n;
  }
  return true;
}
inline bool privateAddress(uint32_t ip) {
  return (ip>>24)==10 || (ip>>20)==0xac1 || (ip>>16)==0xc0a8;
}
inline bool address(const char *host,bool tls) {
  if(!*host || strlen(host)>80)return false;
  uint32_t ip;
  if(strspn(host,"0123456789.")==strlen(host))return ipv4(host,ip) && (tls || privateAddress(ip));
  if(!tls || strspn(host,"0123456789abcdefghijklmnopqrstuvwxyz.-")!=strlen(host))return false;
  const char *label=host;
  for(const char *p=host;;p++)if(!*p || *p=='.') {
    if(p==label || p-label>63 || *label=='-' || p[-1]=='-')return false;
    if(!*p)break;
    label=p+1;
  }
  return true;
}
inline bool pem(const char *p,size_t n) {
  if(!n)return true;
  constexpr char start[]="-----BEGIN CERTIFICATE-----\n",end[]="-----END CERTIFICATE-----\n";
  if(n<sizeof(start)+sizeof(end)+120 || n>caMax || memcmp(p,start,sizeof(start)-1) ||
      memcmp(p+n-(sizeof(end)-1),end,sizeof(end)-1))return false;
  for(size_t i=sizeof(start)-1;i<n-(sizeof(end)-1);i++) {
    const char c=p[i];
    if(!((c>='a'&&c<='z') || (c>='A'&&c<='Z') || (c>='0'&&c<='9') ||
       c=='\n' || c=='+' || c=='/' || c=='='))return false;
  }
  return true;
}
struct Reader {
  const char *p,*end;
  template<size_t N> bool take(char (&out)[N]) {
    const auto *stop=static_cast<const char *>(memchr(p,'\n',end-p));
    if(!stop || p==stop || size_t(stop-p)>=N)return false;
    memcpy(out,p,stop-p);out[stop-p]=0;p=stop+1;
    return true;
  }
  bool flag(bool &out) {
    if(end-p<2 || (*p!='0' && *p!='1') || p[1]!='\n')return false;
    out=*p=='1';p+=2;
    return true;
  }
};
struct Tail {
  const char *token=nullptr,*cert=nullptr;
  unsigned size=0,certSize=0;
  bool reuse=false;
};
// In a replacement the one-line marker '=xxxxxxxx' means retain both
// credentials. The caller must match the old digest AND the exact origin.
inline bool decode(const void *raw,unsigned n,View &v,Tail &out,bool allowReuse=false) {
  if(!raw || n<24 || n>maxBytes || memchr(raw,0,n) || memchr(raw,'\r',n) || memcmp(raw,"MHA1\n",5))return false;
  const auto *start=static_cast<const char *>(raw);
  Reader r{start+5,start+n};
  char port[6],count[2];unsigned value;
  if(!r.flag(v.pinned) || !r.flag(v.tls) || !r.take(v.host) || !address(v.host,v.tls) ||
     !r.take(port) || !Mini::number(port,65535,value) || !value || port[0]=='0')return false;
  v.port=uint16_t(value);
  if(!r.take(count) || count[0]<'1' || count[0]>'0'+int(limit))return false;
  v.count=uint8_t(count[0]-'0');
  for(unsigned i=0;i<v.count;i++) {
    auto &tile=v.tiles[i];
    if(!r.take(tile.entity) || !r.take(tile.label))return false;
    tile.still=tile.camera() && r.end-r.p>=2 && r.p[0]=='2' && r.p[1]=='\n';
    if(tile.still){tile.control=false;r.p+=2;}
    else if(!r.flag(tile.control))return false;
    if(!domain(tile.entity,tile.control) || !Mini::text(tile.label,22) || strchr(tile.label,'|'))return false;
    for(unsigned j=0;j<i;j++)
      if(!strcmp(tile.entity,v.tiles[j].entity) || !strcmp(tile.label,v.tiles[j].label))return false;
  }
  const auto *stop=static_cast<const char *>(memchr(r.p,'\n',r.end-r.p));
  if(!stop || stop==r.p)return false;
  out.token=r.p;out.size=unsigned(stop-r.p);
  out.cert=stop+1;out.certSize=unsigned(r.end-out.cert);
  v.custom=out.certSize!=0;
  out.reuse=*r.p=='=';
  if(out.reuse)return allowReuse && out.size==9 && !v.custom;
  if(out.size<32 || out.size>tokenMax || (v.custom && !v.tls) || !pem(out.cert,out.certSize))return false;
  unsigned dots=0;
  for(const char *p=out.token;p!=stop;p++) {
    if(*p=='.') {
      if(p==out.token || p+1==stop || p[-1]=='.')return false;
      dots++;
    } else if(!((*p>='a'&&*p<='z') || (*p>='A'&&*p<='Z') ||
                 (*p>='0'&&*p<='9') || *p=='-' || *p=='_'))return false;
  }
  return dots==2;
}
inline bool credentials(const void *raw,unsigned n,Profile &out) {
  Tail t;
  if(!decode(raw,n,out.view,t))return false;
  memcpy(out.token,t.token,t.size);out.token[t.size]=0;
  memcpy(out.ca,t.cert,t.certSize);out.ca[t.certSize]=0;
  return true;
}
} // namespace Casa
