#include <cassert>
#include <cstdio>
#include "halo_cover.h"

int main(){
  using namespace HaloCover;
  Detector d;
  uint8_t packet[15]={6,7,10,0x10,0,1,0xab,0x16,20,10,0x10};
  const uint32_t t=UINT32_MAX-200;
  packet[4]=0x80;packet[5]=0;
  assert(!d.sample(packet,10) && !d.suppress());
  d.enabled=true;
  packet[6]=0;
  assert(!d.sample(packet,11) && d.take()==Kind::None);
  packet[6]=0xab;
  assert(d.sample(packet,12) && d.take()==Kind::Palm);
  assert(d.sample(packet,44) && d.take()==Kind::None);
  packet[4]=0;packet[5]=1;
  assert(d.sample(packet,55)); // trailing finger is swallowed
  d.quiet(212);assert(d.suppress());
  d.quiet(240);assert(!d.suppress());
  for(uint32_t now=250;now<8000;now+=16){
    packet[4]=uint8_t(now&0x7f);
    assert(!d.sample(packet,now));
  }
  assert(!d.suppress() && d.take()==Kind::None);
  packet[4]=0;packet[5]=2;
  packet[7]=6;
  assert(!d.sample(packet,8100)); // repeated contact id
  packet[7]=0x16;packet[8]=10;
  assert(!d.sample(packet,8110)); // fingers too close
  packet[8]=20;
  for(unsigned i=0;i<5;i++)assert(d.sample(packet,8200+i*16));
  d.quiet(8600);assert(d.take()==Kind::None && !d.suppress());
  for(unsigned i=0;i<20;i++)assert(d.sample(packet,t+i*16));
  assert(d.take()==Kind::None);
  assert(d.sample(packet,t+320) && d.take()==Kind::Wide);
  assert(d.sample(packet,t+336) && d.take()==Kind::None);
  d.quiet(t+540);
  assert(!d.suppress());
  puts("Cover: palm without contacts, trailing finger, long press, separation, dwell, rearm and clock wrap OK");
}
