#pragma once
#include "connections.h"
#include <atomic>
#include <stddef.h>
#include <stdint.h>
#include <cstring>

namespace Phone::Lan {
constexpr uint16_t port=41482;
constexpr unsigned maxPayload=247;
constexpr unsigned maxCertificate=512;
// Host byte order. No routed addresses, multicast or broadcast peers.
inline bool nearby(uint32_t here,uint32_t mask,uint32_t remote){
  const uint32_t host=~mask;
  return mask && host>=3 && !(host&(host+1)) && (here&mask)==(remote&mask) &&
         here!=remote && (remote&host) && (remote&host)!=host &&
         (remote>>24) && (remote>>24)!=127 && (remote>>24)<224;
}
struct Frame {
  uint8_t kind=0,size=0,data[maxPayload+1]{};
  bool valid() const {
    return (kind=='W' && size && size<=maxPayload) || ((kind=='G'||kind=='P') && !size);
  }
};
static_assert(offsetof(Frame,data)==2);

// Single producer (authenticated GATT writes), single consumer (loop).
// A partial public certificate cannot be finished from a different session.
struct Enrollment {
  uint8_t cert[maxCertificate]{},setting=0;
  uint16_t used=0,total=0;
  uint32_t epoch=0;
  std::atomic<bool> pending{false};
  bool append(const uint8_t *p,size_t n,uint32_t ticket){
    if(pending || !ticket || n<8 || n>172 || p[0]!='&' || p[1]!='+' || p[2]>100)return false;
    const unsigned size=p[3]|(p[4]<<8),at=p[5]|(p[6]<<8);
    if(size>sizeof(cert) || at+n-7>size)return false;
    if(!at){
      used=0;total=size;epoch=ticket;setting=p[2];
    }
    if(at!=used || epoch!=ticket || total!=size || setting!=p[2])return false;
    memcpy(cert+at,p+7,n-7);
    used+=n-7;
    if(used==total)pending=true;
    return true;
  }
};

// The only owner of the TLS context is the socket worker. Application commands
// are consumed on loop(), just like the other radio and storage transitions.
// Each command needs an ACK before another can be sent. A closing session
// cannot publish queued notifications into its successor.
struct Channel {
  enum State:uint8_t {Idle,Offered,Active,Closing};
  std::atomic<State> state{Idle};
  std::atomic<bool> run{false},listening{false},pending{false},preferBle{false},announce{false};
  std::atomic<uint32_t> epoch{0};
  Frame request;
  uint8_t result=0;
  struct Notice {Frame frame;bool locked;};
  static constexpr unsigned slots=24;
  Notice queue[slots];
  std::atomic<uint8_t> in{0},out{0};
  std::atomic_flag producer=ATOMIC_FLAG_INIT;
  bool active() const {return run && state==Active;}
  bool post(const void *p,size_t n,uint32_t ticket,bool allowLocked){
    if(!n || n>maxPayload || !ticket || producer.test_and_set())return false;
    const auto at=in.load();
    const auto next=(at+1)%slots;
    bool ok=active() && ticket==epoch && next!=out;
    if(ok){
      auto &b=queue[at];
      b.locked=allowLocked;b.frame.kind='N';b.frame.size=n;
      memcpy(b.frame.data,p,n);
      in=next;
    }
    producer.clear();
    return ok;
  }
  bool pop(Frame &dest,bool locked){
    while(out!=in){
      const uint8_t at=out.load();
      const auto &b=queue[at];
      bool ok=!locked || b.locked;
      if(ok)dest=b.frame;
      out=(at+1)%slots;
      if(ok)return true;
    }
    return false;
  }
  // Neither task is permitted to reuse these slots until the phone has
  // released the session and the last publisher is out of the ring.
  bool reset(){
    if(producer.test_and_set())return false;
    epoch=0;in=out=0;pending=false;
    memset(request.data,0,sizeof(request.data));
    for(auto &b:queue)memset(b.frame.data,0,sizeof(b.frame.data));
    producer.clear();
    return true;
  }
};
}
