#pragma once
#include "mini.h"
#include <new>

// MICA2 is an immutable little-endian display list, not executable machine
// code. All reads (including validation) go through this bounded cursor.
// No recursion, allocation, callbacks, network or filesystem in this VM.
namespace Scene {
constexpr unsigned maxBytes=12288,faces=4,layers=48,maxImages=8;
enum Input : uint8_t {
  Hour,Hour24,Minute,Second,Day,Month,Year,Weekday,Battery,Charging,Usb,Valid,
  Economy,Live,Ambient,Dnd,Alarm,Weather,Temperature,Condition,Language,Elapsed,Left,Linked,Inputs
};
enum Shape : uint8_t { Rect,Circle,Arc,Line,Hand,Ticks,Bar,Text,Image,Forecast,Companion };
enum Effect : uint8_t { None,Exit,Assistant,Today,Alarms,Sky,Home,Menu,App };
struct Route { Effect effect=None;char id[13]{}; };
struct Data {
  int value[Inputs]{};
  const char *names[5]={"--:--","--","--","--","--"};
};
struct Bitmap { uint8_t w=0,h=0;uint32_t color[16]{};const uint8_t *pixels=nullptr; };
struct Page {
  const uint8_t *start=nullptr,*targets=nullptr;
  uint32_t mask=0;
  uint16_t timeout=0;
  uint8_t next=0,count=0,taps=0;
};
struct Reader {
  const uint8_t *p,*end;
  bool good=true;
  const uint8_t *take(unsigned n) {
    if(!good || size_t(end-p)<n){good=false;return nullptr;}
    const auto *from=p;p+=n;return from;
  }
  unsigned byte(){const auto *b=take(1);return b?*b:0;}
  unsigned word(){const unsigned lo=byte();return lo+(byte()<<8);}
  uint32_t wide(){const uint32_t lo=word();return lo+(uint32_t(word())<<16);}
  bool read(char *out,unsigned capacity) {
    const unsigned n=byte();
    const auto *s=take(n);
    if(!s || n>=capacity || !Mica::watchText(reinterpret_cast<const char *>(s),n))return false;
    memcpy(out,s,n);out[n]=0;
    return !strpbrk(out,"|{}");
  }
  bool id(char (&out)[13]) {
    return read(out,13) && out[0]>='a' && out[0]<='z' && !strspn(out,"0123456789_") &&
      strspn(out,"abcdefghijklmnopqrstuvwxyz0123456789_")==strlen(out) &&
      strcmp(out,Mini::homeId) && strcmp(out,"constructor");
  }
};
inline float limit(float n,float lo=0,float hi=1000000) {return n<lo?lo:n>hi?hi:n;}
inline bool literal(const char *text,unsigned n,bool digits) {
  if(!n || n>80)return false;
  if(digits){for(unsigned i=0;i<n;++i)if(!strchr("0123456789:.- ",text[i])||!text[i])return false;}
  {
    for(unsigned i=0;i<n;++i)if(text[i]=='{'||text[i]=='}')return false;
    while(n && *text==' '){--n;++text;}
    while(n && text[n-1]==' ')--n;
  }
  return !n || Mica::watchText(text,n);
}
struct Node {
  uint32_t color=0;
  float x=0,y=0,opacity=100,arg[5]{};
  char text[81]{};
  uint8_t kind=0,option=0,align=0;
  bool visible=false;
};
struct Program {
  Mini::Info info;
  Mini::State initial;
  const uint8_t *end=nullptr;
  Page pages[8];
  Bitmap images[maxImages];
  uint8_t pageCount=0,imageCount=0,vars=0;
  bool face=false;
  bool valid(const Mini::State &s) const {
    if(s.page>=pageCount || (s.page && (face || pages[s.page].timeout)))return false;
    for(unsigned i=vars;i<8;i++)if(s.reg[i])return false;
    return true;
  }
  bool load(const void *source,size_t count,uint32_t crc);
};
inline bool packed(const void *p,size_t n){return p && n>=4 && !memcmp(p,"MIC2",4);}
struct Context {
  const Program &program;
  const Data &data;
  const Mini::State &state;
  bool ambient;
  uint32_t mask=0;
  bool formula(Reader &src,float &value) {
    const auto n=src.byte();
    const auto *s=src.take(n);
    if(!s || !n)return false;
    Reader r{s,s+n};
    float stack[12];
    unsigned sp=0,steps=0;
    while(r.p<r.end && r.good){
      if(++steps>40)return false;
      const unsigned op=r.byte();
      if(op<64){
        if(sp>=12)return false;
        float v;
        if(op==0)v=float(r.byte());
        else if(op==1)v=float(r.word());
        else if(op==2){
          const uint32_t raw=r.wide();
          if(raw>1000000000)return false;
          v=raw*.001f;
        }else if(op>=16 && op<16+Inputs){
          const auto id=op-16;
          if((id==Elapsed || id==Left) && program.face)return false;
          if((id==Second || id==Elapsed || id==Left) && (ambient || !program.info.seconds))return false;
          mask|=1u<<id;
          v=float(data.value[id]);
        }else if(op>=48 && op<48u+program.vars)v=float(state.reg[op-48]);
        else return false;
        stack[sp++]=v;continue;
      }
      const unsigned count=op<77?2:op<85?1:op<87?2:3;
      if(sp<count)return false;
      sp-=count;
      const float a=stack[sp],b=count>1?stack[sp+1]:0,c=count>2?stack[sp+2]:0;
      float v;
      switch(op){
        case 64:v=a+b;break;case 65:v=a-b;break;case 66:v=a*b;break;
        case 67:v=fabsf(b)<.000001f?0:a/b;break;
        case 68:v=fabsf(b)<.000001f?0:fmodf(a,b);break;
        case 69:v=a<b;break;case 70:v=a<=b;break;case 71:v=a>b;break;case 72:v=a>=b;break;
        case 73:v=a==b;break;case 74:v=a!=b;break;
        case 75:v=a!=0 && b!=0;break;case 76:v=a!=0 || b!=0;break;
        case 77:v=-a;break;case 78:v=a==0;break;case 79:v=fabsf(a);break;
        case 80:v=floorf(a);break;case 81:v=ceilf(a);break;case 82:v=roundf(a);break;
        case 83:v=sinf(a*.01745329252f);break;case 84:v=cosf(a*.01745329252f);break;
        case 85:v=a<b?a:b;break;case 86:v=a>b?a:b;break;
        case 87:v=limit(a,b,c);break;case 88:v=a!=0?b:c;break;
        default:return false;
      }
      stack[sp++]=limit(v,-1000000);
    }
    if(!r.good || sp!=1)return false;
    value=stack[0];return true;
  }
  bool caption(Reader &src,Node &out) {
    const auto count=src.byte();
    if(count==0 || count>16)return false;
    unsigned used=0,budget=0;
    for(unsigned i=0;i<count;++i) {
      const auto tag=src.byte();
      const char *text;
      char number[18];
      unsigned len;
      if(!tag) {
        len=src.byte();
        text=reinterpret_cast<const char *>(src.take(len));
        if(!text || !literal(text,len,out.option>=2))return false;
        budget+=len;
      }else if(tag<=5){
        if(out.option>=2 && tag!=1)return false;
        mask|=(1u<<Valid)|(1u<<Language)|(1u<<Hour)|(1u<<Minute)|(1u<<Day)|(1u<<Month)|(1u<<Weekday);
        constexpr unsigned maximum[]={5,24,5,5,2};
        text=data.names[tag-1];
        len=unsigned(strlen(text));
        if(len>maximum[tag-1])return false;
        budget+=maximum[tag-1];
      }else{
        float value;
        if(tag>12 || !formula(src,value))return false;
        budget+=tag>=11?12:8;
        int n;
        if(tag==10){
          const auto seconds=unsigned(limit(value));
          n=snprintf(number,sizeof(number),"%02u:%02u",seconds/60,seconds%60);
        }else if(tag>10){
          const int factor=tag==11?10:100;
          const unsigned a=unsigned(roundf(fabsf(value)*factor));
          n=snprintf(number,sizeof(number),"%s%u.%0*u",value<0?"-":"",a/factor,int(tag-10),a%factor);
        }else n=snprintf(number,sizeof(number),"%0*d",int(tag-5),int(value));
        if(n<0||unsigned(n)>=sizeof(number))return false;
        len=unsigned(n);text=number;
      }
      if(budget>80 || used+len>80)return false;
      memcpy(out.text+used,text,len);used+=len;
    }
    out.text[used]=0;
    return true;
  }
  bool layer(Reader &src,Node &out){
    out.kind=uint8_t(src.byte());out.color=src.wide();
    const auto kind=out.kind;
    if(out.color>0x1000000 || kind>Companion)return false;
    if(ambient && kind!=Arc && kind!=Line && kind!=Hand && kind!=Ticks && kind!=Text)return false;
    float visible;
    if(!formula(src,visible)||!formula(src,out.x)||!formula(src,out.y)||!formula(src,out.opacity))return false;
    out.visible=visible!=0 && out.opacity>0;
    constexpr uint8_t argc[]={3,1,4,3,4,5,5,2,1,1,1};
    for(unsigned i=0;i<argc[kind];++i)if(!formula(src,out.arg[i]))return false;
    if(kind==Ticks) {
      out.option=uint8_t(src.byte());
      if(!out.option || out.option>(ambient?12:60))return false;
    }else if(kind==Text){
      out.option=uint8_t(src.byte());out.align=uint8_t(src.byte());
      if(out.option>5 || out.align>2 || !caption(src,out))return false;
    }else if(kind==Image){
      out.option=uint8_t(src.byte());
      if(out.option>=program.imageCount)return false;
    }else if(kind==Forecast)mask|=(1u<<Weather)|(1u<<Condition);
    else if(kind==Companion)mask|=1u<<Minute;
    return src.good;
  }
  // During validation 'target' is null. A real hit edits a local copy of
  // state so a later expression sees assignments earlier in the same tap.
  bool touch(Reader &src,int x,int y,bool &hit,Mini::State *target,Route &route,uint32_t &seed,bool &jump){
    const int cx=src.word(),cy=src.word(),w=src.word(),h=src.word();
    float enabled;
    if(cx>466 || cy>466 || w<16 || h<16 || w>466 || h>466 || !formula(src,enabled))return false;
    hit=target && enabled!=0 && 2*abs(x-cx)<=w && 2*abs(y-cy)<=h;
    const auto count=src.byte();
    if(!count || count>(program.face?1u:12u))return false;
    for(unsigned i=0;i<count;++i){
      const auto action=src.byte();
      if(action>10 || program.face!=(action>=4) || (action>=2 && i+1!=count))return false;
      if(action<2) {
        const auto reg=src.byte();
        if(reg>=program.vars)return false;
        if(!action) {
          float value;
          if(!formula(src,value))return false;
          if(hit)target->reg[reg]=uint16_t(limit(value,0,65535));
        }else{
          const auto sides=src.word();
          if(!sides)return false;
          if(hit){
            if(!seed)seed=0x9e3779b9;
            seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
            target->reg[reg]=uint16_t(1+seed%sides);
          }
        }
      }else if(action==2) {
        const auto go=src.byte();
        if(go>=program.pageCount)return false;
        if(hit){target->page=uint8_t(go);jump=true;}
      }else{
        if(hit)route.effect=Effect(action-2);
        if(action==10 && !src.id(route.id))return false;
      }
    }
    return src.good;
  }
};
inline bool Program::load(const void *source,size_t count,uint32_t crc) {
  if(!packed(source,count) || count>maxBytes)return false;
  // Reinitialize in place without materializing a second program on the stack.
  this->~Program();
  new(this) Program{};
  const auto *raw=static_cast<const uint8_t *>(source);
  end=raw+count;
  Reader r{raw+4,end};
  const auto type=r.byte(),seconds=r.byte();
  if(type>1 || seconds>1)return false;
  face=!type;
  info.graphic=true;info.seconds=seconds!=0;
  info.crc=crc;info.bytes=uint16_t(count);
  info.revision=uint16_t(r.word());info.tint=uint8_t(r.byte());
  const auto *icon=r.take(8);
  if(!icon || !info.revision || info.tint>4 || !r.id(info.id) ||
     !r.read(info.title,sizeof(info.title)) || !r.read(info.subtitle,sizeof(info.subtitle)))return false;
  memcpy(info.icon,icon,8);
  bool ink=false;
  for(auto b:info.icon)ink|=b!=0;
  vars=uint8_t(r.byte());
  if(!ink || vars>8 || (face && vars))return false;
  for(unsigned i=0;i<vars;i++)initial.reg[i]=uint16_t(r.word());
  imageCount=uint8_t(r.byte());
  if(imageCount>maxImages)return false;
  for(unsigned i=0;i<imageCount;i++) {
    auto &im=images[i];
    im.w=uint8_t(r.byte());im.h=uint8_t(r.byte());
    const auto n=r.byte();
    if(!im.w || !im.h || im.w>128 || im.h>128 || n<1 || n>15)return false;
    for(unsigned j=1;j<=n;j++)if((im.color[j]=r.wide())>0xffffff)return false;
    const unsigned stride=(im.w+1)/2;
    im.pixels=r.take(stride*im.h);
    if(!im.pixels)return false;
    for(unsigned j=0;j<stride*im.h;j++){
      const unsigned pair=im.pixels[j];
      if(pair>>4>n || (pair&15)>n || ((im.w&1) && (j+1)%stride==0 && (pair&15)))return false;
    }
  }
  pageCount=uint8_t(r.byte());
  if(pageCount<1 || pageCount>(face?2:8))return false;
  Data sample;
  for(unsigned i=0;i<pageCount;i++) {
    const bool dim=face && i==1;
    auto &page=pages[i];
    page.timeout=uint16_t(r.word());page.next=uint8_t(r.byte());page.count=uint8_t(r.byte());
    if(page.timeout>3600 || (face && page.timeout) || (!page.timeout && page.next) || page.next>=pageCount ||
       !page.count || page.count>(dim?10:48))return false;
    page.start=r.p;
    Context ctx{*this,sample,initial,dim};
    unsigned ticks=0;
    for(unsigned j=0;j<page.count;j++){
      Node node;
      if(!ctx.layer(r,node))return false;
      if(node.kind==Ticks)ticks+=node.option;
    }
    page.taps=uint8_t(r.byte());page.targets=r.p;
    if(page.taps>12 || (dim && page.taps) || ticks>(dim?12u:120u))return false;
    page.mask=ctx.mask;
    for(unsigned j=0;j<page.taps;j++){
      bool hit=false,jump=false;uint32_t seed=0;Route route;
      if(!ctx.touch(r,0,0,hit,nullptr,route,seed,jump))return false;
    }
  }
  return r.good && r.p==end;
}
struct Session {
  Mini::State state{};
  uint32_t entered=0,seed=0;
  unsigned elapsed(uint32_t now) const {return (now-entered)/1000;}
  void clock(const Program &p,Data &data,uint32_t now) const {
    const unsigned t=elapsed(now),limitSec=p.pages[state.page].timeout;
    data.value[Elapsed]=int(t>1000000?1000000:t);
    data.value[Left]=limitSec>t?int(limitSec-t):0;
  }
  bool tick(const Program &p,uint32_t now){
    const auto &page=p.pages[state.page];
    if(!page.timeout || elapsed(now)<page.timeout)return false;
    state.page=page.next;entered=now;return true;
  }
  bool tap(const Program &p,const Data &data,int x,int y,uint32_t now,Route &route){
    if(x<0 || x>465 || y<0 || y>465 || state.page>=p.pageCount)return false;
    const auto &page=p.pages[state.page];
    Reader reader{page.targets,p.end};
    auto next=state;
    Context ctx{p,data,next,false};
    for(unsigned i=0;i<page.taps;i++){
      bool hit=false,jump=false;Route result;
      if(!ctx.touch(reader,x,y,hit,&next,result,seed,jump))return false;
      if(hit){
        route=result;
        if(jump)entered=now;
        state=next;
        return true;
      }
    }
    return false;
  }
};
} // namespace Scene
