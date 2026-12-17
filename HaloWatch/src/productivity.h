#pragma once
#include "model.h"
#include <stdio.h>

// Optional native packages share Studio's verified, atomic file format.
// No server credentials, executable code or URLs live in either record.
namespace Productivity {
inline bool date(uint32_t value){
  if(!value)return true;
  Mica::LocalClock d;
  d.day=value%100;d.month=value/100%100;d.year=value/10000;
  return d.year>=1900 && d.year<=2199 && d.month>=1 && d.month<=12 && d.day>=1 && d.day<=d.days();
}
inline uint32_t dayAt(time_t stamp){
  tm t{};
  if(!Mica::validTime(stamp) || !localtime_r(&stamp,&t))return 0;
  return uint32_t(t.tm_year+1900)*10000+(t.tm_mon+1)*100+t.tm_mday;
}
struct Timer {
  enum Phase : uint8_t {Work,Short,Long};
  enum State : uint8_t {Ready,Running,Paused};
  static constexpr unsigned bytes=32;
  uint8_t minutes[3]={25,5,15},every=4,round=0;
  Phase phase=Work;
  State state=Ready;
  uint8_t sound=1;
  uint32_t remaining=1500000,today=0,day=0,total=0;
  uint64_t anchor=0;
  uint32_t duration() const {return minutes[phase]*60000u;}
  uint32_t left(uint64_t ms) const {
    if(state!=Running || ms<anchor)return remaining;
    return ms-anchor>=remaining?0:remaining-uint32_t(ms-anchor);
  }
  unsigned count(uint32_t localDay) const {return day==localDay?today:0;}
  void reset(Phase next=Work){
    phase=next;state=Ready;remaining=duration();anchor=0;
  }
  void restart(){round=0;reset();}
  bool toggle(uint64_t now){
    if(!left(now))return false;
    if(state==Running){remaining=left(now);state=Paused;}
    else{anchor=now;state=Running;}
    return true;
  }
  void advance(bool completed,uint32_t localDay){
    if(phase==Work){
      if(completed){
        today=count(localDay);day=localDay;
        if(today<9999)++today;
        if(total<99999999)++total;
        ++round;
      }
      reset(round==every?Long:Short);
    }else{
      if(phase==Long)round=0;
      reset();
    }
  }
  bool tick(uint64_t now,uint32_t localDay){
    if(state!=Running || left(now))return false;
    // Wait for a deliberate start. Sleeping through a break cannot count
    // another session, even if a clock sync jumps across several hours.
    advance(true,localDay);
    return true;
  }
  bool valid() const {
    return minutes[0] && minutes[0]<=90 && minutes[1] && minutes[1]<=60 &&
      minutes[2] && minutes[2]<=60 && every && every<=12 && phase<=Long &&
      round<=every && (phase==Long)==(round==every) && state<=Paused && sound<=1 &&
      remaining && remaining<=duration() && (state!=Ready || remaining==duration()) &&
      date(day) && today<=9999 && today<=total && total<=99999999;
  }
  bool pack(uint8_t *p,uint64_t now,time_t utc) const {
    if(!valid() || !left(now))return false;
    memcpy(p,"MPO1",4);
    memcpy(p+4,minutes,3);p[7]=every;p[8]=round;p[9]=phase;p[10]=state;p[11]=sound;
    const auto put=[&](unsigned at,uint32_t v){
      for(unsigned j=0;j<4;++j)p[at+j]=uint8_t(v>>(j*8));
    };
    put(12,left(now));put(16,today);put(20,day);put(24,total);
    put(28,state==Running && Mica::validTime(utc)?uint32_t(utc):0);
    return true;
  }
  bool unpack(const uint8_t *p,size_t n,uint64_t now,time_t utc){
    if(n!=bytes || memcmp(p,"MPO1",4))return false;
    memcpy(minutes,p+4,3);every=p[7];round=p[8];phase=Phase(p[9]);state=State(p[10]);sound=p[11];
    const auto get=[&](unsigned at){
      uint32_t v=0;
      for(unsigned j=0;j<4;++j)v|=uint32_t(p[at+j])<<(j*8);
      return v;
    };
    remaining=get(12);today=get(16);day=get(20);total=get(24);
    if(!valid())return false;
    anchor=now;
    // Within a boot only monotonic time is used. Across boots an invalid
    // RTC means pause; an expired interval completes once on the next tick.
    if(state==Running){
      const time_t saved=get(28);
      if(!Mica::validTime(saved) || !Mica::validTime(utc) || utc<saved)state=Paused;
      else{
        const uint64_t elapsed=uint64_t(utc-saved)*1000;
        remaining=elapsed>=remaining?0:remaining-uint32_t(elapsed);
      }
    }
    return true;
  }
};
constexpr unsigned titleBytes=80,limit=24,rowHeader=42,header=21;
constexpr unsigned rowBytes=rowHeader+titleBytes,maxBytes=header+limit*(rowBytes+1);
constexpr char zero[]="0000000000000000";
inline bool digest(const char *p){
  for(int i=0;i<16;++i)if(!(p[i]>='0' && p[i]<='9') && !(p[i]>='a' && p[i]<='f'))return false;
  return !p[16];
}
struct Task {
  char id[17]{},base[17]="0000000000000000",title[titleBytes+1]{};
  uint32_t due=0;
  uint8_t priority=0;
  bool done=false;
  bool linked() const {return strcmp(base,zero)!=0;}
  bool valid() const {
    return digest(id) && strcmp(id,zero) && digest(base) && !title[titleBytes] &&
       Mica::watchText(title,strlen(title)) && date(due) && priority<=9;
  }
  bool parse(const char *p,size_t n){
    if(n<=rowHeader || n>rowBytes || (p[32]!='0' && p[32]!='1') || p[33]<'0' || p[33]>'9')return false;
    memcpy(id,p,16);memcpy(base,p+16,16);id[16]=base[16]=0;
    done=p[32]=='1';priority=p[33]-'0';
    due=0;
    for(unsigned i=34;i<rowHeader;++i){
      if(p[i]<'0' || p[i]>'9')return false;
      due=10*due+(p[i]-'0');
    }
    memcpy(title,p+rowHeader,n-rowHeader);title[n-rowHeader]=0;
    return valid();
  }
  int write(char *p,size_t n) const {
    return snprintf(p,n,"%s%s%u%u%08lu%s",id,base,unsigned(done),unsigned(priority),(unsigned long)due,title);
  }
};
struct List {
  char source[17]="0000000000000000";
  unsigned count=0;
  Task rows[limit];
  int find(const char *id) const {
    for(unsigned i=0;i<count;++i)if(!strcmp(id,rows[i].id))return int(i);
    return -1;
  }
  bool valid() const {
    if(!digest(source) || count>limit)return false;
    for(unsigned i=0;i<count;++i){
      const auto &r=rows[i];
      if(!r.valid() || (r.linked() && !strcmp(source,zero)) || find(r.id)!=int(i))return false;
    }
    return true;
  }
  bool parse(const uint8_t *raw,size_t n){
    if(n<header || n>maxBytes || memcmp(raw,"MTS1",4) || raw[20]!='\n' || memchr(raw,0,n))return false;
    const auto p=reinterpret_cast<const char *>(raw);
    memcpy(source,p+4,16);source[16]=0;count=0;
    for(size_t pos=header;pos<n;){
      const char *end=static_cast<const char *>(memchr(p+pos,'\n',n-pos));
      if(!end || count>=limit || !rows[count].parse(p+pos,end-(p+pos)))return false;
      ++count;pos=end-p+1;
    }
    return valid();
  }
  unsigned pack(uint8_t *raw) const {
    if(!valid())return 0;
    memcpy(raw,"MTS1",4);memcpy(raw+4,source,16);raw[20]='\n';
    unsigned pos=header;
    for(unsigned i=0;i<count;++i){
      const int n=rows[i].write(reinterpret_cast<char *>(raw+pos),maxBytes-pos);
      if(n<=0 || unsigned(n)>rowBytes)return 0;
      pos+=unsigned(n);raw[pos++]='\n';
    }
    return pos;
  }
  bool remove(unsigned i){
    if(i>=count)return false;
    for(;i+1<count;++i)rows[i]=rows[i+1];
    rows[--count]=Task{};
    return true;
  }
  unsigned pending() const {
    unsigned n=0;
    for(unsigned i=0;i<count;++i)n+=!rows[i].done;
    return n;
  }
  // Stable ordering within a day. An unset due date comes after dated work.
  unsigned ordered(uint8_t (&indices)[limit],bool done) const {
    unsigned n=0;
    for(unsigned i=0;i<count;++i){
      const auto &item=rows[i];
      if(item.done!=done)continue;
      unsigned j=n++;
      while(j){
        const auto &prev=rows[indices[j-1]];
        const unsigned a=item.due?item.due:UINT32_MAX,b=prev.due?prev.due:UINT32_MAX;
        if(a>b || (a==b && (item.priority?item.priority:10)>=(prev.priority?prev.priority:10)))break;
        indices[j]=indices[j-1];--j;
      }
      indices[j]=uint8_t(i);
    }
    return n;
  }
};
}
