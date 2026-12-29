#pragma once
#include <atomic>
#include <stdint.h>

// CST9217 reports, as read by halo_touch.cpp on the 466 × 466 Waveshare.
// The palm flag is independent of the contact count. Some revisions instead
// report two separated contacts. A single tap, drag or hold is never a cover.
namespace HaloCover {
enum class Kind:uint8_t {None, Palm, Wide};

class Detector {
  uint32_t first=0,last=0;
  bool tracking=false,fired=false;
  std::atomic<bool> blocked{false};
  std::atomic<Kind> pending{Kind::None};
  static int x(const uint8_t *p){return (int(p[1])<<4)|(p[3]>>4);}
  static int y(const uint8_t *p){return (int(p[2])<<4)|(p[3]&15);}
  static bool contact(const uint8_t *p){
    return (p[0]&15)==6 && x(p)<=466 && y(p)<=466;
  }
  static bool spread(const uint8_t *p,unsigned n){
    if(n<2 || n>5 || !contact(p) || !contact(p+7) || p[0]==p[7])return false;
    int dx=x(p)-x(p+7),dy=y(p)-y(p+7);
    return dx*dx+dy*dy>=120*120;
  }
public:
  std::atomic<bool> enabled{false};

  // Only the touch task writes timing state. Keep swallowing the trailing
  // finger when a hand is lifted, so it cannot produce a tap or wake-up.
  void quiet(uint32_t now){
    if(!blocked.load())return;
    if(now-last>85)tracking=false;
    if(now-last>=180){blocked=false;fired=false;}
  }
  bool sample(const uint8_t (&p)[15],uint32_t now){
    if(p[6]!=0xAB)return false;
    const unsigned n=p[5]&127;
    const bool palm=enabled && (p[4]&0x80);
    const bool wide=enabled && spread(p,n);
    if(!(palm||wide)){
      if(!blocked)return false;
      tracking=false;
      if(n && contact(p))last=now;
      else quiet(now);
      return true;
    }
    blocked=true;
    if(!tracking || now-last>85){first=now;tracking=true;}
    last=now;
    if(!fired && (palm || now-first>=320)){
      pending=palm?Kind::Palm:Kind::Wide;
      fired=true;
    }
    return true;
  }
  bool suppress() const {return blocked.load() || pending.load()!=Kind::None;}
  Kind take(){return pending.exchange(Kind::None);}
};
inline Detector detector;
} // namespace HaloCover
