#pragma once
#include "device.h"
#include "portable_wire.h"
#include <Arduino.h>
#include <mutex>
#include <new>

// Handles are valid only in the current authenticated session. The watch
// cannot name an Android package, notification key or action to execute.
namespace Mica::WristAlerts {
using Portable::put;
using Portable::get;
using Portable::wipe;
constexpr unsigned side=128,pixels=side*side,limit=120,wireBytes=172;
constexpr uint8_t dismiss=1,reply=2,image=4,mirrored=128;
enum Result:uint8_t {Ok,Gone,Failed,Unlock,Unsupported,Partial,Waiting,Ready,Idle};
inline bool label(char *out,unsigned capacity,const uint8_t *input,unsigned size){
  if(size>=capacity)return false;
  unsigned i=0;
  while(i<size){
    auto first=input[i++];
    if(first<32 || first==127)return false;
    if(first<128)continue;
    if(first<194 || first>244)return false;
    unsigned n=first<224?1:first<240?2:3;
    if(n>size-i)return false;
    if((first==224 && input[i]<160) || (first==237 && input[i]>=160) ||
       (first==240 && input[i]<144) || (first==244 && input[i]>=144))return false;
    while(n--)if((input[i++]&192)!=128)return false;
  }
  memcpy(out,input,size);out[size]=0;return true;
}
inline bool decode(const uint8_t *p,unsigned n,Card &card){
  if(n<15 || n>wireBytes || p[0]!=':' || p[1]!='N' || !get(p+2) || !validTime(get(p+6)) ||
     (p[10]&~(dismiss|reply|image|Card::recovered)) || !p[11] || !p[12] || 13u+p[11]+p[12]>n)return false;
  card={};
  card.uid=get(p+2);card.utc=get(p+6);card.android=mirrored|p[10];
  const uint8_t *s=p+13;
  return label(card.action,sizeof(card.action),s,p[11]) &&
    label(card.title,sizeof(card.title),s+p[11],p[12]) &&
    label(card.body,sizeof(card.body),s+p[11]+p[12],n-13-p[11]-p[12]);
}
struct Picture {
  uint16_t data[pixels];
  unsigned w=0,h=0;
};
struct Packet {
  uint8_t bytes[6+limit]{};
  unsigned n=0;
  uint32_t epoch=0;
};
class Channel {
  std::mutex guard;
  uint32_t epoch=0,token=0,changed=0,expected=0,checksum=0;
  unsigned offset=0;
  Packet request{};
  char action=0;
  Result state=Idle;
  Picture *photo=nullptr;
  void discard(){
    if(photo){wipe(photo->data,2*photo->w*photo->h);photo->w=photo->h=0;}
    offset=expected=checksum=0;
  }
  void stop(){
    wipe(request.bytes,sizeof(request.bytes));
    request={};state=Idle;token=0;action=0;discard();
  }
  bool begin(char op,uint32_t id){
    if(!epoch || !id || state==Waiting || request.n)return false;
    stop();changed=millis();token=id;action=op;state=Waiting;
    request.bytes[0]=':';request.bytes[1]=uint8_t(op);
    put(request.bytes+2,id);
    request.epoch=epoch;request.n=6;
    return true;
  }
public:
  void session(uint32_t value){
    std::lock_guard<std::mutex> hold(guard);
    if(epoch!=value){stop();epoch=value;}
    if(state==Waiting && millis()-changed>13000){stop();state=Failed;}
  }
  bool clear(const uint32_t *ids,unsigned count){
    std::lock_guard<std::mutex> hold(guard);
    if(!ids || !count || count>cardCapacity)return false;
    for(unsigned i=0;i<count;++i){
      if(!ids[i])return false;
      for(unsigned j=0;j<i;++j)if(ids[i]==ids[j])return false;
    }
    if(!begin('D',ids[0]))return false;
    for(unsigned i=1;i<count;++i)put(request.bytes+2+4*i,ids[i]);
    request.n=2+count*4;
    return true;
  }
  bool answer(const Card &card,const char *text){
    std::lock_guard<std::mutex> hold(guard);
    const auto n=text?strlen(text):0;
    if(!(card.android&reply) || !n || n>limit || !watchText(text,n) || !begin('R',card.uid))return false;
    memcpy(request.bytes+6,text,n);request.n+=n;return true;
  }
  bool view(const Card &card){
    std::lock_guard<std::mutex> hold(guard);
    if(!(card.android&image) || !begin('P',card.uid))return false;
    if(!photo){
      void *p=ps_malloc(sizeof(Picture));
      if(!p){stop();return false;}
      photo=new(p) Picture{};
    }
    return true;
  }
  void close(){
    std::lock_guard<std::mutex> hold(guard);
    const auto old=token;
    bool cancel=action=='P' && state==Waiting && !request.n;
    stop();
    if(cancel){
      request.bytes[0]=':';request.bytes[1]='X';put(request.bytes+2,old);
      request.n=6;request.epoch=epoch;
    }
  }
  void remove(uint32_t id){
    std::lock_guard<std::mutex> hold(guard);
    if(!id || (action=='P' && token==id)){stop();state=Gone;}
  }
  bool take(Packet &out){
    std::lock_guard<std::mutex> hold(guard);
    if(!request.n)return false;
    out=request;wipe(request.bytes,sizeof(request.bytes));request.n=0;
    return true;
  }
  void failed(const Packet &item){
    std::lock_guard<std::mutex> hold(guard);
    if(item.epoch==epoch && item.bytes[1]==action && token==get(item.bytes+2)){
      stop();state=Failed;
    }
  }
  Result read(unsigned &progress,Picture *out=nullptr){
    std::lock_guard<std::mutex> hold(guard);
    progress=photo && photo->w?50*offset/(photo->w*photo->h):0;
    if(state==Ready && out && photo){
      out->w=photo->w;out->h=photo->h;
      memcpy(out->data,photo->data,2*photo->w*photo->h);
    }
    return state;
  }
  bool receive(const uint8_t *p,unsigned n,uint32_t from){
    if(!from || n<6 || n>wireBytes || p[0]!=':')return false;
    std::lock_guard<std::mutex> hold(guard);
    if(epoch!=from || state!=Waiting || request.n || get(p+2)!=token)return false;
    if(p[1]=='A' && n==8 && p[6]==uint8_t(action) && p[7]<=Partial){
      if(action=='P' && p[7]==Ok)return false;
      state=Result(p[7]);discard();return true;
    }
    if(action!='P' || !photo)return false;
    if(n==12 && p[1]=='I' && !photo->w && p[6] && p[7] && p[6]<=side && p[7]<=side){
      photo->w=p[6];photo->h=p[7];expected=get(p+8);changed=millis();return true;
    }
    if(n<=8 || p[1]!='i' || !photo->w || offset!=unsigned(p[6]+256*p[7]))return false;
    const auto length=2*photo->w*photo->h;
    if(n-8>length-offset)return false;
    memcpy(reinterpret_cast<uint8_t *>(photo->data)+offset,p+8,n-8);
    checksum=Portable::update(checksum,p+8,n-8);
    offset+=n-8;changed=millis();
    if(offset==length){
      if(checksum!=expected){discard();state=Failed;return false;}
      state=Ready;
    }
    return true;
  }
};
inline Channel channel;
} // namespace Mica::WristAlerts
