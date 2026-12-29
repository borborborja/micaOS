#pragma once
#include "device.h"
#include "screen_code.h"
#include "screen_sleep.h"
#include <Preferences.h>
#include <stdio.h>

namespace Phone {
// Save the identity established by the encrypted bond, never an address from
// advertising or the Android application. This record is separate from the
// preferences exported by the web and USB managers.
struct Peer {
  enum Policy : uint8_t { Off, Last, Always };
  uint8_t type=0, address[6]={};
  Policy policy=Off;
  bool valid() const {
    uint8_t bits=0;
    for(auto byte:address)bits|=byte;
    return bits && type<=1 && (policy==Last || policy==Always);
  }
  bool operator==(const Peer &other) const {
    return valid() && type==other.type && !memcmp(address,other.address,sizeof(address));
  }
  static Peer load(){
    Preferences store;
    Peer result;
    if(store.begin("mica-pocket",true)){
      if(store.getBytesLength("peer")==sizeof(result) &&
         store.getBytes("peer",&result,sizeof(result))!=sizeof(result))result={};
      store.end();
    }
    return result;
  }
  bool save(){
    Preferences store;
    if(!store.begin("mica-pocket",false))return false;
    bool ok=store.putBytes("peer",this,sizeof(*this))==sizeof(*this);
    store.end();
    return ok;
  }
};
static_assert(sizeof(Peer)==8);

// Only this list of single-setting writes and the existing appearance
// messages are available in pocket mode. No serialized Options, secrets,
// clock changes, file transfers or arbitrary Studio actions.
inline bool setDisplay(const char *s,size_t n){
  if(n<3 || n>5 || s[0]!='S' || (n>3 && s[1]!='v'))return false;
  unsigned v=0;
  for(size_t i=2;i<n;i++){
    if(s[i]<'0' || s[i]>'9')return false;
    v=v*10+s[i]-'0';
  }
  auto o=Mica::options();
  switch(s[1]){
    case 'c':
      if(v>1)return false;
      Mica::Screen::coverToSleep=v!=0;
      return true;
    case 'r':
      if(v>1 || !Mica::Screen::sensorReady)return false;
      Mica::Screen::raiseToWake=v!=0;
      return true;
    case 'a':if(v>1)return false;o.aod=v;break;
    case 'i':if(v>=5)return false;o.idle=v;break;
    case 'd':if(v>=5)return false;o.dark=v;break;
    case 'q':if(v>1)return false;o.dnd=v;break;
    case 'e':if(v>1)return false;o.economy=v;break;
    case 'g':if(v>=Mica::SwipeCount)return false;o.swipes=v;break;
    case 'v':if(v>100)return false;o.volume=v;break;
    case 'b':if(v>Mica::brightnessSteps)return false;Mica::brightness=v;return true;
    default:return false;
  }
  if(!o.valid())return false;
  Mica::change(o);
  return true;
}
inline void describeDisplay(char (&out)[24],bool permanent){
  const auto o=Mica::options();
  snprintf(out,sizeof(out),"S1%d%d%d%d%d%d%d%d%d%03d",int(permanent),int(Mica::locked.load()),
      o.aod,o.idle,o.dark,o.dnd,o.economy,o.swipes,Mica::brightness.load(),o.volume);
}
// A separate extension keeps the existing S1 report byte-for-byte compatible.
// The lock delay is informational. Only the watch can change it.
inline void describeSleep(char (&out)[6]){
  using namespace Mica::Screen;
  char index='-';
  const auto minutes=lockMinutes.load();
  if(gate.enabled())for(unsigned i=0;i<sizeof(delays);++i)if(delays[i]==minutes)index=char('0'+i);
  out[0]='S';out[1]='2';out[2]=raiseToWake?'1':'0';out[3]=sensorReady?'1':'0';out[4]=index;out[5]=0;
}
}
