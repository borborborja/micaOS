#pragma once
#include "device.h"

namespace Mica::AgendaAlert {
// These helpers run under the device's feed lock on bounded arrays of ten.
// No event identifiers, attendees or descriptions are requested from Pocket.
inline bool validLead(unsigned lead){
  return lead==0 || lead==5 || lead==10 || lead==15 || lead==30;
}
inline bool same(const Card &a,const Card &b){
  return !a.allDay && !b.allDay && a.utc==b.utc && !strcmp(a.title,b.title);
}
inline bool contains(const Card &item,const Card *list,unsigned count){
  for(unsigned i=0;i<count;++i)
    if(list[i].lead && same(item,list[i]) && !strcmp(item.body,list[i].body))return true;
  return false;
}
inline unsigned trim(Card *feed,unsigned messages,const Card *list,unsigned count,time_t now){
  unsigned keep=0;
  for(unsigned i=0;i<messages;++i) {
    auto &item=feed[i];
    if(item.lead && ((validTime(now) && item.utc<=now) || !contains(item,list,count)))continue;
    if(keep!=i)feed[keep]=item;
    ++keep;
  }
  for(unsigned i=keep;i<messages;++i)feed[i]={};
  return keep;
}
inline void replace(Card *events,unsigned &n,const Card *incoming,unsigned count){
  bool seen[cardCapacity]={};
  for(unsigned i=0;i<count;++i)
    for(unsigned j=0;j<n;++j)
      if(events[j].announced && same(events[j],incoming[i])){seen[i]=true;break;}
  for(unsigned i=0;i<count;++i) {
    events[i]=incoming[i];
    events[i].announced=seen[i];
  }
  for(unsigned i=count;i<n;++i)events[i]={};
  n=count;
}
// Roll the ten Avui cards when an event ends or another enters the next
// 24 hours, even if the companion is asleep. Keep the calendar revision
// stable, and use indices instead of another 3 KiB array on the stack.
inline void project(Diary::Book &book,Card *cards,unsigned &count,time_t now){
  if(!validTime(now) || (book.at<=now && now<book.nextChange))return;
  book.at=uint32_t(now);book.nextChange=UINT32_MAX;
  uint8_t selected[cardCapacity];
  bool seen[cardCapacity]={};
  unsigned n=0;
  for(unsigned all=0;all<2;++all){
    for(unsigned i=0;i<book.span.count && n<cardCapacity;++i){
      const auto &e=book.events[i];
      if(e.start>=now+86400){
        const auto due=e.start-86400+1;
        if(due<book.nextChange)book.nextChange=due;
        break;
      }
      if(e.whole()!=bool(all) || e.end<=now)continue;
      if(e.end<book.nextChange)book.nextChange=e.end;
      for(unsigned j=0;j<count;++j)if(cards[j].announced && cards[j].utc==e.start &&
          !e.whole() && !strcmp(cards[j].title,e.title)){seen[n]=true;break;}
      selected[n++]=uint8_t(i);
    }
  }
  for(unsigned i=0;i<n;++i){
    const auto &e=book.events[selected[i]];
    auto &c=cards[i];
    c={};c.utc=e.start;c.ends=e.end;c.allDay=e.whole();c.lead=c.allDay?0:book.lead;
    c.announced=seen[i];
    memcpy(c.title,e.title,sizeof(e.title));
    memcpy(c.body,e.place,sizeof(e.place));
  }
  for(unsigned i=n;i<count;++i)cards[i]={};
  count=n;
}
inline void advance(Diary::Store &source,Card *cards,unsigned &count,time_t now){
  if(source.book && source.book->span.from)project(*source.book,cards,count,now);
  else{
    const auto before=count;
    count=pruneAgenda(cards,count,now);
    if(before!=count)++source.revision;
  }
}
inline bool next(Card &notice,Card *events,unsigned n,time_t now){
  if(!validTime(now))return false;
  unsigned first=n;
  for (unsigned i=0;i<n;++i) {
    auto &c=events[i];
    if(!c.lead || c.announced || c.allDay || now>=c.utc || c.utc-now>60*c.lead) continue;
    if(first==n || events[first].utc>c.utc) first=i;
  }
  if(first==n)return false;
  notice=events[first];
  for(unsigned i=0;i<n;++i)if(same(events[i],notice))events[i].announced=true;
  return true;
}
inline bool mayInterrupt(const Card &recent,uint32_t now){
  return !recent.serial || now-recent.received>=(recent.call ? 60000u:8000u);
}
}
