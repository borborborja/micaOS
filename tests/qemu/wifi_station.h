#pragma once
// QEMU has no RF controller. Only the test sketch receives this driver.
#include "panel_radio.h"
#include "wifi_join.h"
#include <Arduino.h>
namespace RouteLab {
inline bool selected;
inline Mica::Connections::Mobile mobile=Mica::Connections::Mobile::Off;
inline std::atomic<unsigned> attempts,starts,stops;
inline std::atomic<bool> connected,home,away,hold;
inline char ssid[33];
}
namespace Mica::Wireless {
struct Station {
  static bool online(){return RouteLab::connected;}
  static void off(){RouteLab::connected=false;++RouteLab::stops;}
  uint32_t now() const{return millis();}
  void wait(unsigned ms){delay(ms);}
  bool enable(){++RouteLab::starts;return RouteLab::selected;}
  void discover(const Table &list,Candidates &found){
    if(RouteLab::away)found.observe(list,"Taller",true);
    if(RouteLab::home)found.observe(list,"Casa",true);
  }
  void connect(const Wifi &row){
    ++RouteLab::attempts;
    strlcpy(RouteLab::ssid,row.ssid,sizeof(RouteLab::ssid));
    RouteLab::connected=(!strcmp(row.ssid,"Casa") && RouteLab::home) ||
                        (!strcmp(row.ssid,"Taller") && RouteLab::away);
  }
  Phase phase(const Wifi &row) const{
    if(RouteLab::hold)return Phase::Connecting;
    if(!online())return Phase::Rejected;
    return strcmp(row.ssid,RouteLab::ssid)?Phase::WrongNetwork:Phase::Ready;
  }
  void disconnect(){RouteLab::connected=false;}
};
}
