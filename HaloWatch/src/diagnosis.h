#pragma once
#include <Arduino.h>
#include <atomic>
#include <mutex>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_system.h>
#include <esp_random.h>
#endif

// Only fixed event numbers and measurements are accepted. Never copy serial,
// a log string, an address, an identifier, a voice sample or a BLE payload.
namespace Mica::Diag {
enum Event : uint8_t {
  Enabled=1, ResetReason=2, Mark=3, RadioMode=4, SyncMode=5, ScreenLock=6, WifiUp=7,
  StorageFault=8, Power=9, LinkMode=10, Connect=11, Security=12, Subscribe=13,
  Disconnect=14, PinRequested=15, HandshakeTimeout=16, PeerSaved=17, BluetoothError=18,
  Permission=19, AssistantOpen=20, Press=21, Route=22, Rejected=23, ReleaseMs=24,
  MicStart=25, MicProblem=26, MicFrames=27, PeakLeft=28, PeakRight=29, PeakMono=30,
  BlePackets=31, BleEnd=32, BleReply=33, NodePhase=34, NodeVoice=35, NodeRoute=36,
  NodeTurn=37, BridgeState=38, Recorder=39, SyncClock=40, Catalogue=41, Transfer=42,
  Settings=43, Battery=44, ConfigSpeech=45, NetworkOrder=46, MicEmpty=47, Gesture=48,
  VoiceFlags=49, VoiceReady=50, TouchZone=51, Screen=52, VoiceLevel=53,
  Playback=54, PlaybackPeak=55, OutputFrames=56, Cover=57, OutputFault=58,
  VoiceGate=59, AudioInit=60, AudioHeap=61, AudioLargest=62, TextFallback=63,
  MicInput=64, MicDriver=65, MicOverrun=66, NodeVoiceMode=67
};
constexpr unsigned capacity=192, perReply=12, header=20, snapshotBytes=40;
constexpr size_t maxBytes=header+snapshotBytes+perReply*9;
constexpr size_t reportBytes=header+snapshotBytes+capacity*9;
static_assert(maxBytes<=172);
struct Entry { uint32_t at; int32_t value; Event type; };
struct Query { uint32_t nonce=0, stream=0, after=0, epoch=0, at=0; };
inline uint32_t read32(const uint8_t *p){
  return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
}
inline void put32(uint8_t *p,uint32_t x){
  for(int n=0;n<4;++n)p[n]=uint8_t(x>>(n*8));
}
inline uint32_t newStream(){
#if defined(ARDUINO_ARCH_ESP32)
  return esp_random()|1u;
#else
  static std::atomic<uint32_t> counter{0};
  return ++counter;
#endif
}
struct Journal {
  mutable std::mutex guard;
  std::atomic<bool> enabled{false}, saveFailed{false}, noMemory{false}, pending{false};
  std::atomic<uint32_t> lastRead{0};
  uint32_t stream=0, count=0;
  uint8_t status[snapshotBytes]={};
  bool valid=false;
  Entry *rows=nullptr;
  Query query;
  void add(Event type,int32_t value,uint32_t at){
    if(count==UINT32_MAX){count=0;stream=newStream();}
    rows[count%capacity]={at,value,type};
    ++count;
  }
  void set(bool on,bool boot=false){
    std::lock_guard<std::mutex> hold(guard);
    if(on && !rows)rows=static_cast<Entry *>(ps_malloc(sizeof(Entry)*capacity));
    noMemory=on && !rows;
    enabled=on && rows;
    stream=enabled?newStream():0;
    count=0;valid=false;lastRead=0;
    memset(status,0,sizeof(status));
    if(rows)memset(rows,0,sizeof(Entry)*capacity);
    if(!on){free(rows);rows=nullptr;}
    if(enabled){
      add(Enabled,boot?1:0,millis());
#if defined(ARDUINO_ARCH_ESP32)
      add(ResetReason,int(esp_reset_reason()),millis());
#endif
    }
  }
  void record(Event type,int32_t value){
    if(!enabled)return;
    std::lock_guard<std::mutex> hold(guard);
    if(enabled)add(type,value,millis());
  }
  unsigned size()const{
    std::lock_guard<std::mutex> hold(guard);
    return count>capacity?capacity:count;
  }
  uint32_t activeStream()const{
    if(!enabled)return 0;
    std::lock_guard<std::mutex> hold(guard);
    return stream;
  }
  // One bounded, non-consuming read for the authenticated local panel.
  // Same schema as a BLE reply, no radio query, nonce or stream identifier.
  size_t report(uint8_t *out,size_t cap)const{
    if(!out || cap<reportBytes)return 0;
    std::lock_guard<std::mutex> hold(guard);
    if(!enabled || !valid)return 0;
    memset(out,0,header);
    out[0]='%';out[1]=1;put32(out+10,millis());
    const auto start=count>capacity?count-capacity:0;
    put32(out+14,start);
    out[18]=1;out[19]=uint8_t(count-start);
    memcpy(out+header,status,snapshotBytes);
    auto p=out+header+snapshotBytes;
    for(unsigned i=start;i<count;++i,p+=9){
      const auto &row=rows[i%capacity];
      put32(p,row.at);p[4]=row.type;put32(p+5,uint32_t(row.value));
    }
    return size_t(p-out);
  }
  void update(const uint8_t (&info)[snapshotBytes]){
    std::lock_guard<std::mutex> hold(guard);
    if(!enabled)return;
    auto changed=[&](unsigned i,Event ev){
      if(!valid || info[i]!=status[i])add(ev,info[i],millis());
    };
    changed(2,RadioMode);changed(3,SyncMode);changed(4,ScreenLock);
    changed(5,WifiUp);changed(6,NetworkOrder);changed(7,LinkMode);
    changed(9,ConfigSpeech);changed(13,Recorder);changed(16,BridgeState);
    changed(18,StorageFault);changed(19,Power);changed(25,VoiceFlags);
    changed(26,VoiceReady);changed(30,Screen);changed(31,Catalogue);
    changed(32,Transfer);changed(33,SyncClock);
    if(!valid || (info[17]!=255 && (status[17]==255 || info[17]/10!=status[17]/10)))
      add(Battery,info[17],millis());
    memcpy(status,info,sizeof(status));valid=true;
  }
  // Request one page. A client cannot turn logging on, clear the watch or
  // consume entries. A missing notification is retried at the same cursor.
  bool request(const void *src,size_t len,uint32_t epoch){
    auto p=static_cast<const uint8_t *>(src);
    if(!epoch || len!=14 || p[0]!='%' || p[1]!=1 || !read32(p+2))return false;
    std::lock_guard<std::mutex> hold(guard);
    query={read32(p+2),read32(p+6),read32(p+10),epoch,millis()};
    pending=true;
    return true;
  }
  size_t reply(uint8_t (&out)[maxBytes],uint32_t epoch){
    std::lock_guard<std::mutex> hold(guard);
    uint32_t now=millis();
    if(!pending || !epoch || epoch!=query.epoch || now-query.at>5000){pending=false;return 0;}
    if(enabled && !valid)return 0;
    pending=false;
    memset(out,0,sizeof(out));
    out[0]='%';out[1]=1;put32(out+2,query.nonce);
    if(!enabled)return header;
    put32(out+6,stream);put32(out+10,now);
    uint32_t start=query.stream==stream && query.after<=count?query.after:0;
    const auto oldest=count>capacity?count-capacity:0;
    if(start<oldest)start=oldest;
    const unsigned length=count-start>perReply?perReply:count-start;
    put32(out+14,start);
    out[18]=uint8_t(1|(start+length<count?2:0));out[19]=uint8_t(length);
    memcpy(out+header,status,snapshotBytes);
    for(unsigned i=0;i<length;++i){
      auto &row=rows[(start+i)%capacity];
      auto p=out+header+snapshotBytes+i*9;
      put32(p,row.at);p[4]=row.type;put32(p+5,uint32_t(row.value));
    }
    return header+snapshotBytes+length*9;
  }
};
inline Journal log;
inline void record(Event event,int32_t value=0){log.record(event,value);}

// A few aggregate levels reveal a missing channel or phase cancellation.
// Do not keep samples or an envelope from which speech could be recovered.
struct Levels {
  uint32_t frames=0,empty=0,peak[3]={},strong=0;
  uint32_t active=log.activeStream();
  static uint32_t magnitude(int x){return uint32_t(x<0?-x:x);}
  void sample(const int16_t *stereo,int n){
    if(!active || !log.enabled){active=0;return;}
    if(n<=0){++empty;return;}
    frames+=uint32_t(n);
    for(int i=0;i<n;++i){
      const int a=stereo[i*2],b=stereo[i*2+1];
      uint32_t mag[]={magnitude(a),magnitude(b),magnitude((a+b)/2)};
      for(int j=0;j<3;++j)if(mag[j]>peak[j])peak[j]=mag[j];
      if(mag[2]>=128)++strong;
    }
  }
  void finish()const{
    if(!active || !log.enabled)return;
    std::lock_guard<std::mutex> hold(log.guard);
    if(active!=log.stream)return;
    const uint32_t at=millis();
    log.add(MicFrames,frames,at);log.add(MicEmpty,empty,at);
    log.add(PeakLeft,peak[0],at);log.add(PeakRight,peak[1],at);log.add(PeakMono,peak[2],at);
    log.add(VoiceLevel,frames?int(strong*1000ull/frames):0,at);
  }
};
} // namespace Mica::Diag
namespace MDiag=Mica::Diag;
