#pragma once
#pragma push_macro("DP")
#undef DP
#include <esp_crt_bundle.h>
#pragma pop_macro("DP")

// Test image only. The disposable flash contains a clock, a Y request and
// the public key for an ephemeral TLS authority specific to this run.
namespace DavClient {
namespace B=VoiceBackup;
static uint32_t epoch;
static bool selected(){
  static int chosen=-1;
  if(chosen<0){
    uint8_t header[12]{};
    chosen=mu_part && esp_partition_read(mu_part,0,header,sizeof(header))==ESP_OK &&
           !memcmp(header,"MICADAV1",8);
    memcpy(&epoch,header+8,4);
  }
  return chosen>0;
}
static bool reserve(){
  // Inject memory pressure on both boots of the second run. Reserve in
  // separate chunks so the test exercises the internal heap allocator too.
  uint32_t kb=0;
  if(esp_partition_read(mu_part,2044,&kb,4)!=ESP_OK || (kb && kb!=40))return false;
  for(unsigned i=0;i<kb;i+=4)
    if(!heap_caps_calloc(1,4096,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT))return false;
  esp_rom_printf("MICA DAV stress reserve KiB=%u\n",unsigned(kb));
  return true; // intentionally held for this isolated guest's lifetime
}
static bool trustServer(){
  uint32_t length=0;
  if(esp_partition_read(mu_part,2048,&length,4)!=ESP_OK || length<16 || length>512)return false;
  auto *bundle=static_cast<uint8_t *>(ps_malloc(length));
  // IDF holds a pointer to the bundle for the lifetime of this guest.
  return bundle && esp_partition_read(mu_part,2052,bundle,length)==ESP_OK &&
         esp_crt_bundle_set(bundle,length)==ESP_OK;
}
#define DAV_CHECK(test) do{ if(!(test)){ \
  esp_rom_printf("MICA FAIL DAV line=%d step=%d state=%d issue=%d n=%u last=%u radio=%d\n", \
    __LINE__,step,int(recordings_state()),int(B::view().issues[1]),recordings_count(), \
    unsigned(recordings_last_id()),int(Mica::radio.load()));step=-1;return true;}}while(0)
static bool scenario(){
  if(!selected())return false;
  static int step;
  static bool stereo,marked,retried,fill;
  static uint32_t started;
  if(step<0 || Mica::frames<5)return true;
  if(step==0){
    Studio::Catalog idx;
    Studio::catalog(idx);
    if(!idx.available || recordings_state()!=RecordingState::Idle)return true;
    DAV_CHECK(Mica::setClock(epoch) && trustServer() && reserve());
    stereo=B::view().revision!=0;
    if(stereo){
      DAV_CHECK(!recordings_count() && recordings_last_id()==1 && LittleFS.exists("/.mica-copies"));
      DAV_CHECK(!strcmp(Mica::network().ssid,"Isolated"));
    }else{
      DAV_CHECK(Mica::setNetwork({"Isolated","not-a-live-network"}));
      DAV_CHECK(HomeClient::install('Y'));
    }
    const auto v=B::view();
    DAV_CHECK(v.revision==1 && v.targets==B::dav && v.flags==(B::reclaim|B::charging|B::whileLocked));
    // In the small-volume run leave the recorder on until it reports
    // Full. The reserve must still allow receipt replacement and deletion.
    fill=stereo && recordings_free_bytes()<64*1024;
    DAV_CHECK(!fill || recordings_free_bytes()==32768);
    DAV_CHECK(recordings_start(stereo?4:1));
    started=millis();
    esp_rom_printf("MICA DAV start stereo=%u free=%u\n",unsigned(stereo),unsigned(recordings_free_bytes()));
    ++step;
  }else if(step==1 && recordings_state()==RecordingState::Recording){
    if(!stereo && !marked && recordings_position()>=4800){recordings_mark();marked=true;}
    if((!stereo && recordings_marks()==1 && recordings_position()>=36000) ||
       (stereo && !fill && recordings_position()>=7680)){
      recordings_stop();++step;
    }
  }else if((step==2 || (fill && step==1)) && recordings_state()==RecordingState::Idle){
    if(fill){
      DAV_CHECK(recordings_error()==RecordingError::Full && !recordings_free_bytes());
      esp_rom_printf("MICA DAV recorder full, original intact\n");
      step=2;
    }
    DAV_CHECK(recordings_count()==1 && recordings_clip(0).id==(stereo?2:1));
    DAV_CHECK(recordings_clip(0).compact()!=stereo);
    esp_rom_printf("MICA DAV finalized frames=%u marks=%u free=%u\n",unsigned(recordings_clip(0).frames),
                   recordings_marks(),unsigned(recordings_free_bytes()));
    ++step;
  }else if(step==3 && !B::running() && recordings_state()==RecordingState::Idle){
    const auto v=B::view();
    if(v.issues[1]==B::Issue::Mismatch){
      DAV_CHECK(!stereo && !retried && recordings_count()==1 && v.pending[1]==1);
      DAV_CHECK(!LittleFS.exists("/.mica-copies"));
      retried=true;
      esp_rom_printf("MICA DAV bad readback kept source, retry\n");
      B::action(B::Retry);
    }else if(!recordings_count()){
      DAV_CHECK((stereo || retried) && !v.pending[1] && B::view().issues[1]==B::Issue::Ok);
      DAV_CHECK(!fill || recordings_free_bytes()==32768);
      DAV_CHECK(LittleFS.exists("/.mica-copies") && !LittleFS.exists("/.mica-copies-new"));
      DAV_CHECK(Mica::radio==Mica::Radio::Off && heap_caps_check_integrity_all(true));
      esp_rom_printf("MICA DAV PASS stereo=%u high=%u free=%u loop-stack=%u\n",unsigned(stereo),
                     unsigned(recordings_last_id()),unsigned(recordings_free_bytes()),
                     unsigned(uxTaskGetStackHighWaterMark(nullptr)));
      step=-1;
    }else DAV_CHECK(v.issues[1]==B::Issue::Ok || v.issues[1]==B::Issue::Pending || v.issues[1]==B::Issue::Transfer);
  }
  DAV_CHECK(millis()-started<120000);
  return true;
}
#undef DAV_CHECK
} // namespace DavClient
