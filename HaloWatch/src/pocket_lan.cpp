#if defined(ARDUINO_ARCH_ESP32) || defined(MICA_LAN_TEST)
#include "pocket_lan.h"
#include "pocket_mode.h"
#include "pocket_socket.h"
#if defined(MICA_LAN_TEST)
#include "lan_platform.h"
#else
#include "tls_space.h"
#include <Arduino.h>
#include <WiFi.h>
#include <Halo.h>
#include <esp_random.h>
#include <freertos/idf_additions.h>
#endif
#include <new>

namespace Phone::Lan {
namespace {
using namespace Mica::Connections;
struct Timing {
  static uint32_t now(){return millis();}
  static void wait(unsigned ms){delay(ms);}
  static bool locked(){return Mica::locked.load();}
};
struct Record {
  Peer peer;
  uint8_t discovery[32];
  Identity id;
  void clear(){mbedtls_platform_zeroize(this,sizeof(*this));}
  size_t bytes() const {return offsetof(Record,id)+offsetof(Identity,client)+id.clientSize;}
};
enum Job:uint8_t {Idle,Issue,Issued,Failed,Serving,Exited};
struct Runtime {
  Record saved{},candidate{};
  Channel ch;
  uint32_t ip=0,mask=0,retry=0;
  bool serviceFailed=false;
  std::atomic<Job> job{Idle};
};
// Never free under the asynchronous BLE and audio publishers. Allocate the
// bounded queue in PSRAM only after this watch has opted in.
std::atomic<Runtime *> runtime;
Runtime *allocate(){
  auto *r=runtime.load();
  if(!r){
    void *p=ps_malloc(sizeof(Runtime));
    if(p){r=new(p) Runtime();runtime=r;}
  }
  return r;
}
Enrollment enrollment;
std::atomic<int> change{-1};
std::atomic<uint32_t> subscribe,settingTicket;
std::atomic<int> remoteSetting{-1};
uint32_t subscriber,pinReply;
bool loaded,revoked,dirty;
uint8_t last[10];
constexpr char storeName[]="mica-pocket";

void restore(const Peer &peer){
  Preferences prefs;
  if(!prefs.begin(storeName,true))return;
  const auto setting=prefs.getUChar("dock",Dock::initial);
  if(Dock::valid(setting))dock.setting=setting;
  const size_t n=prefs.getBytesLength("lan");
  if(n && n<=sizeof(Record) && peer.valid()){
    auto *r=allocate();
    if(r && prefs.getBytes("lan",&r->saved,n)==n && r->saved.id.valid() &&
       r->saved.bytes()==n && peer==r->saved.peer)dock.authorized=true;
    else if(r)r->saved.clear();
  }
  prefs.end();
}
bool persist(uint8_t value,const Record *key=nullptr){
  Preferences prefs;
  if(!prefs.begin(storeName,false))return false;
  const bool ok=(!key || prefs.putBytes("lan",key,key->bytes())==key->bytes()) &&
                prefs.putUChar("dock",value)==1;
  prefs.end();
  if(ok)dock.setting=value;
  return ok;
}
int entropy(void *,uint8_t *out,size_t n){esp_fill_random(out,n);return 0;}
void worker(void *p){
  auto &r=*static_cast<Runtime *>(p);
  Mica::TLS::pocketOwner=xTaskGetCurrentTaskHandle();
  Job result=Failed;
  {
    Server server;
    if(r.job==Issue){
      esp_fill_random(r.candidate.discovery,sizeof(r.candidate.discovery));
      if(issue(r.candidate.id,entropy,nullptr) && server.init(r.candidate.id,entropy,nullptr))
        result=Issued;
    }else{
      if(server.init(r.saved.id,entropy,nullptr)){
        Listener<Timing> listener{r.ch,server,r.ip,r.mask};
        listener.listen(r.saved.discovery,entropy);
      }
      result=Exited;
    }
  }
  Mica::TLS::pocketOwner=nullptr;
  r.job=result;
  vTaskDeleteWithCaps(nullptr);
}
bool launch(Runtime &r,Job work){
  r.job=work;
  TaskHandle_t task=nullptr;
  if(xTaskCreatePinnedToCoreWithCaps(worker,"pocket_tls",16384,&r,2,&task,0,
                                    MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS)return true;
  r.job=Idle;
  return false;
}
void stop(Runtime &r){
  r.ch.run=false;
  dock.ready=false;
  if(r.ch.epoch.exchange(0))release();
}
void handleSession(Runtime &r){
  auto &ch=r.ch;
  if(ch.state==Channel::Closing){
    if(ch.epoch.exchange(0))release();
    if(ch.reset())ch.state=Channel::Idle;
  }else if(ch.run && ch.state==Channel::Offered){
    if(const auto granted=claim()){
      ch.epoch=granted;
      auto offered=Channel::Offered;
      if(!ch.state.compare_exchange_strong(offered,Channel::Active)){
        ch.epoch=0;release();
      }
    }
  }else if(ch.active() && ch.pending){
    auto &frame=ch.request;
    ch.result=deliver(reinterpret_cast<char *>(frame.data),frame.size);
    memset(frame.data,0,sizeof(frame.data));
    ch.pending=false;
  }
}
bool sameStation(){
  const auto current=Mica::Wireless::read();
  return current.trusted() && WiFi.status()==WL_CONNECTED &&
         !strcmp(WiFi.SSID().c_str(),current.names[current.last-1].ssid);
}
void serve(Runtime &r,bool allowed,bool signedIn){
  const auto now=millis();
  auto &ch=r.ch;
  ch.preferBle=order==Order::Bluetooth;
  ch.announce=allowed && (!ch.preferBle || !signedIn);
  static uint32_t checked;
  if(r.job==Serving){
    if(allowed && now-checked>=1000){
      checked=now;
      allowed=sameStation() && ntohl(uint32_t(WiFi.localIP()))==r.ip &&
              ntohl(uint32_t(WiFi.subnetMask()))==r.mask;
    }
    if(!allowed)stop(r);
    dock.ready=ch.run && ch.listening;
    if(dock.ready && r.serviceFailed){r.serviceFailed=false;dock.failed=false;}
    handleSession(r);
    return;
  }
  if(r.job==Exited){
    if(ch.run){r.retry=(now+5000)|1;r.serviceFailed=true;dock.failed=true;}
    stop(r);
    if(!ch.reset())return;
    ch.state=Channel::Idle;
    r.job=Idle;
  }
  if(r.job!=Idle)return;
  if(revoked){r.saved.clear();revoked=false;}
  if(!allowed || (r.retry && !Mica::due(now,r.retry)))return;
  r.retry=0;checked=now;
  r.ip=ntohl(uint32_t(WiFi.localIP()));
  r.mask=ntohl(uint32_t(WiFi.subnetMask()));
  if(!sameStation() || !r.ip || !r.mask || ~r.mask<3 || (~r.mask&(~r.mask+1))){
    r.retry=(now+1000)|1;return;
  }
  ch.run=true;
  if(!launch(r,Serving)){
    ch.run=false;r.retry=(now+10000)|1;r.serviceFailed=true;dock.failed=true;
  }
}
void enroll(const Peer &peer,uint32_t ticket){
  if(!enrollment.pending)return;
  auto *r=allocate();
  const bool valid=peer.valid() && ticket && ticket==enrollment.epoch && !Mica::locked &&
                   !Mica::closing && !Mica::otaPending;
  bool success=false;
  if(r){
    const auto job=r->job.load();
    if(job==Serving){stop(*r);return;}
    if(job==Issue || job==Exited)return;
    if(valid && job==Idle){
      r->candidate.peer=peer;
      auto &id=r->candidate.id;
      id.clientSize=enrollment.used;
      memcpy(id.client,enrollment.cert,enrollment.used);
      if(launch(*r,Issue))return;
    }else if(valid && job==Issued && r->candidate.peer==peer &&
             persist(Dock::on|enrollment.setting,&r->candidate)){
      r->saved=r->candidate;
      r->retry=0;
      pinReply=ticket;
      revoked=false;
      dock.authorized=true;
      success=true;
    }
    r->job=Idle;
    r->candidate.clear();
  }
  dock.failed=!success && valid;
  dirty=true;
  enrollment.pending=false;
}
void notify(Runtime *r,uint32_t ticket){
  if(!ticket || subscriber!=ticket)return;
  if(pinReply==ticket && r && dock.authorized && !Mica::locked){
    uint8_t keys[98]={'&','K'};
    memcpy(keys+66,r->saved.discovery,32);
    if(r->saved.id.pins(keys+2) && report(keys,sizeof(keys),ticket))pinReply=0;
    mbedtls_platform_zeroize(keys,sizeof(keys));
    if(pinReply)return;
  }
  static uint32_t next;
  if(!dirty && !Mica::due(millis(),next))return;
  next=millis()+1000;
  const auto wifi=Mica::Wireless::read();
  const auto b=halo_battery();
  uint8_t status[10]={'&','S',dock.setting.load()};
  status[3]=(dock.powered?1:0)|(dock.authorized?2:0)|(dock.ready?4:0)|
            (order==Order::Bluetooth?8:0)|(wifi.enabled?16:0)|(wifi.count?32:0)|
            (associated?64:0)|(b.ok && b.usb?128:0);
  if(wifi.trusted())status[4]=wifi.names[wifi.last-1].trust;
  for(unsigned i=0;i<wifi.count;i++)if(wifi.names[i].trust)status[5]++;
  status[8]=dock.failed;
  status[9]=b.ok && b.present && b.percent>=0?b.percent:255;
  if(dirty || memcmp(last,status,sizeof(last))){
    if(report(status,sizeof(status),ticket)){
      memcpy(last,status,sizeof(last));dirty=false;
    }
  }
}
}

void remove(){
  auto *r=runtime.load();
  if(r)stop(*r);
  revoked=true;
  dock.authorized=false;
  pinReply=0;
  Preferences store;
  if(store.begin(storeName,false)){
    if(store.isKey("lan") && !store.remove("lan"))dock.failed=true;
    store.end();
  }else dock.failed=true;
}
void configure(uint8_t setting){
  if(!Mica::locked && Dock::valid(setting))change=setting;
}
bool input(const void *p,size_t n,bool local,uint32_t ticket){
  const auto *b=static_cast<const uint8_t *>(p);
  if(!ticket || n<2 || b[0]!='&')return false;
  if(n==2 && b[1]=='?'){subscribe=ticket;return true;}
  if(Mica::locked || enrollment.pending || remoteSetting!=-1)return false;
  if(b[1]=='+' && !local){
    const bool ok=enrollment.append(b,n,ticket);
    if(ok)subscribe=ticket;
    return ok;
  }
  if((b[1]=='=' && n==3 && Dock::valid(b[2])) || (b[1]=='-' && n==2)){
    settingTicket=ticket;subscribe=ticket;
    remoteSetting=b[1]=='-'?256:b[2];
    return true;
  }
  return false;
}
bool send(const void *p,size_t n,uint32_t ticket,bool allowLocked){
  auto *r=runtime.load();
  return r && r->ch.post(p,n,ticket,allowLocked);
}
void tick(const Peer &peer,uint32_t session,bool signedIn,bool listen){
  if(!loaded){loaded=true;restore(peer);}
  const auto ticket=signedIn?session:0;
  if(uint32_t sub=subscribe.exchange(0);sub && sub==ticket){
    subscriber=sub;dirty=true;
  }
  if(subscriber!=ticket)subscriber=pinReply=0;
  int option=change.exchange(-1);
  const int remote=remoteSetting.load();
  if(remote!=-1){
    if(ticket && settingTicket==ticket && !Mica::locked)option=remote;
    remoteSetting=-1;
  }
  if(option!=-1 && !Mica::locked && !Mica::closing){
    dock.failed=false;
    if(option==256){
      remove();option=dock.threshold();
    }
    if(!persist(option))dock.failed=true;
    dirty=true;
  }
  auto *r=runtime.load();
  if(r){
    dock.trusted=associated && Mica::Wireless::read().trusted();
    const bool allow=listen && dock.powered && dock.enabled() && dock.trusted && dock.authorized &&
                     peer==r->saved.peer && !enrollment.pending && (!r->ch.epoch || signedIn);
    serve(*r,allow,signedIn);
  }
  enroll(peer,ticket);
  notify(runtime.load(),ticket);
}
}
#endif
