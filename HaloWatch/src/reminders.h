#pragma once
#include "model.h"
#include <mutex>

namespace Mica {
// Return the next real instant at the requested local time. At the autumn
// fold the earlier future occurrence wins. Never normalise a spring gap to
// a different hour or silently skip tomorrow's wake-up.
inline time_t nextAlarm(time_t now,unsigned minutes) {
  if(!validTime(now) || minutes>=1440)return 0;
  tm local{};
  if(!localtime_r(&now,&local))return 0;
  const unsigned current=local.tm_hour*60+local.tm_min;
  for(int day=0;day<2;day++) {
    if(day) {
      local.tm_hour=12;local.tm_min=local.tm_sec=0;
      local.tm_mday++;local.tm_isdst=-1;
      const auto noon=mktime(&local);
      if(!validTime(noon) || !localtime_r(&noon,&local))return 0;
    }
    time_t soonest=0;
    for(int mode=-1;mode<=1;++mode) {
      auto requested=local;
      requested.tm_hour=minutes/60;requested.tm_min=minutes%60;
      requested.tm_sec=0;requested.tm_isdst=mode;
      const auto utc=mktime(&requested);
      if(!validTime(utc) || utc<=now || (soonest && utc>=soonest))continue;
      tm check{};
      if(localtime_r(&utc,&check) && check.tm_year==local.tm_year && check.tm_yday==local.tm_yday &&
         unsigned(check.tm_hour*60+check.tm_min)==minutes && check.tm_sec==0)soonest=utc;
    }
    if(soonest || minutes>current)return soonest;
  }
  return 0;
}

// The UI owns alarms. A consented portable transfer can also read or insert
// a reminder from loop(). Serialize complete slot changes, including NVS.
struct Reminder {
  uint32_t utc=0;
  char label[79]={};
  uint8_t notified=0; // bit 0 already displayed, bit 1 one-shot wake-up
  bool past() const {return notified&1;}
  bool alarm() const {return notified&2;}
  bool valid() const {
    const auto len=strnlen(label,sizeof(label));
    return validTime(utc) && notified<=3 && len<sizeof(label) && watchText(label,len);
  }
};
static_assert(sizeof(Reminder)==84,"On-flash reminder layout changed");

class Reminders {
public:
  using Commit=bool (*)(unsigned,const Reminder &);
  static constexpr unsigned capacity=6;
private:
  Reminder entries[capacity];
  mutable std::mutex guard;
  Commit save;
  bool write(unsigned slot,Reminder item) {
    if(slot>=capacity || (item.utc && !item.valid()) || !save(slot,item)) return false;
    entries[slot]=item;
    return true;
  }
public:
  explicit Reminders(Commit toFlash):save(toFlash){}
  void restore(unsigned slot,const Reminder &item) {
    std::lock_guard<std::mutex> hold(guard);
    if(slot<capacity && item.valid()) entries[slot]=item;
  }
  unsigned count() const {
    std::lock_guard<std::mutex> hold(guard);
    unsigned n=0;
    for (const auto &item:entries) if(item.utc)++n;
    return n;
  }
  int find(unsigned position) const {
    std::lock_guard<std::mutex> hold(guard);
    // At most six entries. Unacknowledged past alerts come after upcoming ones.
    auto before=[](const Reminder &a, const Reminder &b) {
      return a.past()!=b.past()?a.past()<b.past():a.utc<b.utc;
    };
    for(unsigned i=0;i<capacity;i++){
      const auto &a=entries[i];
      if(!a.utc)continue;
      unsigned rank=0;
      for(unsigned j=0;j<capacity;j++){
        const auto &b=entries[j];
        if(b.utc && (before(b,a) || (j<i && a.utc==b.utc && a.past()==b.past())))++rank;
      }
      if(rank==position)return int(i);
    }
    return -1;
  }
  Reminder read(int slot) const {
    std::lock_guard<std::mutex> hold(guard);
    return entry(slot);
  }
  bool add(time_t now,unsigned minutes,const char *label) {
    if(!validTime(now) || !minutes || minutes>1440) return false;
    return at(now,int64_t(now)+int64_t(minutes)*60,label);
  }
  bool at(time_t now,int64_t due,const char *label,bool alarm=false) {
    if(!validTime(now)||due<=now||due>=4102444800LL||due-now>26*3600 ||
       !label || strlen(label)>=sizeof(Reminder::label))return false;
    Reminder r;
    r.notified=alarm?2:0;
    r.utc=uint32_t(due);
    memcpy(r.label,label,strlen(label));
    std::lock_guard<std::mutex> hold(guard);
    for(unsigned i=0;i<capacity;i++)if(!entries[i].utc)return write(i,r);
    return false;
  }
private:
  Reminder entry(int slot) const {
    return slot>=0 && unsigned(slot)<capacity ? entries[slot] : Reminder{};
  }
  int upcoming() const {
    int index=-1;
    for(unsigned i=0;i<capacity;++i) {
      const auto &r=entries[i];
      if(r.utc && !r.past() && (index<0 || r.utc<entries[index].utc)) index=int(i);
    }
    return index;
  }
public:
  int next() const {
    std::lock_guard<std::mutex> hold(guard);
    return upcoming();
  }
  uint32_t wakeIn(time_t now,uint32_t normal) const {
    std::lock_guard<std::mutex> hold(guard);
    const auto i=upcoming();
    if(i<0 || !validTime(now))return normal;
    const int64_t delta=(int64_t(entries[i].utc)-now)*1000LL;
    if(delta<=0)return 1;
    return delta<normal?uint32_t(delta):normal;
  }
  int take(time_t now) {
    if(!validTime(now))return -1;
    std::lock_guard<std::mutex> hold(guard);
    const int index=upcoming();
    if(index<0 || entries[index].utc>now)return -1;
    auto &r=entries[index];
    r.notified|=1;
    // Even on a flash fault, do not ring in a loop. A failed commit will
    // cause this alert to show again once the device has rebooted.
    save(unsigned(index),r);
    return index;
  }
  bool snooze(int index,time_t now) {
    std::lock_guard<std::mutex> hold(guard);
    auto r=entry(index);
    if(!r.utc || !validTime(now) || int64_t(now)+300>=4102444800LL)return false;
    r.notified&=2;
    r.utc=uint32_t(now+300);
    return write(unsigned(index),r);
  }
  bool erase(int index) {
    std::lock_guard<std::mutex> hold(guard);
    return entry(index).utc && write(unsigned(index),{});
  }
};
bool storeReminder(unsigned slot,const Reminder &item);
inline Reminders reminders(storeReminder);
}
