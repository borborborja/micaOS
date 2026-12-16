#pragma once
#include "model.h"

namespace Mica {
// All access after init belongs to the UI task. Only the single changed slot
// is committed to NVS. On reboot do not interpret an unset clock as a due time.
struct Reminder {
  uint32_t utc=0;
  char label[79]={};
  uint8_t notified=0;
  bool valid() const {
    const auto len=strnlen(label,sizeof(label));
    return validTime(utc) && notified<=1 && len<sizeof(label) && watchText(label,len);
  }
};
static_assert(sizeof(Reminder)==84,"On-flash reminder layout changed");

class Reminders {
public:
  using Commit=bool (*)(unsigned,const Reminder &);
  static constexpr unsigned capacity=6;
private:
  Reminder entries[capacity];
  Commit save;
  bool write(unsigned slot,Reminder item) {
    if(slot>=capacity || (item.utc && !item.valid()) || !save(slot,item)) return false;
    entries[slot]=item;
    return true;
  }
public:
  explicit Reminders(Commit toFlash):save(toFlash){}
  void restore(unsigned slot,const Reminder &item) {
    if(slot<capacity && item.valid()) entries[slot]=item;
  }
  unsigned count() const {
    unsigned n=0;
    for (const auto &item:entries) if(item.utc)++n;
    return n;
  }
  int find(unsigned position) const {
    // At most six entries. Unacknowledged past alerts come after upcoming ones.
    auto before=[](const Reminder &a, const Reminder &b) {
      return a.notified!=b.notified?a.notified<b.notified:a.utc<b.utc;
    };
    for(unsigned i=0;i<capacity;i++){
      const auto &a=entries[i];
      if(!a.utc)continue;
      unsigned rank=0;
      for(unsigned j=0;j<capacity;j++){
        const auto &b=entries[j];
        if(b.utc && (before(b,a) || (j<i && a.utc==b.utc && a.notified==b.notified)))++rank;
      }
      if(rank==position)return int(i);
    }
    return -1;
  }
  Reminder read(int slot) const {
    return slot>=0 && unsigned(slot)<capacity ? entries[slot] : Reminder{};
  }
  bool add(time_t now,unsigned minutes,const char *label) {
    if(!validTime(now) || !minutes || minutes>1440 || !label || strlen(label)>=sizeof(Reminder::label)) return false;
    const auto due=int64_t(now)+int64_t(minutes)*60;
    if(due>=4102444800LL)return false;
    Reminder r;
    r.utc=uint32_t(due);
    memcpy(r.label,label,strlen(label));
    for(unsigned i=0;i<capacity;i++)if(!entries[i].utc)return write(i,r);
    return false;
  }
  int next() const {
    int index=-1;
    for(unsigned i=0;i<capacity;++i) {
      const auto &r=entries[i];
      if(r.utc && !r.notified && (index<0 || r.utc<entries[index].utc)) index=int(i);
    }
    return index;
  }
  uint32_t wakeIn(time_t now,uint32_t normal) const {
    const auto i=next();
    if(i<0 || !validTime(now))return normal;
    const int64_t delta=(int64_t(entries[i].utc)-now)*1000LL;
    if(delta<=0)return 1;
    return delta<normal?uint32_t(delta):normal;
  }
  int take(time_t now) {
    if(!validTime(now))return -1;
    const int index=next();
    if(index<0 || entries[index].utc>now)return -1;
    auto &r=entries[index];
    r.notified=1;
    // Even on a flash fault, do not ring in a loop. A failed commit will
    // cause this alert to show again once the device has rebooted.
    save(unsigned(index),r);
    return index;
  }
  bool snooze(int index,time_t now) {
    auto r=read(index);
    if(!r.utc || !validTime(now) || int64_t(now)+300>=4102444800LL)return false;
    r.notified=0;
    r.utc=uint32_t(now+300);
    return write(unsigned(index),r);
  }
  bool erase(int index) {
    return read(index).utc && write(unsigned(index),{});
  }
};
bool storeReminder(unsigned slot,const Reminder &item);
inline Reminders reminders(storeReminder);
}
