#pragma once
#include <mica_trust.h>
// The installed revision and the battery belong to this disposable guest.
// The production trust anchor and the signed release blob stay unchanged.
namespace Mica::Online {extern uint32_t testInstalled,testStack,testLow;}
namespace Casa::Radio {void fastRelay();}
extern bool onlineLowBattery;
namespace OnlineClient {
namespace U=Mica::Online;
using Phase=U::Phase;
static uint32_t epoch;
static bool selected(){
  static int chosen=-1;
  if(chosen<0){
    uint8_t header[12]{};
    chosen=mu_part && esp_partition_read(mu_part,0,header,sizeof(header))==ESP_OK &&
           !memcmp(header,"MICAOTA1",8);
    memcpy(&epoch,header+8,4);
  }
  return chosen>0;
}
#define ONLINE_CHECK(x) do{if(!(x)){esp_rom_printf("MICA FAIL online at %d step=%d phase=%d radio=%d\n",\
    __LINE__,step,int(U::view().phase),int(Mica::radio.load()));step=-1;return true;}}while(0)
static bool scenario(){
  if(!selected())return false;
  static int step;
  static uint32_t waitAt;
  if(step<0 || Mica::frames<5)return true;
  const auto v=U::view();
  if(v.phase==Phase::Downloading || v.phase==Phase::Checking)return true;
  // Read otadata once per transition. During startup and the staged wait
  // the loop runs many times per frame. Mapping and unmapping flash on
  // every iteration can stall both guest cores inside the flash lock.
  if(step==0){
    Studio::Catalog idx;
    Studio::catalog(idx);
    if(!idx.available || recordings_state()!=RecordingState::Idle)return true;
  }
  if(step==17 && millis()-waitAt<1700)return true;
  if(step>=1 && step<=16){
    esp_rom_printf("MICA OTA NET phase=%u stack=%u low=%u\n",unsigned(v.phase),unsigned(U::testStack),unsigned(U::testLow));
  }
  const auto *app=esp_ota_get_running_partition();
  ONLINE_CHECK(app && !strcmp(app->label,"app0") && app==esp_ota_get_boot_partition());
  const auto check=[](){U::request(false);};
  switch(step){
    case 0:{
      if(Mica::network().ssid[0]){
        ONLINE_CHECK(!Mica::otaPending && !strcmp(Mica::network().ssid,"Isolated"));
        esp_rom_printf("MICA OTA NET rollback retains settings\n");
        step=-1;return true;
      }
      ONLINE_CHECK(Mica::setClock(epoch) && DavClient::trustServer());
      Casa::Radio::fastRelay();
      U::request(true);ONLINE_CHECK(U::view().phase==Phase::Idle);
      check();ONLINE_CHECK(U::view().phase==Phase::Wifi);
      ONLINE_CHECK(Mica::setNetwork({"Isolated","not-a-live-network"}) && Mica::flush());
      check();break;
    }
    case 1:ONLINE_CHECK(v.phase==Phase::Missing);check();break;
    case 2:ONLINE_CHECK(v.phase==Phase::Current);U::testInstalled--;check();break;
    case 3:ONLINE_CHECK(v.phase==Phase::Invalid);check();break;
    case 4:ONLINE_CHECK(v.phase==Phase::Unreachable);check();break;
    case 5:ONLINE_CHECK(v.phase==Phase::Invalid);check();break;
    case 6:
      ONLINE_CHECK(v.phase==Phase::Available && v.revision==Mica::Trust::minimum && v.bytes>2000000);
      onlineLowBattery=true;U::request(true);
      ONLINE_CHECK(U::view().phase==Phase::Battery);
      onlineLowBattery=false;
      esp_rom_printf("MICA OTA NET current, bad signature, redirect, range and low battery rejected\n");
      check();break;
    case 7:case 9:case 11:case 13:case 15:
      ONLINE_CHECK(v.phase==Phase::Available);
      esp_rom_printf("MICA OTA NET request step=%d digest=%s\n",step,v.digest);
      U::request(true);break;
    case 8:
      ONLINE_CHECK(v.phase==Phase::Invalid); // different header on second request
      check();break;
    case 10:
      ONLINE_CHECK(v.phase==Phase::Unreachable); // truncated body
      esp_rom_printf("MICA OTA NET interruption left app0 selected\n");
      check();break;
    case 12:
      ONLINE_CHECK(v.phase==Phase::Invalid && Mica::radio==Mica::Radio::Off);
      esp_rom_printf("MICA OTA NET payload tamper detected before boot selection\n");
      check();break;
    case 14:
      ONLINE_CHECK(v.phase==Phase::Staged && v.progress==100 && Mica::radio==Mica::Radio::Update);
      U::cancel();
      ONLINE_CHECK(Mica::radio==Mica::Radio::Off && U::view().phase==Phase::Idle);
      U::restart();ONLINE_CHECK(esp_ota_get_boot_partition()==app);
      esp_rom_printf("MICA OTA NET verified, cancellation kept app0\n");
      check();break;
    case 16:
      ONLINE_CHECK(v.phase==Phase::Staged && v.progress==100);
      waitAt=millis();break;
    case 17:
      ONLINE_CHECK(v.phase==Phase::Staged);
      esp_rom_printf("MICA OTA NET approve %s size=%u\n",v.digest,unsigned(v.bytes));
      U::restart();break;
    default:ONLINE_CHECK(false);
  }
  ++step;
  return true;
}
#undef ONLINE_CHECK
}
