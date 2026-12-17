#pragma once
#include "device.h"
#include "reminders.h"
#include "../localization.h"

// One small, short-lived selection from Pocket's ten cards. Never sort or
// mutate the feed: its original indexes still drive the horizontal pages.
namespace Mica {
struct Day {
  enum Kind : uint8_t { Empty, Event, Reminder, Alarm };
  Kind kind=Empty;
  uint8_t index=0,rank=255;
  bool allDay=false;
  uint32_t start=0,end=0;
  char title[79]{};

  void consider(const Card &c,unsigned pos,time_t now){
    if (!c.title[0] || pos>=cardCapacity)return;
    const bool known=validTime(now) && validTime(c.utc);
    if(known && (c.ends ? c.ends<=now : c.utc+60u<=now))return;
    // Keep an ongoing meeting visible. An all-day event shouldn't obscure
    // the next timed event, even if Pocket sent it first.
    const auto priority=!known?4:c.utc>now?(c.allDay?3:1):(c.allDay?2:0);
    if(rank<priority || (priority==rank && (priority==0 ? c.utc<=start : c.utc>=start)))return;
    kind=Event;index=uint8_t(pos);rank=uint8_t(priority);
    start=c.utc;end=c.ends;allDay=c.allDay;
    memcpy(title,c.title,sizeof(c.title));title[sizeof(c.title)-1]=0;
  }
  void read(time_t now){
    *this={};
    if(locked)return;
    const auto n=cardCount(true);
    for(unsigned i=0;i<n;++i)consider(card(i,true),i,now);
    if(kind==Event)return;
    const auto r=reminders.read(reminders.next());
    if(r.utc && (!validTime(now) || r.utc>=now)){
      kind=Reminder;start=r.utc;
      memcpy(title,r.label,sizeof(title));title[sizeof(title)-1]=0;
      return;
    }
    const auto prefs=options();
    if(prefs.daily){kind=Alarm;start=prefs.alarm;}
  }
  const char *name()const{
    if(kind==Alarm)return tr({"Daily alarm","Alarma diaria","Alarma diària","Sveglia giornaliera"});
    if(kind==Reminder&&!title[0])return tr({"Reminder","Recordatorio","Recordatori","Promemoria"});
    return title;
  }
  void when(time_t now,char *out,size_t cap)const{
    if(kind==Alarm){snprintf(out,cap,"%02u:%02u",unsigned(start/60),unsigned(start%60));return;}
    if(!validTime(start)){snprintf(out,cap,"%s",tr({"Agenda","Agenda","Agenda","Agenda"}));return;}
    const bool active=validTime(now)&&now>=start&&!allDay&&end>now;
    const time_t stamp=active?end:start;
    tm local{};
    localtime_r(&stamp,&local);
    if(allDay){
      snprintf(out,cap,"%02d/%02d · %s",local.tm_mday,local.tm_mon+1,
               tr({"All day","Todo el día","Tot el dia","Tutto il giorno"}));
    }else if(active){
      snprintf(out,cap,tr({"Now · until %02d:%02d","En curso · hasta las %02d:%02d",
                           "En curs · fins a les %02d:%02d","In corso · fino alle %02d:%02d"}),local.tm_hour,local.tm_min);
    }else if(validTime(now)&&start>now&&start-now<=3600){
      const unsigned minutes=unsigned((start-now+59)/60);
      snprintf(out,cap,tr({"In %u min · %02d:%02d","En %u min · %02d:%02d",
                           "D’aquí a %u min · %02d:%02d","Tra %u min · %02d:%02d"}),minutes,local.tm_hour,local.tm_min);
    }else strftime(out,cap,"%d/%m · %H:%M",&local);
  }
};
}
