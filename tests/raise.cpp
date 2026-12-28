#include "halo_raise.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace {
using HaloRaise::Probe;
struct Bus {
  int failAt=-1,operations=0;
  bool offline=false,stuck=false;
  uint8_t reg[128]{},sample[12]{};
  Bus(){reg[2]=0x48;reg[3]=0x2C;reg[8]=1;reg[0x0B]=150;}
  bool transfer(){return !offline && ++operations!=failAt;}
  bool write(unsigned address,uint8_t v){
    if(!transfer())return false;
    if(address==0x60){
      assert(v==0xB0);
      std::memset(reg,0,sizeof(reg));
      reg[0x4D]=0x80;
    }
    if(address==0x0A){
      assert(reg[8]==0 && reg[2]==0x40);
      reg[0x2D]=v && !stuck?0x80:0;
    }
    if(address==8 && v==3)assert(reg[3]==0x26 && reg[4]==0x56 && reg[0x0B]==0);
    if(address==8 && v==1)assert(reg[3]==0x2C && reg[0x0B]==150 && reg[0x0C]==0xA0);
    reg[address]=v;
    return true;
  }
  bool read(unsigned address,uint8_t *p,int n){
    if(!transfer())return false;
    if(address==0x35){
      assert(n==12 && reg[8]==3 && reg[0x2D]==0);
      std::memcpy(p,sample,12);
    }else{
      assert(n==1 && (address==0x2D || address==0x4D));
      *p=reg[address];
    }
    return true;
  }
  void reading(float ax,float az,float gx=0,float gy=0,float gz=0){
    int i=0;
    for(float v:{ax,0.f,az,gx,gy,gz}){
      const auto value=uint16_t(int16_t(v*(i<6?4096.f:64.f)));
      sample[i++]=uint8_t(value);
      sample[i++]=uint8_t(value>>8);
    }
  }
};
enum Path {Still,Left,Right,Pickup,Walking,Vertical,Twist,Impact,Desk,Warming,Bump};
int attempt(Bus &bus,Path path,uint32_t step=17,unsigned cancel=5000,uint32_t start=0){
  Probe p;
  assert(p.start(start) && !p.start(start));
  int accepted=0;
  unsigned ms=0;
  for(;ms<2500 && p.busy();ms+=step){
    const unsigned elapsed=start+ms-p.since;
    const float progress=elapsed<340?elapsed/340.f:1.f;
    const float radians=progress*1.1f;
    const float speed=progress==1.f?0:185;
    switch(path){
      case Still:bus.reading(0,1);break;
      case Warming:
        if(elapsed<95){bus.reading(0,0);break;}
        [[fallthrough]];
      case Left:bus.reading(std::cos(radians),std::sin(radians),speed);break;
      case Right:bus.reading(-std::cos(radians),-std::sin(radians),0,-speed);break;
      case Pickup:bus.reading(0,elapsed<145?1.18f:elapsed<320?1.f:elapsed<455?.78f:1.f);break;
      case Walking:bus.reading(.97f,.15f,elapsed%240>120?-93:93);break;
      case Vertical:bus.reading(.97f,.15f,speed);break;
      case Twist:bus.reading(0,1,0,0,speed);break;
      case Impact:bus.reading(0,elapsed<130?3.5f:1.f,speed);break;
      case Desk:bus.reading(0,elapsed<85?1.23f:1.f,elapsed<117?35:0);break;
      case Bump:bus.reading(0,elapsed<82?1.18f:elapsed<141?.8f:1.f);break;
    }
    if(p.tick(bus,start+ms,ms<cancel)){
      assert(ms<cancel && ms<900 && !accepted);
      accepted++;
    }
  }
  assert(!p.busy() && ms<2400);
  if(bus.offline || bus.stuck)assert(p.failed && !p.start(start));
  else assert(!p.failed && bus.reg[2]==0x48 && bus.reg[8]==1 && bus.reg[0x0B]==150);
  return accepted;
}
}
int main(){
  Bus initial;
  std::memset(initial.reg,0,sizeof(initial.reg));
  Probe setup;
  setup.restoring=true;
  assert(setup.stop(initial,0));
  for(unsigned ms=5;ms<=150 && setup.busy();ms+=5)assert(!setup.tick(initial,ms,false));
  assert(!setup.busy() && !setup.failed && initial.reg[2]==0x48 && initial.reg[8]==1);
  for(unsigned dt:{10,17,25,33,45,50}){
    for(auto path:{Left,Right,Pickup,Warming}){
      Bus bus;
      assert(attempt(bus,path,dt,5000,UINT32_MAX-270)==1);
    }
    for(auto path:{Still,Walking,Vertical,Twist,Impact,Desk,Bump}){
      Bus bus;
      assert(!attempt(bus,path,dt));
    }
  }
  for(unsigned cancel=0;cancel<385;cancel+=17){
    Bus bus;
    assert(!attempt(bus,Right,17,cancel));
  }
  Bus total;
  assert(attempt(total,Left)==1);
  for(int failure=1;failure<=total.operations;failure++){
    Bus bus;bus.failAt=failure;
    attempt(bus,Left);
    // The following gesture must still be possible.
    assert(attempt(bus,Right)==1);
  }
  Bus missing,timeout;
  missing.offline=timeout.stuck=true;
  assert(!attempt(missing,Left) && !attempt(timeout,Right));
  std::puts("Raise · wrist, straight lift, shake rejection, cancellation, I2C recovery and wrap OK");
}
