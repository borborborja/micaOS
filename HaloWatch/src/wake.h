#pragma once
#include "device.h"
#include "reminders.h"
#include <mutex>
#include <stdio.h>

// One owner for the watch schedule. The NimBLE callback never reads the UI's
// reminder slots and cannot write flash. The UI consumes checked requests and
// publishes one bounded, versioned snapshot for the approved Pocket client.
namespace Mica::Wake {
constexpr unsigned repeat=7, slots=8;
static_assert(Reminders::capacity+2==slots);
struct Memory {
  uint64_t client=0;
  uint32_t last=0,later=0;
  uint16_t minutes=0;
  uint8_t zone=0,sound=0;
  uint32_t magic=0x57414b31;
  bool valid() const {
    return magic==0x57414b31 && zone<timezoneCount && minutes<1440 && sound<4 &&
      (!last || validTime(last)) && (!later || validTime(later));
  }
};
static_assert(sizeof(Memory)==24);
bool save(const Memory &value);
struct Request {
  char op=0;
  uint64_t client=0;
  uint32_t a=0,b=0,c=0;
  bool parse(const char *s,size_t n) {
    if(!s || n<1 || n>38 || memchr(s,0,n))return false;
    op=*s++;--n;
    if(op=='?' || op==':' || op=='-') {
      if(n!=16)return false;
      for(unsigned i=0;i<16;++i) {
        const auto ch=s[i];
        if(!(ch>='0' && ch<='9') && !(ch>='a' && ch<='f'))return false;
        client=client*16+(ch<='9'?ch-'0':ch-'a'+10);
      }
      return client!=0;
    }
    const unsigned fields=(op=='=' || op=='x' || op=='Z')?3:
       (op=='S' || op=='A' || op=='+' || op=='~' || op=='%')?2:0;
    if(!fields)return false;
    uint32_t *parts[]={&a,&b,&c};
    for(unsigned i=0;i<fields;++i){
      unsigned digits=0;
      uint64_t x=0;
      while(n && *s>='0' && *s<='9'){
        x=x*10+(*s++-'0');--n;
        if(++digits>10 || x>0xffffffffu)return false;
      }
      if(!digits)return false;
      *parts[i]=uint32_t(x);
      if(i+1<fields) {
        if(!n || *s++!=',')return false;
        --n;
      }
    }
    if(n)return false;
    switch(op) {
      case '=':return a && b<1440 && c<2;
      case '+':return a && b<1440;
      case '~':return a && b<4;
      case 'x':return a && b>0 && b<slots && validTime(c);
      case '%':return (!a && !b) || (validTime(a) && b>=1 && b<=4);
      default:return a<slots && validTime(b) && (op!='Z' || validTime(c));
    }
  }
  bool allowedLocked() const { return op=='S'||op=='Z'||op=='A'||op=='-'||op=='%'; }
};
struct Plan {
  uint32_t at[slots]={};
  uint16_t minutes=0;
  uint8_t enabled=0,zone=0,sound=0;
  uint32_t revision() const {
    // Change detector only. Authentication is provided by both LE Secure
    // Connections and explicit device approval, never by this number.
    uint32_t h=2166136261u;
    for(auto atTime:at)h=(h^atTime)*16777619u;
    return (((h^minutes)*16777619u)^(zone<<4)^(sound<<1)^enabled)|0x80000000u;
  }
  void format(char *out,size_t cap) const {
    snprintf(out,cap,"U=%lu,%u,%u,%u,%u,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu",
      (unsigned long)revision(),unsigned(zone),unsigned(minutes),unsigned(enabled),unsigned(sound),
      (unsigned long)at[0],(unsigned long)at[1],(unsigned long)at[2],(unsigned long)at[3],
      (unsigned long)at[4],(unsigned long)at[5],(unsigned long)at[6],(unsigned long)at[7]);
  }
};
// A daily bell rings once per local date. Skip the nonexistent spring minute
// and the second occurrence of a folded minute after the first has rung.
inline int localDay(time_t stamp) {
  tm t{};
  return validTime(stamp) && localtime_r(&stamp,&t) ? t.tm_year*366+t.tm_yday:-1;
}
inline uint32_t following(time_t now,unsigned minutes,uint32_t last) {
  if(!validTime(now) || minutes>=1440)return 0;
  const auto exclude=localDay(last);
  auto cursor=now-now%60-1;
  for(unsigned i=0;i<4;i++) {
    auto pick=nextAlarm(cursor,minutes);
    if(pick && localDay(pick)!=exclude)return uint32_t(pick);
    // Move to the following local midnight, not simply 24 hours later.
    auto pivot=pick?pick:cursor;
    tm tmLocal{};
    if(!localtime_r(&pivot,&tmLocal))return 0;
    tmLocal.tm_hour=tmLocal.tm_min=tmLocal.tm_sec=0;
    tmLocal.tm_mday++;tmLocal.tm_isdst=-1;
    auto midnight=mktime(&tmLocal);
    if(!validTime(midnight) || midnight<=pivot)return 0;
    // If nextAlarm failed because tomorrow has a gap, midday of the next
    // day will be retried on the next iteration.
    cursor=midnight-1;
    if(cursor<=pivot)cursor=midnight;
    if(!pick && cursor==midnight-1)cursor=midnight;
    if(!minutes && localDay(midnight)!=exclude && midnight>=now-now%60)return uint32_t(midnight);
  }
  return 0;
}

constexpr size_t replySize=144;
// A compatible Android clock can advertise its next scheduled time. It
// never becomes a durable Mica alarm. Only an identified *ringing* notification
// can offer a stop button and a physical tap consumes that offer once.
struct Handset {
  enum State : uint8_t { Idle, Scheduled, ReadOnly, Action, Failed, Waiting };
  uint32_t when=0,request=0;
  State state=Idle;
  bool dismissed=false;
  bool showing() const {return !dismissed && state>=ReadOnly;}
};
class Sync {
  mutable std::mutex guard;
  Memory prefs;
  Request incoming,external;
  Handset phone;
  uint32_t externalSince=0;
  Plan plan;
  bool connected=false,dirty=false,again=false,forget=false;
  uint64_t candidate=0;
  uint32_t asked=0,retryAt=0,lastSent=0;
  uint8_t retry=0;
  const char *notice=nullptr;
  Request handled;
  // UI-owned. Daily, one-off and snoozed daily occurrences have distinct
  // identities even if they coincide. A stale Stop never matches tomorrow.
  int live=-1;
  uint32_t fired=0,cachedMinute=0,cachedDaily=0,waiting=0;
  bool persist(Memory value) {
    if(!value.valid() || !save(value))return false;
    prefs=value;cachedMinute=0;
    return true;
  }
  void rebuild(time_t now,const Options &o,const Reminders &list) {
    Plan next;
    next.minutes=o.alarm;next.zone=o.zone;next.enabled=o.daily;next.sound=prefs.sound;
    const bool real=validTime(now);
    if(!o.daily || !real || o.alarm!=plan.minutes || o.zone!=plan.zone ||
       (waiting && (now<waiting || int64_t(now)-waiting>120)))waiting=0;
    if(o.daily && real) {
      const auto minute=uint32_t(now)/60;
      if(cachedMinute!=minute||o.alarm!=plan.minutes||o.zone!=plan.zone||!plan.enabled) {
        cachedMinute=minute;
        cachedDaily=following(now,o.alarm,prefs.minutes==o.alarm && prefs.zone==o.zone?prefs.last:0);
      }
      if(cachedDaily && cachedDaily<=now && live!=0)waiting=cachedDaily;
      next.at[0]=waiting?waiting:cachedDaily;
    }
    next.at[repeat]=prefs.later;
    for(unsigned i=1;i<repeat;++i) {
      auto r=list.read(int(i)-1);
      if(r.alarm() && !r.past())next.at[i]=r.utc;
    }
    if(live>=0)next.at[live]=fired;
    if(next.revision()!=plan.revision())dirty=true;
    plan=next;
  }
  void emit(int slot,uint32_t utc,uint32_t until,uint32_t ms) {
    if(!prefs.client)return;
    handled={until?'Z':'S',prefs.client,uint32_t(slot),utc,until};
    retry=6;retryAt=lastSent=ms;
  }
  bool act(Chrono &clock,int &active,Reminders &list,uint32_t until,uint32_t ms) {
    if(live<0)return false;
    if(live==0 || unsigned(live)==repeat) {
      Memory next=prefs;
      if(until || unsigned(live)==repeat)next.later=until;
      if(next.later!=prefs.later && !persist(next))return false;
    } else {
      auto item=list.read(live-1);
      if(item.utc!=fired || !item.alarm())return false;
      if(until) {
        if(!list.snooze(live-1,time_t(until)-300))return false;
      } else if(!list.erase(live-1))return false;
    }
    emit(live,fired,until,ms);
    clock.bell=Chrono::None;
    active=live=-1;fired=0;dirty=true;
    return true;
  }
  void disconnectLocked() {
    connected=dirty=again=false;
    candidate=0;incoming={};external={};phone={};notice=nullptr;
  }
  void process(const Request &r,Options &o,Chrono &clock,int &active,Reminders &list,time_t now,uint32_t ms) {
    if(r.op=='-') {
      if(prefs.client==r.client) {
        auto updated=prefs;updated.client=0;
        if(!persist(updated)){notice="U!save";return;}
        disconnectLocked();handled={};
      }
      return;
    }
    if(locked && !r.allowedLocked()){notice="U!lock";return;}
    if(r.op=='?' || r.op==':') {
      disconnectLocked();
      if(prefs.client==r.client) {
        connected=dirty=true;
        if(handled.client==r.client && ms-lastSent<75000) {retry=3;retryAt=ms;}
      } else {
        if(r.op==':')notice="U!off";
        else {candidate=r.client;asked=ms;notice="U!confirm";}
      }
      return;
    }
    if(!connected || !prefs.client){notice="U!pair";return;}
    if(r.op=='A') {
      if(handled.a==r.a && handled.b==r.b){handled={};retry=0;}
      return;
    }
    dirty=true;
    if(!validTime(now)){notice="U!time";return;}
    if(r.op=='S' || r.op=='Z') {
      if(int(r.a)==live && fired==r.b && int64_t(now)-r.b>=0 && int64_t(now)-r.b<90) {
        if(r.op=='Z' && (int64_t(r.c)-now<210 || int64_t(r.c)-now>305)){notice="U!time";return;}
        if(!act(clock,active,list,r.c,ms)){
          if(!r.c){
            emit(live,fired,0,ms);clock.bell=Chrono::None;active=live=-1;fired=0;
          }
          notice="U!save";
        }
      } else if(handled.a==r.a && handled.b==r.b && handled.client==prefs.client && ms-lastSent<75000) {
        retry=3;retryAt=ms;
      } else notice="U!late";
      return;
    }
    if(plan.revision()!=r.a || live>=0){notice="U!changed";return;}
    if(r.op=='='){
      if(!setDaily(r.b,r.c!=0)){notice="U!save";return;}
      o=options();
    } else if(r.op=='~'){
      auto next=prefs;next.sound=uint8_t(r.b);
      if(!persist(next))notice="U!save";
    } else if(r.op=='+'){
      auto pick=nextAlarm(now,r.b);
      if(!pick){notice="U!time";return;}
      for(unsigned i=1;i<slots;i++)if(plan.at[i]==pick){notice="U!duplicate";return;}
      char label[12];snprintf(label,sizeof(label),"%02u:%02u",unsigned(r.b/60),unsigned(r.b%60));
      if(!list.at(now,pick,label,true))notice=list.count()>=Reminders::capacity?"U!full":"U!save";
    } else if(r.op=='x') {
      if(plan.at[r.b]!=r.c){notice="U!changed";return;}
      if(r.b==repeat) {
        auto next=prefs;next.later=0;
        if(!persist(next))notice="U!save";
      } else if(!list.erase(int(r.b)-1))notice="U!save";
    }
  }
public:
  void restore(const Memory &value) { if(value.valid())prefs=value; }
  // The following entry points are called by the radio task or GATT callback.
  bool input(const char *data,size_t size) {
    Request request;
    if(!request.parse(data,size) || (locked && !request.allowedLocked()))return false;
    std::lock_guard<std::mutex> hold(guard);
    if(request.op=='%') {
      if(!connected || !prefs.client)return false;
      external=request;return true;
    }
    if(incoming.op && request.op!='-' && request.op!='S' && request.op!='Z') {
      if(request.op=='A')return true;
      if(incoming.op!='A')return false;
    }
    incoming=request;return true;
  }
  void disconnect(bool erase=false) {
    std::lock_guard<std::mutex> hold(guard);
    disconnectLocked();
    if(erase)forget=true;
  }
  bool response(char (&out)[replySize],uint32_t ms,bool &whenLocked) {
    std::lock_guard<std::mutex> hold(guard);
    whenLocked=false;
    if(connected && handled.op && retry && handled.client==prefs.client && due(ms,retryAt)) {
      if(ms-lastSent<75000) {
        snprintf(out,replySize,"U%c%lu,%lu,%lu",handled.op,
          (unsigned long)handled.a,(unsigned long)handled.b,(unsigned long)handled.c);
        --retry;retryAt=ms+700;whenLocked=true;
        return true;
      }
      handled={};retry=0;
    }
    if(connected && phone.request && phone.state==Handset::Waiting) {
      snprintf(out,replySize,"U%%%lu,5",(unsigned long)phone.request);
      phone.request=0;whenLocked=true;
      return true;
    }
    if(locked){again=true;return false;}
    if(notice){snprintf(out,replySize,"%s",notice);notice=nullptr;return true;}
    if(!connected || (!dirty && !again))return false;
    plan.format(out,replySize);
    dirty=again=false;
    return true;
  }
  void resend() {
    std::lock_guard<std::mutex> hold(guard);
    again=true;
  }
  // A signed-in settings client may change the tone concurrently.
  uint8_t sound() const {std::lock_guard<std::mutex> hold(guard);return prefs.sound;}
  bool shared() const {std::lock_guard<std::mutex> hold(guard);return prefs.client!=0;}
  bool tune(uint8_t value) {
    std::lock_guard<std::mutex> hold(guard);
    auto next=prefs;next.sound=value;
    return persist(next);
  }
  uint64_t pending() {
    std::lock_guard<std::mutex> hold(guard);
    return candidate;
  }
  bool decide(uint64_t client,bool accept,uint32_t ms) {
    std::lock_guard<std::mutex> hold(guard);
    if(!client || candidate!=client || locked || ms-asked<450 || ms-asked>=45000)return false;
    candidate=0;
    if(accept){
      auto value=prefs;value.client=client;
      if(!persist(value)){notice="U!save";return false;}
      connected=dirty=true;
      handled={};notice=nullptr;
    } else notice="U!no";
    return true;
  }
  bool revoke() {
    std::lock_guard<std::mutex> hold(guard);
    auto next=prefs;next.client=0;
    if(!persist(next))return false;
    const bool tell=connected;
    disconnectLocked();handled={};
    if(tell)notice="U!off";
    return true;
  }
  Handset mobile() {
    std::lock_guard<std::mutex> hold(guard);
    return phone;
  }
  bool stopMobile(uint32_t ms) {
    std::lock_guard<std::mutex> hold(guard);
    if(connected && phone.state==Handset::Action && !phone.dismissed){
      phone.request=phone.when;
      phone.state=Handset::Waiting;externalSince=ms;return false;
    }
    if(phone.state==Handset::Waiting)return false;
    phone.dismissed=true;return true;
  }
  bool firing() const {return live>=0;}
  uint32_t snoozed() const {std::lock_guard<std::mutex> hold(guard);return prefs.later;}
  uint32_t wakeIn(time_t now,uint32_t normal) const {
    std::lock_guard<std::mutex> hold(guard);
    if(!prefs.later || !validTime(now))return normal;
    const int64_t delta=(int64_t(prefs.later)-now)*1000;
    if(delta<=0)return 1;
    return delta<normal?uint32_t(delta):normal;
  }
  void silence(Chrono &clock,int &active,uint32_t ms) {
    std::lock_guard<std::mutex> hold(guard);
    if(live>=0)emit(live,fired,0,ms);
    clock.bell=Chrono::None;active=live=-1;fired=0;dirty=true;
  }
  bool dismiss(Chrono &clock,int &active,Reminders &list,bool later,time_t now,uint32_t ms) {
    if(later && (!validTime(now) || !validTime(now+300)))return false;
    std::lock_guard<std::mutex> hold(guard);
    if(!act(clock,active,list,later?uint32_t(now+300):0,ms))return false;
    rebuild(now,options(),list);
    return true;
  }
  void tick(Chrono &clock,int &active,Options &o,Reminders &list,time_t now,int64_t uptime,uint32_t ms) {
    std::lock_guard<std::mutex> hold(guard);
    if(forget) {
      auto next=prefs;next.client=0;
      if(persist(next))forget=false;
      handled={};
    }
    if(candidate && (locked || ms-asked>=45000)){candidate=0;notice="U!no";}
    if(external.op) {
      Request r=external;external={};
      const int64_t delta=int64_t(r.a)-now;
      if(!r.a)phone={};
      else if(connected && validTime(now) && delta>=-90 &&
              (r.b==Handset::Scheduled || delta<=10)) {
        if(phone.when!=r.a)phone={};
        if(phone.state!=Handset::Waiting || r.b==Handset::Failed) {
          phone.when=r.a;phone.state=Handset::State(r.b);
          if(r.b==Handset::Failed)phone.request=0;
        }
      }
    }
    if(phone.when && (!validTime(now) || int64_t(now)-phone.when>=90))phone={};
    if(phone.state==Handset::Waiting && ms-externalSince>=4200){
      phone.request=0;phone.state=Handset::Failed;
    }
    if(clock.bell==Chrono::Handset && (!phone.showing() || uptime-clock.rang>=60000)){
      phone.dismissed=true;clock.bell=Chrono::None;
    }
    if(live>=0 && uptime-clock.rang>=60000) {
      emit(live,fired,0,ms);
      live=active=-1;fired=0;clock.bell=Chrono::None;dirty=true;
    }
    if(clock.bell!=Chrono::None && uptime-clock.rang>=60000)clock.bell=Chrono::None;
    rebuild(now,o,list);
    if(clock.bell==Chrono::None && validTime(now)) {
      if(plan.at[0] && plan.at[0]<=now) {
        live=0;fired=plan.at[0];waiting=0;
        auto next=prefs;next.last=fired;next.minutes=o.alarm;next.zone=o.zone;
        if(!persist(next)){prefs=next;cachedMinute=0;}
        clock.bell=Chrono::Alarm;
      } else if(prefs.later && prefs.later<=now) {
        live=repeat;fired=prefs.later;
        auto next=prefs;next.later=0;
        if(!persist(next))prefs=next;
        clock.bell=Chrono::Alarm;
      } else if(phone.showing()){
        active=-1;clock.bell=Chrono::Handset;
      } else if(clock.timer && uptime>=clock.timer) {
        clock.tick(uptime,o,nullptr);
      } else {
        active=list.take(now);
        if(active>=0) {
          auto item=list.read(active);
          if(item.alarm()){live=active+1;fired=item.utc;}
          clock.bell=Chrono::Timed;
        }
      }
      if(clock.bell!=Chrono::None)clock.rang=uptime;
    }
    // A timer reaching zero must not replace an alarm already on screen.
    if(clock.bell==Chrono::None)clock.tick(uptime,o,nullptr);
    if(incoming.op) {
      auto r=incoming;incoming={};
      process(r,o,clock,active,list,now,ms);
      rebuild(now,o,list);
    }
  }
};
inline Sync shared;
}
