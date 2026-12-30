#pragma once
#include "model.h"
#include "calendar_data.h"
#include "wifi_list.h"
#include "connections.h"
#include <atomic>

struct cJSON;
namespace Mica {
enum class Radio : uint8_t { Off, Sync, Portal, Voice, Phone, Nearby, Home, Scan, Test, Backup, Update, Catalogue };
enum class Sync : uint8_t { Waiting, Joining, Clock, Forecast, Ready, WifiFailed, NoTime, WeatherFailed };
inline std::atomic<int> brightness{7};
constexpr int brightnessSteps=8;
struct Forecast {
  uint32_t updated = 0, times[4] = {};
  int temperature[4] = {};
  uint8_t icon[4] = {};
};
inline int forecastHour(const Forecast &data,time_t utc){
  if(!data.updated || !validTime(utc) || utc<data.updated || utc-data.updated>=14400)return -1;
  for(int i=3;i>=0;--i) {
    const auto age=int64_t(utc)-data.times[i];
    if(data.times[i] && age>=0 && age<3600 && data.icon[i]<4)return i;
  }
  return -1;
}
int batteryPercent();
struct Card {
  char title[60] = {}, body[182] = {};
  uint32_t utc = 0;
  uint32_t call = 0, uid = 0, received = 0;
  bool apple = false;
  char action[49] = {};
  uint32_t serial = 0;
  uint32_t ends = 0;
  bool allDay = false;
  uint8_t lead = 0;
  bool announced = false;
  // For mirrored notifications uid is a short-lived handle and action is
  // the source app name. Apple, incoming calls and agenda use their own paths.
  uint8_t android = 0;
  static constexpr uint8_t recovered=8;
};
constexpr unsigned cardCapacity = 10;
bool replaceAgenda(const Card *list, unsigned count,Diary::Book **batch=nullptr);
inline Diary::Event diaryCard(const Card &c){
  Diary::Event event;
  event.start=c.utc;event.end=c.ends>c.utc?c.ends:c.utc+60;event.flags=c.allDay?1:0;
  memcpy(event.title,c.title,sizeof(event.title));
  size_t n=strnlen(c.body,sizeof(event.place)-1);
  while(n && (uint8_t(c.body[n])&0xc0)==0x80)--n;
  memcpy(event.place,c.body,n);
  return event;
}
// Runs while holding the feed guard on the device.
inline unsigned pruneAgenda(Card *list,unsigned count,time_t now) {
  if (!list || !validTime(now)) return count;
  unsigned keep=0;
  for (unsigned i=0;i<count;++i) {
    if (list[i].ends && list[i].ends<=now) continue;
    if (i!=keep) list[keep]=list[i];
    ++keep;
  }
  for(unsigned i=keep;i<count;i++) list[i]={};
  return keep;
}
struct PortalInfo {
  char ssid[24] = {}, pass[17] = {}, pin[7] = {}, digest[17] = {};
  enum Phase { Closed, Opening, Ready, Writing, Review, Failed, Restart } phase = Closed;
  int progress = 0;
  bool saved = false;
  bool pinLimit = false;
};
extern std::atomic<Radio> radio;
inline std::atomic<bool> wifiPending{false};
extern std::atomic<Sync> sync;
extern std::atomic<bool> locked, needsSync, otaPending, storageError;
extern std::atomic<uint32_t> frames;
Options options();
void change(const Options &value);
bool setHome(const HomeOrder &order,unsigned face);
bool setDaily(unsigned minutes,bool enabled);
void publishTraits(const Traits &value);
Traits traits();
Wifi network();
bool setNetwork(const Wifi &wifi);
bool acquire(Radio purpose);
void release();
extern std::atomic<bool> closing;
void begin();
bool flush();
void diagnostics(char *line,size_t capacity);
bool runningDigest(char (&hex)[65]);
void poll();
void booted(bool displayStarted);
void motionProbe(bool ready);
bool setClock(time_t when);
bool setLocalClock(const LocalClock &clock);
bool ensureClock(unsigned timeoutMs);
bool applyConfig(cJSON *json);
bool readConfig(const char *body,size_t length);
bool readPanelConfig(const char *body,size_t length);
Forecast weather();
void publishWeather(const Forecast &data);
void pushCard(const Card &card, bool agenda);
void clearCards(bool agenda);
void removeAppleCard(uint32_t uid);
void removeAndroidCard(uint32_t uid);
inline void trimAndroid(Card *list,unsigned &n,uint32_t uid){
  if(!list)return;
  unsigned keep=0;
  for(unsigned i=0;i<n;++i){
    if(list[i].android && (!uid || list[i].uid==uid))continue;
    if(i!=keep)list[keep]=list[i];
    ++keep;
  }
  while(n>keep)list[--n]={};
}
void withdrawCall(uint32_t nonce);
// Only remove the local alert the user actually opened. Sync is separate
// and requires the handle advertised by the authorized phone.
inline bool removeAlert(Card *list,unsigned &n,uint32_t serial,uint32_t now) {
  if(!serial || !list)return false;
  for(unsigned i=0;i<n;++i)if(list[i].serial==serial){
    if(list[i].call && now-list[i].received<60000)return false;
    memmove(list+i,list+i+1,(n-i-1)*sizeof(Card));
    list[--n]={};
    return true;
  }
  return false;
}
bool dismissAlert(uint32_t serial);
Card card(unsigned index, bool agenda);
unsigned cardCount(bool agenda);
void portalOpen();
void portalClose();
void portalConfirm(bool ok);
PortalInfo portal();
void portalPoll();
}
