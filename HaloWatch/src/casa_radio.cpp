#include "casa_radio.h"
#include <WiFi.h>
namespace Casa::Radio {
Issue join(const Profile &profile,bool (*stopping)()) {
  const auto wifi=Mica::network();
  if(!wifi.ssid[0])return Issue::Wifi;
  // HTTP is explicit opt-in, bound to the provisioned network name and a
  // literal RFC 1918 address. Never resolve a name for cleartext traffic.
  if(!profile.view.tls && profile.wifi!=(Studio::checksum(wifi.ssid,strlen(wifi.ssid))|1u))return Issue::Network;
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  WiFi.begin(wifi.ssid,wifi.password[0]?wifi.password:nullptr);
  const auto start=millis();
  while(!stopping() && WiFi.status()!=WL_CONNECTED && millis()-start<11000)delay(40);
  if(stopping())return Issue::Cancelled;
  if(WiFi.status()!=WL_CONNECTED)return Issue::Wifi;
  if(!profile.view.tls) {
    auto number=[](IPAddress ip){return uint32_t(ip[0])<<24 | uint32_t(ip[1])<<16 | uint32_t(ip[2])<<8 | ip[3];};
    const auto mask=number(WiFi.subnetMask()),local=number(WiFi.localIP());
    uint32_t host;
    if(!ipv4(profile.view.host,host) || !privateAddress(host) || !mask ||
       (local&mask)!=(host&mask) || host==local || (host|mask)==UINT32_MAX || !(host&~mask))return Issue::Network;
  }
  if(profile.view.tls && !Mica::validTime(time(nullptr)) && !Mica::ensureClock(6000))return Issue::Clock;
  return Issue::Ok;
}
void leave(){WiFi.disconnect(true,false);}
} // namespace Casa::Radio
