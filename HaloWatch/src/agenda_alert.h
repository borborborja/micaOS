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
