#pragma once
#include "src/casa_link.h"

namespace HomeClient {
using namespace Casa;
constexpr auto source=Studio::Link::Phone;
static unsigned offset=12;
static bool install(char type) {
  uint32_t n;
  if(esp_partition_read(mu_part,offset,&n,4)!=ESP_OK || n>Casa::maxBytes)return false;
  auto *data=static_cast<uint8_t *>(ps_malloc(n));
  if(!data || esp_partition_read(mu_part,offset+4,data,n)!=ESP_OK)return false;
  offset+=4+n;
  const auto crc=Studio::checksum(data,n);
  char frame[14+Studio::chunkSize];
  snprintf(frame,sizeof(frame),"@+15223344%c%04x%08x",type,unsigned(n),unsigned(crc));
  bool ok=Studio::input(source,frame,23);
  for(unsigned i=0;ok && i<n;i+=Studio::chunkSize) {
    auto part=min(unsigned(Studio::chunkSize),unsigned(n-i));
    snprintf(frame,sizeof(frame),"@:15223344%04x",i);
    memcpy(frame+14,data+i,part);
    ok=Studio::input(source,frame,14+part);
  }
  wipe(data,n);free(data);
  if(!ok || !Studio::input(source,"@=15223344",10))return false;
  char answer[Studio::replySize];
  Studio::poll();
  if(!Studio::response(source,answer) || strcmp(answer,"@15223344?"))return false;
  delay(485);
  if(!Studio::decide(0x15223344,true))return false;
  Studio::poll();
  return Studio::response(source,answer) && !strcmp(answer,"@15223344+");
}
static Report report;
static bool wait(Stage target) {
  const auto since=millis();
  do{
    delay(25);
    snapshot(report);
    // Idle expiry publishes Done before the worker releases TLS and the radio.
    // Wait for that handoff, but fail immediately if we missed Ready.
    if(report.stage==target && (target!=Stage::Done || !running()))return true;
    if(report.stage==Stage::Done && target!=Stage::Done)return false;
  }while(millis()-since<35000);
  return false;
}
static bool launch() {
  Studio::close();
  View view;
  return install('H') && Studio::homeSlot(true)==0 && Studio::openHome(0,view) && start();
}
static bool video(unsigned which,bool still,bool fallback) {
  auto *pipe=Video::Feed::make(which);
  if(!pipe)return false;
  if(!start(pipe)){pipe->drop();return false;}
  uint16_t colors[3]{};
  unsigned count=0,last=0;
  bool valid=true;
  const auto since=millis();
  while(count<(still?2:3) && running() && millis()-since<15500) {
    delay(20);
    const auto *frame=pipe->pull();
    if(!frame || last==frame->stamp)continue;
    last=frame->stamp;
    auto color=__builtin_bswap16(frame->pixels[frame->width*frame->height/2+frame->width/2]);
    esp_rom_printf("MICA CAMERA %u frame=%u %ux%u color=%04x still=%d fallback=%d\n",which,last,
       unsigned(frame->width),unsigned(frame->height),unsigned(color),int(frame->still),int(pipe->fallback.load()));
    valid=valid && frame->width==(still?400:320) && frame->height==(still?300:240) && frame->still==still &&
          pipe->fallback==fallback && ((color&0xf000) || (color&0x0700) || (color&0x001e));
    if(!count || colors[count-1]!=color)colors[count++]=color;
  }
  snapshot(report);
  const bool passed=valid && count==(still?2:3) && report.stage==Stage::Video;
  pipe->abort=true;
  cancel();
  pipe->drop();
  const auto end=millis();
  while(running() && millis()-end<6000)delay(20);
  esp_rom_printf("MICA CAMERA stop=%u count=%u stage=%d issue=%d low=%u\n",unsigned(millis()-end),count,
       int(report.stage),int(report.issue),unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)));
  return passed && !running() && Mica::radio==Mica::Radio::Off;
}
#define HOME_CHECK(expr) do {if(!(expr)) {esp_rom_printf("MICA FAIL home line=%d stage=%u done=%u issue=%u value=%u radio=%d\n",__LINE__,unsigned(report.stage),report.done,unsigned(report.issue),unsigned(report.values[0].issue),int(Mica::radio.load()));return true;}}while(0)
static bool scenario(){
  static int runningTest=-1;
  static uint32_t epoch;
  if(runningTest<0) {
    uint8_t header[12]={};
    runningTest=mu_part && esp_partition_read(mu_part,0,header,sizeof(header))==ESP_OK && !memcmp(header,"MICACASA",8);
    memcpy(&epoch,header+8,4);
  }
  if(!runningTest)return false;
  if(runningTest==2 || Mica::frames<5 || recordings_state()!=RecordingState::Idle){delay(15);return true;}
  runningTest=2;
  HOME_CHECK(Mica::setClock(epoch));
  esp_rom_printf("MICA HOME starting clock=%u\n",unsigned(epoch));
  HOME_CHECK(install('A') && launch());
  HOME_CHECK(wait(Stage::Ready));
  HOME_CHECK(report.done==4 && report.values[0].power==0 && report.values[0].issue==Issue::Ok);
  HOME_CHECK(!strcmp(report.values[1].text,"21.7") && !strcmp(report.values[1].unit,"°C"));
  HOME_CHECK(report.values[2].issue==Issue::Unavailable && report.values[3].issue==Issue::Missing);
  HOME_CHECK(!change(1,true) && !change(0,false) && change(0,true) && !change(0,true));
  HOME_CHECK(wait(Stage::Ready) && report.changed==0 && report.values[0].power==1 && report.issue==Issue::Ok);
  esp_rom_printf("MICA HOME TLS, sensor, unavailable, missing, single POST and readback ON\n");
  HOME_CHECK(change(0,false) && wait(Stage::Ready) && report.values[0].power==0 && report.issue==Issue::Ok);
  esp_rom_printf("MICA HOME verified OFF internal=%u low=%u\n",unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)));
  HOME_CHECK(wait(Stage::Done) && Mica::radio==Mica::Radio::Off);
  HOME_CHECK(launch() && wait(Stage::Ready) && change(0,true) && wait(Stage::Done) && report.issue==Issue::Access);
  esp_rom_printf("MICA HOME read-only denied, radio released\n");
  HOME_CHECK(launch() && wait(Stage::Done) && report.issue==Issue::Access);
  esp_rom_printf("MICA HOME revoked denied\n");
  HOME_CHECK(launch() && wait(Stage::Done) && report.issue==Issue::Certificate);
  esp_rom_printf("MICA HOME wrong CA denied\n");
  Studio::close();
  View profile;
  HOME_CHECK(install('H') && Studio::openHome(0,profile) && profile.count==3);
  HOME_CHECK(start() && wait(Stage::Ready) && report.done==3);
  for(unsigned i=0;i<3;i++)HOME_CHECK(!report.values[i].at && !change(i,true));
  cancel();
  const auto stoppingAt=millis();
  while(running() && millis()-stoppingAt<6000)delay(20);
  HOME_CHECK(!running() && Mica::radio==Mica::Radio::Off);
  const auto freeBefore=ESP.getFreePsram();
  HOME_CHECK(video(0,false,false));
  HOME_CHECK(video(1,true,true));
  HOME_CHECK(video(2,true,false));
  HOME_CHECK(ESP.getFreePsram()+16384>=freeBefore);
  Studio::close();
  HOME_CHECK(install('H') && Studio::openHome(0,profile));
  auto *unauthorized=Video::Feed::make(0);
  HOME_CHECK(unauthorized && start(unauthorized));
  HOME_CHECK(wait(Stage::Done) && report.issue==Issue::Access && !unauthorized->fallback && !unauthorized->pull());
  unauthorized->drop();
  esp_rom_printf("MICA CAMERA PASS motion, JPEG fallback, still mode, release, revoked camera denied, PSRAM before=%u after=%u\n",
                 unsigned(freeBefore),unsigned(ESP.getFreePsram()));
  Studio::close();
  Studio::Catalog idx;
  Studio::catalog(idx);
  char cmd[24],answer[Studio::replySize];
  snprintf(cmd,sizeof(cmd),"@-152233440%08x",unsigned(idx.apps[0].crc));
  HOME_CHECK(Studio::input(source,cmd,19));
  Studio::poll();delay(500);HOME_CHECK(Studio::decide(0x15223344,true));
  Studio::poll();
  HOME_CHECK(Studio::response(source,answer) && !strcmp(answer,"@15223344+") &&
             Studio::homeSlot()<0 && !LittleFS.exists("/.mica-0") && !LittleFS.exists("/.mica-new"));
  HOME_CHECK(heap_caps_check_integrity_all(true));
  esp_rom_printf("MICA HOME PASS profile removed, stack=%u\n",unsigned(uxTaskGetStackHighWaterMark(nullptr)));
  return true;
}
} // namespace HomeClient
