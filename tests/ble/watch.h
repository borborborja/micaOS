// Real peripheral callbacks, code paths and tasks, with deterministic radio,
// time and I2S. The separate ANCS test exercises the GATT client.
#pragma once
#include "../../HaloWatch/src/phone.cpp"
#include "../host/fixture_wifi.h"
#include <fstream>
#include <iterator>
using Bytes=std::vector<uint8_t>;
std::vector<uint8_t> recordingData;
HaloAudioFill fill=nullptr;
uint32_t micFrames=0;
bool micOn=false;
extern "C" void ble_store_config_init(void) {}
namespace Ancs {
void begin(Notify){}
void end(){}
void disconnect(){}
bool command(uint16_t,const char*){return true;}
void receive(uint16_t,uint16_t,const os_mbuf*){}
void poll(uint32_t){}
}
namespace Mica {
Wifi network(){return {"Prova",""};}
Options settings;
bool storeReminder(unsigned,const Reminder &){return true;}
bool Wake::save(const Wake::Memory &){return true;}
bool setDaily(unsigned minutes,bool enabled) {
  if(locked || minutes>=1440)return false;
  settings.daily=enabled;settings.alarm=minutes;return true;
}
Card agenda;
// Exercise the real list compaction with an array, even though the lab
// only keeps the most recent phone card for inspection.
static Card phoneCards[cardCapacity];
Card &last=phoneCards[0];
Card synced[cardCapacity];
unsigned size=0;
Diary::Store calendarStore;
bool replaceAgenda(const Card *list,unsigned count,Diary::Book **batch) {
  assert(count<=cardCapacity);
  if(locked)return false;
  calendarStore.publish(batch);
  std::copy(list,list+count,synced);
  size=count;
  agenda=count?list[0]:Card{};
  return true;
}
std::atomic<Radio> radio;
std::atomic<Sync> sync;
std::atomic<bool> locked,closing,otaPending;
Forecast recent;
time_t clockSet;
uint32_t withdrawn=0;
Options options(){return settings;}
int batteryPercent(){return 71;}
Forecast weather(){return recent;}
void change(const Options &o){settings=o;}
bool setHome(const HomeOrder &order,unsigned face){settings.home=order;settings.face=face;return true;}
void clearCards(bool calendar){
  (calendar?agenda:last)={};
  if(calendar){calendarStore.publish(nullptr);size=0;for(auto &row:synced)row={};}
}
void pushCard(const Card &card,bool calendar){(calendar?agenda:last)=card;}
void removeAndroidCard(uint32_t uid){
  unsigned count=last.android?1:0;
  trimAndroid(phoneCards,count,uid);
}
void withdrawCall(uint32_t id){withdrawn=id;if(last.call==id)last={};}
bool setClock(time_t when){if(!validTime(when))return false;clockSet=when;return true;}
void publishWeather(const Forecast &value){recent=value;}
bool acquire(Radio r){if(radio!=Radio::Off)return false;radio=r;return true;}
void release(){radio=Radio::Off;}
}
RecordingState recordings_state(){return RecordingState::Idle;}
#ifdef MICA_BACKUP_TEST
uint32_t fixtureId=42;
bool fixturePresent=true,fixtureDeleteFails=false;
uint32_t fixtureOlder=0;
uint32_t recordings_last_id(){return fixtureId;}
bool recordings_lock_files(){return true;}
void recordings_unlock_files(bool){}
bool recordings_delete(uint32_t id){
  if(fixtureDeleteFails)return false;
  if(fixtureOlder && id==fixtureOlder){fixtureOlder=0;return true;}
  if(id!=fixtureId || !fixturePresent)return false;
  fixturePresent=false;return true;
}
bool recordings_copy(uint32_t id,ClipFormat format,ClipWriter fn,void *arg,bool (*cancelled)()){
  if(cancelled())return false;
  return id && ((id==fixtureId && fixturePresent) || id==fixtureOlder) && recordings_export(42,format,fn,arg);
}
unsigned recordings_count(){return unsigned(fixturePresent)+unsigned(fixtureOlder!=0);}
VoiceClip recordings_clip(unsigned index){
  return index>=recordings_count()?VoiceClip{}:VoiceClip{index||!fixturePresent?fixtureOlder:fixtureId,72000,1780000000,2};
}
VoiceClip recordings_find(uint32_t id){
  for(unsigned i=0;i<recordings_count();++i)if(recordings_clip(i).id==id)return recordings_clip(i);
  return {};
}
#else
unsigned recordings_count(){return 1;}
VoiceClip recordings_clip(unsigned index){return index==0?VoiceClip{42,72000,1780000000,2}:VoiceClip{};}
VoiceClip recordings_find(uint32_t id){return recordings_clip(id!=42);}
#endif
bool recordings_export(uint32_t id,ClipFormat format,ClipWriter fn,void *arg){
  assert(id==42);
  if(format==ClipFormat::Marks)return fn(arg,reinterpret_cast<const uint8_t*>("250\n"),4);
  assert(format==ClipFormat::Ogg);
  for(unsigned i=0;i<recordingData.size();i+=457)
    if(!fn(arg,recordingData.data()+i,min<size_t>(457,recordingData.size()-i)))return false;
  return true;
}
bool speakerInUse=false,audioInitOk=true;
WatchMicIssue micIssue=WatchMicIssue::None;
bool watch_audio_begin(){return audioInitOk;}
bool watch_audio_claim(HaloAudioFill f){if(speakerInUse)return false;assert(!fill);fill=f;return true;}
void watch_audio_release(HaloAudioFill f){assert(fill==f);fill=nullptr;}
bool watch_mic_start(WatchMicIssue &error){
  error=micIssue;
  if(error!=WatchMicIssue::None)return false;
  micOn=true;micFrames=0;return true;
}
bool watch_mic_start(){WatchMicIssue error;return watch_mic_start(error);}
void watch_mic_stop(){micOn=false;}
int command(std::string text,uint16_t handle=22);
int (*inputFixture)(int16_t *,size_t)=nullptr;
int watch_mic_read(int16_t *out,size_t frames,uint32_t) {
  assert(micOn && (Mica::settings.textOnly()||speakerInUse||!audioInitOk?!fill:!!fill) && frames>0);
  if(inputFixture)return inputFixture(out,frames);
  uint32_t n=min<size_t>(frames,187);
  for(unsigned i=0;i<n;i++)out[2*i]=out[2*i+1]=int16_t((micFrames+i)*691);
  micFrames+=n;hostms+=n/24;
  if(micFrames==480*7) {
    assert(!command("QQuin temps") && !strcmp(Phone::snapshot().status,"Quin temps"));
    assert(!command("Q"+std::string(150,'x')+"à") && strlen(Phone::snapshot().status)==150);
  }
  if(micFrames>=480*25)Phone::talk(false);
  return n;
}
int push(const Bytes &packet,uint16_t handle=22){
  os_mbuf bytes{packet};
  ble_gatt_access_ctxt ctx{BLE_GATT_ACCESS_OP_WRITE_CHR,&bytes};
  return Phone::writeCommand(handle,1,&ctx,nullptr);
}
int command(std::string text,uint16_t handle){return push(Bytes(text.begin(),text.end()),handle);}
void event(int type){ble_gap_event ev;ev.type=type;assert(Phone::event(&ev,nullptr)==0);}
std::string value(const Bytes &buf){return std::string(buf.begin(),buf.end());}
