#pragma once
#include "device.h"
#include "agenda_alert.h"
#include <Arduino.h>

namespace Mica {
inline bool decimal(const char *s,size_t n,uint32_t &value) {
  if (!n || n>10) return false;
  uint64_t v=0;
  for (size_t i=0;i<n;++i) {
    if (s[i]<'0' || s[i]>'9') return false;
    v=10*v+(s[i]-'0');
  }
  if (v>UINT32_MAX) return false;
  value=uint32_t(v);
  return true;
}
inline void cardText(char *out,size_t cap,const char *in) {
  size_t end=min(strlen(in),cap-1);
  while (end && (uint8_t(in[end])&0xc0)==0x80) --end;
  memcpy(out,in,end);out[end]=0;
}
// A caller stages a complete snapshot before committing. A cancelled write,
// changed peer or truncated transfer can never publish part of an agenda.
struct AgendaBatch {
  Mica::Card *rows=nullptr;
  uint32_t token=0,total=0,used=0,startedAt=0,lead=0;
  void discard() {
    if(rows) for (uint32_t i=0;i<used;i++) rows[i]={};
    token=total=used=lead=0;
  }
  static bool field(char *&p,char separator,uint32_t &value) {
    auto *end=strchr(p,separator);
    if (!end || !decimal(p,end-p,value))return false;
    p=end+1;
    return true;
  }
  bool begin(char *p) {
    discard();
    uint32_t id,n;
    if(!field(p,',',id) || !id)return false;
    if(strchr(p,',')) {
      if(!field(p,',',n) || !decimal(p,strlen(p),lead) || !AgendaAlert::validLead(lead))return false;
    } else if(!decimal(p,strlen(p),n))return false;
    if(n>Mica::cardCapacity)return false;
    if(!rows)rows=static_cast<Mica::Card *>(ps_malloc(sizeof(Mica::Card)*Mica::cardCapacity));
    if(!rows)return false;
    startedAt=millis();token=id;total=n;
    return true;
  }
  bool valid(uint32_t id) const {return token && id==token && millis()-startedAt<30000;}
  bool append(char *p) {
    uint32_t id,index,from,to,whole;
    if(!field(p,',',id)||!valid(id)||!field(p,',',index)||index!=used||used>=total||
       !field(p,',',from)||!field(p,',',to)||!Mica::validTime(from)||!Mica::validTime(to)||to<=from||
       !field(p,'\t',whole)||whole>1)return false;
    auto *where=strchr(p,'\t');
    if(!where || where==p || strchr(where+1,'\t'))return false;
    *where++=0;
    auto &c=rows[used++];
    c={};c.utc=from;c.ends=to;c.allDay=whole;c.lead=whole?0:lead;
    cardText(c.title,sizeof(c.title),p);
    cardText(c.body,sizeof(c.body),where);
    return true;
  }
  bool control(char *p) {
    if(!*p){discard();Mica::clearCards(true);return true;}
    if(*p=='+')return begin(p+1);
    uint32_t id;
    const bool ok=*p=='=' && decimal(p+1,strlen(p+1),id) && valid(id) &&
                  used==total && Mica::replaceAgenda(rows,used);
    discard();
    return ok;
  }
};
}
