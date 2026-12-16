#pragma once
#include "model.h"

namespace Orbit {
// The horizontal axis spans two screens. One simulation owns the ball.
// Every packet carries the full score and position, so a dropped update
// never creates a second ball or duplicates a point.
struct Court {
  float x=0,y=0,vx=232,vy=135,bat[2]={},serve=.76f;
  uint8_t score[2]={};
  bool finished() const { return score[0]>=2 || score[1]>=2; }
  static float clamp(float z,float limit) { return z < -limit ? -limit : z>limit ? limit : z; }
  void step(float dt, bool solo=false) {
    if (finished() || dt<=0) return;
    if (dt>.065f) dt=.065f;
    if (serve>0) { serve-=dt; return; }
    if (solo) bat[1]=clamp(bat[1]+clamp((vx>0?y:0)-bat[1],dt*147),81);
    x+=dt*vx; y+=dt*vy;
    if (fabsf(y)>=108) {
      y=copysignf(216-fabsf(y),y);
      vy=-vy;
    }
    const int side=vx>0;
    if (fabsf(x)<314) return;
    if (fabsf(y-bat[side])<=43) {
      x=copysignf(628-fabsf(x),x);
      vx=-clamp(vx*1.072f,525);
      vy=clamp(vy*.42f+(y-bat[side])*4.8f,312);
    } else {
      ++score[1-side];
      x=y=0;
      vx=side?232:-232;
      vy=(score[0]+score[1])%2?-135:135;
      serve=.76f;
    }
  }
};
struct Hello {
  uint8_t signature[6]={'M','i','c','a','O',1};
  uint8_t key[32]{};
  bool valid() const {
    Hello h;
    return !memcmp(h.signature,signature,sizeof(signature)) && memcmp(key,h.key,sizeof(key));
  }
};
// Little-endian, fixed-width ESP32 to ESP32 wire format. No pointers or floats.
struct Frame {
  uint8_t ticket[8]{};
  uint32_t seq=0;
  int16_t x=0,y=0,paddle=0;
  uint8_t score[2]{},round=0,request=0,accepted=0,wave=0,greet=0;
  char name[25]{};
  uint8_t reserved[2]{};
  bool valid() const {
    if (!seq || accepted>1 || score[0]>2 || score[1]>2 || x < -315 || x>315 ||
        y < -109 || y>109 || paddle < -81 || paddle>81 || greet>1 || name[24]) return false;
    for (const auto *c=name;*c;c++) if (uint8_t(*c)<32) return false;
    return true;
  }
};
static_assert(sizeof(Hello)==38 && sizeof(Frame)==52,"wire format");
struct Match {
  Court court{};
  Frame peer{};
  uint8_t ticket[8]{};
  uint8_t round=0, request=0, wave=0;
  uint32_t seq=0, lastRx=0, lastWave=0, greetAt=0;
  bool host=false, accepted=false, greeting=false, mutual=false;
  bool joined() const { return accepted && peer.accepted; }
  bool playing() const { return round && !court.finished(); }
  void invite() { if (joined() && !playing() && round<254) request=round+1; }
  void greet(uint32_t now) { greeting=true; greetAt=now; ++wave; }
  Frame outgoing(const char *name) {
    Frame f{};
    memcpy(f.ticket,ticket,8);
    f.seq=++seq;
    f.accepted=accepted;
    if (!joined()) return f;
    size_t n=strnlen(name,sizeof(f.name)-1);
    memcpy(f.name,name,n);
    f.wave=wave; f.greet=greeting;
    f.request=request; f.round=round;
    f.paddle=lroundf(court.bat[host ? 0 : 1]);
    if (host) {
      f.x=lroundf(court.x); f.y=lroundf(court.y);
      memcpy(f.score,court.score,2);
    }
    return f;
  }
  bool receive(const Frame &f,uint32_t now) {
    if (memcmp(f.ticket,ticket,8) || !f.valid() || f.seq<=peer.seq) return false;
    if (f.wave!=peer.wave && joined()) lastWave=now;
    peer=f;
    lastRx=now;
    if (!joined()) return true;
    if (greeting && now-greetAt<3000 && peer.greet) mutual=true;
    court.bat[host?1:0]=peer.paddle;
    if (!host && peer.round==request && request) {
      round=peer.round;
      court.x=peer.x; court.y=peer.y;
      memcpy(court.score,peer.score,2);
    }
    return true;
  }
  void tick(uint32_t now,float dt,int paddle) {
    if (greeting && now-greetAt>=3000) greeting=false;
    if (!joined()) return;
    if (host && !playing() && request==round+1 && peer.request==request) {
      round=request;
      court=Court{};
    }
    court.bat[host?0:1]=Court::clamp(paddle,81);
    if (host && playing() && now-lastRx<330) court.step(dt);
  }
};
}
