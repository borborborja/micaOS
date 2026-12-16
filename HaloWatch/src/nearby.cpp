#include "nearby.h"
#include "orbit_keys.h"
#include "device.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <Preferences.h>

namespace Nearby {
namespace {
constexpr uint8_t all[6]={255,255,255,255,255,255};
constexpr uint8_t channel=1;
struct Incoming {
  uint8_t mac[6]{};
  union {
    Orbit::Hello hello;
    Orbit::Frame frame;
  };
  bool beacon;
  Incoming() : hello{},beacon(true) {}
};
struct Friend {
  uint8_t mac[6]{};
  char name[25]{};
};
portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
Snapshot picture;
std::atomic<Action> action;
std::atomic<int> bat;
std::atomic<bool> listen;
StaticQueue_t control;
uint8_t memory[6*sizeof(Incoming)];
QueueHandle_t queue;
Friend known;
Orbit::Match peer;
Orbit::Key key([](void *,unsigned char *dst,size_t n){ esp_fill_random(dst,n);return 0; });
uint8_t remote[6]{};
uint32_t started,lastTick,sent,announced,code;
bool scanning,paired,online;
void remember(bool save) {
  Preferences store;
  if (!store.begin("mica-guest",false)) return;
  if (save && peer.peer.name[0]) {
    Friend data{};
    memcpy(data.mac,remote,6);
    strlcpy(data.name,peer.peer.name,sizeof(data.name));
    if (store.putBytes("last",&data,sizeof(data))==sizeof(data)) known=data;
  } else if (!save) {
    if (!store.isKey("last") || store.remove("last")) known=Friend{};
  }
  store.end();
}
void publish(Stage stage,uint32_t now) {
  Snapshot s;
  s.stage=stage;
  strlcpy(s.known,known.name,sizeof(s.known));
  if (stage==Compare || stage==Waiting) s.code=code;
  if (stage==Meet || stage==Play || stage==Score) {
    strlcpy(s.name,peer.peer.name,sizeof(s.name));
    s.court=peer.court;
    s.left=peer.host;
    s.waving=peer.lastWave && now-peer.lastWave<2350;
    s.greet=peer.greeting;
    s.invite=peer.peer.request>peer.round;
    s.ready=peer.request>peer.round;
    s.friends=known.name[0] && !memcmp(remote,known.mac,6);
  }
  portENTER_CRITICAL(&lock);
  picture=s;
  portEXIT_CRITICAL(&lock);
}
// Only copy bounded datagrams in the high-priority Wi-Fi callback. The
// fixed queue lives for the lifetime of the program, even after shutdown.
void receive(const esp_now_recv_info_t *info,const uint8_t *bytes,int n) {
  if (!listen || !info || !info->src_addr || !info->des_addr || !bytes) return;
  Incoming data;
  data.beacon=!memcmp(info->des_addr,all,6);
  if (data.beacon && n==sizeof(data.hello)) memcpy(&data.hello,bytes,n);
  else if (!data.beacon && n==sizeof(data.frame)) {
    new (&data.frame) Orbit::Frame{};
    memcpy(&data.frame,bytes,n);
  } else return;
  memcpy(data.mac,info->src_addr,6);
  xQueueSend(queue,&data,0);
}
void finish(Stage result) {
  scanning=false;
  listen=false;
  if (online) {
    esp_now_unregister_recv_cb();
    esp_now_deinit();
  }
  if (Mica::radio==Mica::Radio::Nearby) {
    WiFi.mode(WIFI_OFF);
    Mica::release();
  }
  key.clear();
  peer=Orbit::Match{};
  paired=online=false;
  bat=0;
  publish(result,millis());
}
bool start() {
  if (!queue) queue=xQueueCreateStatic(6,sizeof(Incoming),memory,&control);
  if (!queue) return false;
  xQueueReset(queue);
  WiFi.persistent(false);
  if (!WiFi.mode(WIFI_STA)) return false;
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false,false);
  if (esp_wifi_set_channel(channel,WIFI_SECOND_CHAN_NONE)!=ESP_OK || esp_now_init()!=ESP_OK) return false;
  online=true;
  uint8_t pmk[16];
  esp_fill_random(pmk,sizeof(pmk));
  const auto status=esp_now_set_pmk(pmk);
  mbedtls_platform_zeroize(pmk,sizeof(pmk));
  if (status!=ESP_OK || !key.begin()) return false;
  esp_now_peer_info_t info{};
  info.channel=channel;
  info.ifidx=WIFI_IF_STA;
  memcpy(info.peer_addr,all,6);
  if (esp_now_add_peer(&info)!=ESP_OK || esp_now_register_recv_cb(receive)!=ESP_OK) return false;
  started=lastTick=millis();
  announced=sent=0;
  listen=true;
  return true;
}
bool attach(const Incoming &packet) {
  esp_now_peer_info_t info{};
  if (!key.pair(packet.hello,peer,info.lmk,code)) return false;
  info.channel=channel;
  info.ifidx=WIFI_IF_STA;
  info.encrypt=true;
  memcpy(info.peer_addr,packet.mac,6);
  const auto status=esp_now_add_peer(&info);
  mbedtls_platform_zeroize(info.lmk,sizeof(info.lmk));
  if (status!=ESP_OK) return false;
  memcpy(remote,packet.mac,6);
  return true;
}
}
Snapshot snapshot() {
  portENTER_CRITICAL(&lock);
  const auto s=picture;
  portEXIT_CRITICAL(&lock);
  return s;
}
void act(Action a) { action=a; }
void move(int y) { bat=y; }
void poll() {
  static bool loaded;
  if (!loaded) {
    Preferences store;
    if (store.begin("mica-guest",true)) {
      if (store.getBytesLength("last")==sizeof(known)) store.getBytes("last",&known,sizeof(known));
      store.end();
      known.name[24]=0;
    }
    loaded=true;
    publish(Off,0);
  }
  auto cmd=action.exchange(None);
  if (cmd==Forget && !scanning) { remember(false); publish(Off,0); }
  if (cmd==Close || (Mica::locked && scanning)) return finish(Off);
  if (cmd==Scan && !scanning && !Mica::locked) { scanning=true;publish(Search,0); }
  if (!scanning) return;
  if (!online) {
    if (!Mica::acquire(Mica::Radio::Nearby)) {
      if (Mica::radio!=Mica::Radio::Sync) finish(Busy);
      return;
    }
    if (!start()) finish(Error);
    return;
  }
  uint32_t now=millis();
  Incoming msg;
  for (int i=0;i<6 && xQueueReceive(queue,&msg,0)==pdTRUE;i++) {
    if (!paired && msg.beacon && msg.hello.valid()) {
      if (!attach(msg)) return finish(Error);
      paired=true;
    } else if (paired && !msg.beacon && !memcmp(msg.mac,remote,6)) {
      peer.receive(msg.frame,now);
    }
  }
  now=millis();
  if (now-started>600000 || (!peer.joined() && now-started>60000) ||
      (peer.peer.seq && now-peer.lastRx>4500)) return finish(Lost);
  if (!peer.peer.seq && now-announced>=250) {
    esp_now_send(all,reinterpret_cast<const uint8_t *>(&key.hello),sizeof(key.hello));
    announced=now;
  }
  if (!paired) return;
  if (cmd==Confirm && peer.peer.seq) peer.accepted=true;
  if (cmd==Greet && peer.joined()) peer.greet(now);
  if (cmd==StartGame) peer.invite();
  if (peer.mutual && peer.peer.name[0]) {
    if (memcmp(known.mac,remote,6) || strcmp(known.name,peer.peer.name)) remember(true);
    peer.mutual=false;
  }
  peer.tick(now,(now-lastTick)*.001f,bat);
  lastTick=now;
  if (now-sent>=(peer.playing()?32:115)) {
    auto packet=peer.outgoing(Mica::options().name);
    esp_now_send(remote,reinterpret_cast<const uint8_t *>(&packet),sizeof(packet));
    sent=now;
  }
  publish(!peer.peer.seq ? Search : !peer.accepted ? Compare : !peer.joined() ? Waiting :
          peer.playing() ? Play : peer.round ? Score : Meet,now);
}
}
