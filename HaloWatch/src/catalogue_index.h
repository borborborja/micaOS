#pragma once
#include "pet.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// The index is bounded UTF-8 data. No filenames or links come from a package.
// Resource addresses are derived from a digest under the same HTTPS directory.
namespace Mica::Catalogue {
constexpr unsigned maxUrl=192,maxName=36,maxItems=64,maxSources=4,maxIndex=20480;
enum class Type:uint8_t { Face,Pet,App };
struct Source {
  char name[maxName+1],url[maxUrl+1];
};
constexpr Source builtin={"micaOS","https://raw.githubusercontent.com/borborborja/micaOS/codex/mica-pocket-usb/catalogue/index.micarepo"};
struct Item {
  Type kind;
  char id[13],title[25],subtitle[31],digest[65];
  uint32_t crc;
  uint16_t revision;
  uint32_t bytes;
  uint8_t tint;
  char op()const{return kind==Type::Face?'F':kind==Type::Pet?'P':'A';}
};
struct Index {
  char name[maxName+1];
  uint8_t count;
  Item items[maxItems];
};

inline bool alpha(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
inline bool digit(char c){return c>='0'&&c<='9';}
inline bool isHex(const char *s,size_t n){
  if(strlen(s)!=n)return false;
  for(;*s;++s)if(!digit(*s)&&(*s<'a'||*s>'f'))return false;
  return true;
}
inline bool number(const char *s,unsigned max,unsigned &out){
  if(!*s||*s=='0')return false;
  out=0;
  while(*s){
    if(!digit(*s))return false;
    out=out*10u+unsigned(*s++-'0');
    if(out>max)return false;
  }
  return true;
}
inline bool address(const char *s){
  const auto n=strlen(s);
  if(n>maxUrl||n<19||strncmp(s,"https://",8)||strcmp(s+n-9,".micarepo"))return false;
  const char *host=s+8,*p=host;
  for(;*p && *p!='/' && *p!=':';++p){
    if(!digit(*p)&&!alpha(*p)&&*p!='-'&&*p!='.')return false;
    if(*p=='.'&&(p==host||p[-1]=='.'))return false;
    if((*p=='-'&&(p==host||p[-1]=='.'||p[1]=='.')))return false;
  }
  if(p==host||p-host>80||p[-1]=='-'||p[-1]=='.')return false;
  if(*p==':'){
    if(!digit(*++p))return false;
    unsigned port=0;
    for(;digit(*p);++p){port=port*10+unsigned(*p-'0');if(port>65535)return false;}
    if(!port)return false;
  }
  if(*p!='/')return false;
  for(;*p;++p){
    if(!alpha(*p)&&!digit(*p)&&!strchr("/-_.~",*p))return false;
    if(*p=='/'&&(p[1]=='/'||!strncmp(p,"/../",4)||!strncmp(p,"/./",3)))return false;
  }
  return true;
}
inline bool complete(const char *typed,char (&out)[maxUrl+1]){
  const size_t n=strlen(typed);
  if(!n||n>maxUrl)return false;
  const bool index=n>=9&&!strcmp(typed+n-9,".micarepo");
  const int bytes=snprintf(out,sizeof(out),"%s%s%s",strncmp(typed,"https://",8)?"https://":"",
      typed,index?"":typed[n-1]=='/'?"index.micarepo":"/index.micarepo");
  if(bytes<0||unsigned(bytes)>maxUrl||!address(out))return false;
  for(char *p=out+8;*p&&*p!='/';++p)if(*p>='A'&&*p<='Z')*p+='a'-'A';
  return true;
}
inline bool resource(const char *url,const Item &item,char (&out)[maxUrl+80]){
  if(!address(url)||!isHex(item.digest,64))return false;
  const int path=int(strrchr(url,'/')-url);
  int wrote=snprintf(out,sizeof(out),"%.*s/data/%s.bin",path,url,item.digest);
  return wrote>0 && unsigned(wrote)<sizeof(out);
}
inline bool words(const char *s,unsigned cap){
  const size_t n=strlen(s);
  return n<=cap&&!strchr(s,'|')&&Mica::watchText(s,n);
}
inline bool source(const uint8_t *raw,size_t size,Source &out){
  if(!raw||size<6||size>4+maxName+maxUrl||memcmp(raw,"R1|",3)||memchr(raw,0,size))return false;
  auto *s=reinterpret_cast<const char *>(raw);
  const char *mid=static_cast<const char *>(memchr(s+3,'|',size-3));
  if(!mid||mid-s-3>int(maxName)||size-(mid-s)-1>maxUrl)return false;
  out={};memcpy(out.name,s+3,mid-s-3);memcpy(out.url,mid+1,size-(mid-s)-1);
  return words(out.name,maxName)&&address(out.url);
}
inline bool row(char *line,Item &item){
  char *f[11]={line};
  unsigned count=1;
  for(char *p=line;*p;++p)if(*p=='|'){
    if(count==11)return false;
    *p=0;f[count++]=p+1;
  }
  if(count!=11)return false;
  if(!strcmp(f[0],"face"))item.kind=Type::Face;
  else if(!strcmp(f[0],"pet"))item.kind=Type::Pet;
  else if(!strcmp(f[0],"app"))item.kind=Type::App;
  else return false;
  const bool pet=item.kind==Type::Pet;
  if(strlen(f[1])>12||f[1][0]<'a'||f[1][0]>'z')return false;
  for(const char *p=f[1]+1;*p;++p)if(!digit(*p)&&*p!='_'&&(*p<'a'||*p>'z'))return false;
  unsigned v,n;
  if(!number(f[2],65535,v)||!number(f[3],pet?Pet::maxBytes:12288,n)||(pet&&!Pet::packetSize(n))||
     !isHex(f[4],8)||!isHex(f[5],64)||strlen(f[6])!=1||*f[6]<'0'||*f[6]>'4'||
     !words(f[7],pet?24:22)||(*f[8]&&!words(f[8],30))||
     (strcmp(f[9],"-")&&!isHex(f[9],16))||(strcmp(f[10],"-")&&!isHex(f[10],64)))return false;
  item.revision=uint16_t(v);item.bytes=n;item.tint=uint8_t(*f[6]-'0');
  item.crc=0;
  for(char *p=f[4];*p;++p)item.crc=(item.crc<<4)|unsigned(digit(*p)?*p-'0':*p-'a'+10);
  strcpy(item.id,f[1]);strcpy(item.title,f[7]);strcpy(item.subtitle,f[8]);strcpy(item.digest,f[5]);
  return true;
}
// The caller supplies size+1 bytes of scratch space; parsing is in place.
inline bool parse(char *data,size_t size,Index &out){
  if(!data||!size||size>maxIndex||memchr(data,0,size))return false;
  data[size]=0;out.count=0;
  for(char *line=data;line<data+size;){
    char *end=strchr(line,'\n');
    if(end){*end=0;if(end!=line&&end[-1]=='\r')end[-1]=0;}
    if(line==data){
      if(strncmp(line,"MICA-REPO|1|",12)||!words(line+12,maxName))return false;
      strcpy(out.name,line+12);
    }else{
      if(out.count>=maxItems)return false;
      auto &item=out.items[out.count];
      if(!row(line,item))return false;
      for(unsigned j=0;j<out.count;j++)
        if(out.items[j].kind==item.kind&&!strcmp(out.items[j].id,item.id))return false;
      ++out.count;
    }
    if(!end)break;
    line=end+1;
  }
  return out.count!=0;
}
} // namespace Mica::Catalogue
