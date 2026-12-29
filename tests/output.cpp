#include <cassert>
#include <cstring>
#include "halo_output.h"
using namespace HaloOutput;
int main() {
  Receipt receipt;
  std::atomic<uint32_t> position{360};
  receipt.position=&position;
  int16_t mono[3]={-32768,1234,32767},stereo[8],sink[8];
  int16_t wanted[8]={-32768,-32768,1234,1234,32767,32767,0,0};
  size_t offset=0;
  track(receipt);
  assert(receipt.inFlight);
  auto fault=send(stereo,mono,3,[&](const uint8_t *p,size_t left,size_t &sent){
    assert(left+offset==sizeof(sink));
    sent=offset==0?6:left;
    memcpy(reinterpret_cast<uint8_t *>(sink)+offset,p,sent);
    offset+=sent;
    return true;
  });
  assert(fault==Fault::None && !memcmp(sink,wanted,sizeof(wanted)));
  assert(position==360);
  complete(3,fault);
  assert(receipt.frames==3 && !receipt.inFlight && receipt.fault==Fault::None && position==363);
  complete(256,Fault::Transport); // an unrelated sound
  assert(receipt.frames==3 && receipt.fault==Fault::None);
  int attempts=0;
  auto stalled=[&](const uint8_t *,size_t,size_t &){++attempts;return true;};
  track(receipt);
  complete(3,send(stereo,mono,3,stalled));
  assert(receipt.frames==3 && position==363 && receipt.fault==Fault::Incomplete && attempts==3);
  assert(send(stereo,mono,5,stalled)==Fault::Transport && attempts==3);
  receipt.reset();
  track(receipt);
  complete(3,send(stereo,mono,3,[](const uint8_t *,size_t,size_t &){return false;}));
  assert(!receipt.inFlight && receipt.fault==Fault::Transport && !receipt.frames && position==363);
  receipt.reset();
  track(receipt);
  complete(1,Fault::Amplifier);
  assert(!receipt.inFlight && receipt.fault==Fault::Amplifier && !receipt.frames && position==363);
}
