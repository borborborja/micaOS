#pragma once
#include <stdint.h>
#include <string.h>

namespace Mica::Buttons {
// Values 0..3 are the original schema-1 double click choices.
enum Action : uint8_t {
  Assistant, Recorder, Today, Clocks, Voice, Weather, Music, Orbit, Phone,
  Panel, Settings, Menu, Face, Quiet, Economy, None, App
};
inline bool valid(unsigned action,const char (&id)[13]) {
  if (action!=App) return action<App && !*id;
  return !id[12] && *id>='a' && *id<='z' &&
    strspn(id,"abcdefghijklmnopqrstuvwxyz0123456789_")==strlen(id);
}
enum class Gesture : uint8_t { Idle, Single, Double, Triple, Long };
// 'edge' is the debounced press event. The gap starts at release, and
// unsigned differences work across the 32-bit uptime wrap.
struct Recognizer {
  static constexpr uint32_t gap=360,threshold=950;
  uint32_t start=0,released=0;
  unsigned count=0;
  bool active=false;
  void reset(){ active=false;count=0; }
  Gesture update(uint32_t now,bool edge,bool down) {
    Gesture result=Gesture::Idle;
    if (!active && count && now-released>gap) {
      result=count==1 ? Gesture::Single : Gesture::Double;
      count=0;
    }
    if (edge) { active=true;start=now; }
    if (active) {
      if (down && now-start>=threshold) {reset();return Gesture::Long;}
      if (!down) {
        active=false;
        released=now;
        if (++count==3) {count=0;return Gesture::Triple;}
      }
    }
    return result;
  }
};
}
