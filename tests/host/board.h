#pragma once
// Run real watch layout, gesture and rasterisation code with deterministic hardware inputs.
#include "halo_internal.h"
static time_t hostTime=1797675240;
static time_t simulated_time(time_t *) { return hostTime; }
#define time simulated_time
inline void delay(unsigned ms) { hostms+=ms; }
#include "HaloWatch.ino"
#undef time
#include "fixture_wifi.h"

__thread HaloBand hb;
uint32_t hf_finger_t;
volatile bool halo_trace_on;
std::map<std::string,void(*)(const char*)> commands;
void halo_trace_name(uint8_t,const char*,char) {}
void halo_trace_put(uint8_t,uint32_t,uint16_t,uint16_t) {}
#ifndef MICA_DAMAGE_TEST
void halo_damage_f(float,float,float,float) {}
void halo_damage_all() {}
void halo_damage(int,int,int,int) {}
#endif
bool halo_begin(HaloUpdate,HaloDraw,const HaloConfig&) { hu_begin(); return true; }
void halo_loop() {}
void halo_command(const char *name,void(*f)(const char*)) { commands[name]=f; }
void halo_logf(const char*,...) {}
uint32_t halo_us() { return hostms*1000; }
uint32_t halo_ms() { return hostms; }
static HaloTouchSample touchHistory[8];
static int samplesIn;
int halo_touch_samples(HaloTouchSample *dest,int n) {
  n=min(n,samplesIn);
  if (n) memcpy(dest,touchHistory,n*sizeof(*dest));
  return n;
}
void halo_brightness(uint8_t) {}
static bool panelLit=true;
bool halo_display_is_on() {return panelLit;}
void halo_display_on(bool value) {panelLit=value;}
static bool hostBoot;
static uint8_t hostSide;
bool halo_boot_click() {bool value=hostBoot;hostBoot=false;return value;}
uint8_t halo_pwr_event() {uint8_t value=hostSide;hostSide=0;return value;}
static HaloBattery hostBattery{true,true,false,false,79,3930};
HaloBattery halo_battery() {return hostBattery;}
static bool offRequested;
bool halo_power_off() { offRequested=true; return true; }
void halo_audio_volume(int) {}
static uint32_t hostWakeDelay;
void halo_sleep(uint32_t delayMs) {hostWakeDelay=delayMs;}
void halo_resume() {}
static uint8_t hostWake;
uint8_t halo_woke() {auto w=hostWake;hostWake=0;return w;}
bool halo_asleep() {return false;}
void halo_sleep_on_usb(bool) {}
void halo_stay_awake(bool) {}
bool halo_motion_begin(int) {return true;}
static bool hostRaise;
bool halo_wake_on_raise(bool enable){hostRaise=enable;return true;}
static uint32_t mockMotion;
uint32_t halo_motion_count() {return mockMotion;}
bool watch_audio_begin(){return false;}
void watch_audio_setup(){}
void watch_audio_music(HaloAudioFill){}
bool watch_audio_claim(HaloAudioFill){return true;}
void watch_audio_release(HaloAudioFill){}
void recordings_begin(){}
RecordingState recstate=RecordingState::Idle;
RecordingState recordings_state(){return recstate;}
RecordingError recordings_error(){return RecordingError::None;}
uint32_t recordPosition=24000*91,pausedAt;
bool recordPaused=false;
bool recordings_paused(){return recstate==RecordingState::Recording && recordPaused;}
bool recordings_pause(bool paused){
  if(recstate!=RecordingState::Recording || paused==recordPaused)return false;
  recordPaused=paused;pausedAt=hostms;return true;
}
#ifndef MICA_SIM
uint32_t recordings_position(){return recordPosition;}
uint32_t recordings_mark_frame(unsigned i){return (i?11:23)*24000+24000*60;}
void recordings_seek(uint32_t frame){recordPosition=frame;}
uint32_t recordings_available(bool){return 7760;}
uint32_t recordings_levels(){return uint32_t(0x02030000u * (hostms/43%19)) | (hostms%20000);}
unsigned recordings_count(){return 1;}
VoiceClip recordings_clip(unsigned){return {1,24000*68,1797675100,2};}
bool recordings_start(uint8_t){recordPaused=false;recstate=RecordingState::Recording;return true;}
bool recordings_play(uint32_t id){
  if(recstate!=RecordingState::Idle || id!=recordings_clip(0).id)return false;
  recordPosition=0;
  recstate=RecordingState::Playing;
  return true;
}
bool recordings_delete(uint32_t){return false;}
bool recordings_initialize(){return false;}
void recordings_mark(){}
unsigned recordings_marks(){return 2;}
void recordings_stop(){recordPaused=false;recstate=RecordingState::Idle;}
#endif
// Deterministic memory-only keypad simulation. The production KDF is tested
// independently by tests/access.cpp and the Xtensa scenario.
namespace Mica::Screen {
Entry nvScreen;
bool usingScreen=false;
Read load(Entry &entry){if(usingScreen)entry=nvScreen;return usingScreen?Loaded:Absent;}
bool persist(const Entry *entry){usingScreen=entry!=nullptr;nvScreen=entry?*entry:Entry{};return true;}
void randomSalt(Salt &salt){memset(salt,5,sizeof(salt));}
bool derive(const Digits &pin,const Salt &salt,Digest &data) {
  for (size_t i=0;i<sizeof(data);i++)data[i]=uint8_t(pin[i%6]^salt[i%16]);
  return true;
}
uint32_t clockMs(){return millis();}
}
namespace WatchClaw {
Snapshot sample;
void begin(){ sample.state=Idle; }
bool paired(){return true;}
void enter(){}
bool start(const char*){Mica::answer.clear();sample.state=Listening;sample.started=hostms;sample.muted=false;return true;}
void stop(){sample.state=Idle;}
bool active(){return sample.state==Listening || sample.state==Speaking || sample.state==Thinking;}
Snapshot snapshot(){return sample;}
void mute(bool on){sample.muted=on;}
void push(bool on){sample.push=on;}
void setPushMode(bool){}
void interrupt(){sample.state=Listening;sample.started=hostms;}
bool readingNow=false;
void reading(bool on){readingNow=on;}
}
namespace Mica {
int batteryPercent(){return -1;}
bool simulateFailedCommit;
bool Wake::save(const Wake::Memory &){return !simulateFailedCommit;}
bool storeReminder(unsigned,const Reminder &){return !simulateFailedCommit;}
Options settings;
std::atomic<Radio> radio;
std::atomic<Sync> sync;
std::atomic<bool> locked, needsSync, otaPending, storageError,closing;
void diagnostics(char *line,size_t length){snprintf(line,length,"app0 · 32 MB / 8 MB");}
bool flush(){return true;}
std::atomic<uint32_t> frames;
Options options(){return settings;}
Traits traits(){return {};}
void change(const Options &o){settings=o;}
bool homeFailure=false;
bool setHome(const HomeOrder &order,unsigned face){
  if(locked || closing || otaPending || homeFailure || !order.valid() || face>9 || order.find(char('0'+face))<0)return false;
  settings.home=order;
  settings.face=face;
  return true;
}
bool setDaily(unsigned minutes,bool enabled){
  if(locked || simulateFailedCommit || minutes>=1440)return false;
  settings.daily=enabled;
  settings.alarm=minutes;
  return true;
}
void publishTraits(const Traits &){}
Wifi network();
#ifdef MICA_WEB
Wifi sampleWifi{"Mica Web",""};
Forecast weather(){return {};}
void begin(){Wireless::laboratory.prefer(sampleWifi);}
#else
Wifi sampleWifi{"Casa",""};
Forecast weather(){auto t=uint32_t(hostTime);auto h=t-t%3600;return {t,{h,h+3600,h+7200,h+10800},{12,13,14,12},{0,1,2,3}};}
void begin(){settings.useWeather=true;strcpy(settings.city,"Girona");Wireless::laboratory.prefer(sampleWifi);}
#endif
Wifi network(){
  const auto &wifi=Wireless::laboratory;
  return wifi.enabled && wifi.count?wifi.rows[0]:Wifi{};
}
namespace PanelRadio {
List fixture;
bool startScan(){
  if(locked || radio!=Radio::Off)return false;
  fixture={};
  fixture.add((const uint8_t*)"Casa de mostra",-47,true);
  fixture.add((const uint8_t*)"Mòbil de prova",-62,true);
  fixture.add((const uint8_t*)"Biblioteca",-68,false);
  fixture.add((const uint8_t*)"Taller de mostra",-81,true);
  return true;
}
void clearScan(){fixture={};}
int scanCount(){return int(fixture.count);}
List::Row row(unsigned i){return i<fixture.count?fixture.rows[i]:List::Row{};}
bool probe(){
  auto v=Wireless::read();
  if(!v.count || !v.enabled || locked || radio!=Radio::Off)return false;
  v.state=Wireless::Link::Tried;v.last=1;
  Wireless::fixtureStatus=v;
  sync=Sync::Ready;
  return true;
}
}
void booted(bool){}
void motionProbe(bool){}
bool setLocalClock(const LocalClock &clock){hostTime=clock.epoch();return hostTime!=0;}
void poll(){}
#ifndef MICA_SIM
Card alert;
bool dismissAlert(uint32_t serial){unsigned n=alert.serial?1:0;return removeAlert(&alert,n,serial,millis());}
void clearCards(bool agenda){if (!agenda) alert={};}
Card card(unsigned,bool agenda){if (!agenda) return alert;return {"Estudi de so","Revisar el pla de la setmana",uint32_t(hostTime+2760),false};}
unsigned cardCount(bool agenda){return agenda || alert.serial?1:0;}
Diary::Info Diary::info(){return {0,0,1,1,false};}
Diary::Event Diary::read(unsigned i,uint32_t){return i?Event{}:diaryCard(card(0,true));}
static PortalInfo panelFixture;
PortalInfo portal(){return panelFixture;}
void portalOpen(){}
void portalClose(){}
void portalConfirm(bool){}
#endif
}
namespace Phone {
Snapshot sample;
void permanent(bool on,uint32_t){sample.permanent=on;}
void standalone(){enable(false);sample.permanent=sample.resuming=false;}
bool alwaysOn(){return sample.permanent;}
#ifndef MICA_SIM
void enable(bool){}
void allowNotes(bool){}
void refreshWeather(){}
void eraseBonds(){}
void talk(bool down){if(down){sample.captureFailed=false;sample.status[0]=0;}}
uint32_t rejected;
void decline(uint32_t call){rejected=call; Mica::alert={};}
unsigned voiceCancellations;
void cancel(){++voiceCancellations;}
void poll(){}
#endif
Snapshot snapshot(){sample.session=1;return sample;}
}
namespace Nearby {
Snapshot sample;
Snapshot snapshot() { return sample; }
void move(int) {}
void act(Action a) { if (a==Close) sample=Snapshot{}; else if(a==Scan) sample.stage=Busy; }
void poll(){}
}
static uint16_t screen[466*466];
