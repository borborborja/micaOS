#pragma once
#include "panel_radio.h"
#include "wifi_join.h"
#include <WiFi.h>

namespace Mica::Wireless {
struct Station {
  static bool online(){return WiFi.status()==WL_CONNECTED;}
  static void off(){WiFi.mode(WIFI_OFF);}
  uint32_t now() const{return millis();}
  void wait(unsigned ms){delay(ms);}
  bool enable(){
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    WiFi.setMinSecurity(WIFI_AUTH_WPA2_PSK);
    return WiFi.mode(WIFI_STA);
  }
  void discover(const Table &list,Candidates &found){
    PanelRadio::List scan;
    if(PanelRadio::listen(scan))
      for(unsigned i=0;i<scan.count;i++)found.observe(list,scan.rows[i].ssid,scan.rows[i].password);
  }
  void connect(const Wifi &row){WiFi.begin(row.ssid,row.password[0]?row.password:nullptr);}
  Phase phase(const Wifi &row) const{
    const auto status=WiFi.status();
    if(status==WL_CONNECTED)
      return !strcmp(WiFi.SSID().c_str(),row.ssid)?Phase::Ready:Phase::WrongNetwork;
    return status==WL_CONNECT_FAILED || status==WL_NO_SSID_AVAIL?Phase::Rejected:Phase::Connecting;
  }
  void disconnect(){WiFi.disconnect(false,false);}
};
}
