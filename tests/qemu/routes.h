#pragma once
#include "src/wifi_station.h"
// Exercise the real two-core application, station ownership and persistent
// settings. The paired phone and the access points are synthetic.
namespace RouteLab {
namespace C=Mica::Connections;
namespace Net=Mica::Wireless;
using Mica::Radio;
#define ROUTE_CHECK(x) do{if(!(x)){esp_rom_printf("MICA FAIL route step=%u line=%d radio=%u\n",stage,__LINE__,unsigned(Mica::radio.load()));stage=99;return true;}}while(0)
static bool changeWifi(bool enabled){
  const auto saved=Net::read();
  int positions[]={0,1};
  uint8_t bytes[Net::maximum];
  const auto n=Net::encode(bytes,saved,positions,2,enabled,nullptr);
  Net::View out;
  return n && !Net::update(bytes,n,out,true);
}
static bool scenario(){
  static const bool test=[](){
    char name[8];
    return mu_part && esp_partition_read(mu_part,0,name,8)==ESP_OK && !memcmp(name,"ROUTETST",8);
  }();
  if(!test)return false;
  selected=true;
  static unsigned stage;
  static uint32_t mark;
  const auto now=millis();
  if(stage==99 || Mica::frames<5){delay(5);return true;}
  const auto v=Net::read();
  switch(stage){
    case 0:
      if(v.count){
        ROUTE_CHECK(v.enabled && v.count==2 && !strcmp(v.names[0].ssid,"Casa") && C::order==C::Order::Wifi);
        away=true;stage=11;break;
      }
      ROUTE_CHECK(C::order==C::Order::Manual && Mica::acquire(Radio::Phone));
      mobile=C::Mobile::Linked;C::order=C::Order::Bluetooth;
      ROUTE_CHECK(Mica::setNetwork({"Taller","test-only"}) && Mica::setNetwork({"Casa","test-only"}));
      away=true;mark=now;stage=1;break;
    case 1:
      ROUTE_CHECK(!starts && !C::working && !C::associated);
      if(now-mark<3000)return true;
      mobile=C::Mobile::Waiting;mark=now;stage=2;break;
    case 2:
      if(now-mark<12000)ROUTE_CHECK(!attempts);
      if(C::working || !C::associated)return true;
      ROUTE_CHECK(v.last==2 && v.state==Net::Link::Connected && attempts==1 && Mica::radio==Radio::Phone);
      esp_rom_printf("MICA ROUTE fallback Taller after %u ms\n",unsigned(now-mark));
      mobile=C::Mobile::Linked;stage=3;break;
    case 3:
      ROUTE_CHECK(!connected && !C::associated && stops==1 && Mica::radio==Radio::Phone);
      esp_rom_printf("MICA ROUTE Bluetooth restored\n");
      C::order=C::Order::Wifi;home=true;stage=4;break;
    case 4:
      if(C::working || !C::associated)return true;
      ROUTE_CHECK(v.last==1 && starts==2 && C::preferWifi());
      connected=false;home=false;mark=now;stage=5;break;
    case 5:
      if(C::working || v.last!=2 || !C::associated)return true;
      ROUTE_CHECK(now-mark<5000 && starts==3);
      esp_rom_printf("MICA ROUTE preferred Casa lost, moved to Taller\n");
      ROUTE_CHECK(changeWifi(false));stage=6;break;
    case 6:
      ROUTE_CHECK(!v.enabled && !connected && !C::associated);
      hold=true;ROUTE_CHECK(changeWifi(true));stage=7;break;
    case 7:
      if(!C::working || attempts<4)return true;
      Mica::wifiPending=true;stage=8;break;
    case 8:
      if(C::working)return true;
      ROUTE_CHECK(!connected && !C::associated);
      Mica::release();mobile=C::Mobile::Off;hold=false;Mica::wifiPending=false;
      stage=9;break;
    case 9:
      if(C::working || !C::associated)return true;
      ROUTE_CHECK(Mica::acquire(Radio::Voice));
      ROUTE_CHECK(Net::join([]{return false;},1000) && starts==5 && !C::associated);
      Net::leave();Mica::release();stage=10;break;
    case 10:
      if(C::working || !C::associated)return true;
      ROUTE_CHECK(Mica::acquire(Radio::Home));
      ROUTE_CHECK(!Net::join([]{return false;},100,"Casa"));
      Net::leave();Mica::release();
      esp_rom_printf("MICA ROUTE pause, cancellation, reuse and restricted SSID OK\n");
      stage=99;break;
    case 11:
      if(C::working || !C::associated)return true;
      ROUTE_CHECK(v.last==2 && Mica::radio==Radio::Off);
      esp_rom_printf("MICA ROUTE order and known networks restored on boot without phone\n");
      stage=99;break;
  }
  return true;
}
#undef ROUTE_CHECK
}
