#pragma once
#include "model.h"

// An occurrence is all the watch needs. Credentials, source URLs, identifiers,
// attendees, descriptions and recurrence rules remain with the companion.
namespace Mica::Diary {
constexpr unsigned limit=96;
struct Event {
  uint32_t start=0,end=0;
  char title[60]{},place[72]{};
  uint8_t flags=0; // bit zero means all day, remaining bits select a colour
  bool whole() const{return flags&1;}
};
struct Info {
  uint32_t from=0,to=0,revision=0;
  unsigned count=0;
  bool partial=false;
};
struct Book {
  Info span;
  Event events[limit];
  uint32_t at=0,nextChange=0;
  uint8_t lead=0;
  void wipe(){
    for(unsigned i=0;i<span.count;++i)events[i]={};
    span={};at=nextChange=lead=0;
  }
};
static_assert(sizeof(Book)<14000);
// Only used by the feed owner under its lock. Swap the staging buffer in
// constant time and erase the old contents outside of the critical section.
struct Store {
  Book *book=nullptr;
  uint32_t revision=1;
  void publish(Book **batch){
    ++revision;
    if(!batch){if(book)book->wipe();return;}
    auto *old=book;book=*batch;*batch=old;
  }
  Info info(unsigned fallback) const {
    Info value=book?book->span:Info{};
    if(!value.from)value.count=fallback;
    value.revision=revision;
    return value;
  }
};
Info info();
Event read(unsigned index,uint32_t revision);

// Civil dates have a fixed number of days independent of local DST changes.
// Day numbers are counted from 1 Jan 1970. Monday is column zero.
constexpr int daysIn(int year,int month){
  return month==2?28+int(year%4==0 && (year%100!=0 || year%400==0)):
         month==4 || month==6 || month==9 || month==11?30:31;
}
constexpr int yearStart(int year){
  const int n=year-1;
  return 365*(year-1970)+n/4-n/100+n/400-477;
}
constexpr int number(int year,int month,int day){
  int value=yearStart(year)+day-1;
  for(int m=1;m<month;++m)value+=daysIn(year,m);
  return value;
}
constexpr int weekday(int d){return (d+3)%7;}
constexpr int least=number(2024,1,1),most=number(2099,12,31);
struct Date {
  int year,month,day;
  explicit Date(int d):year(1970+d/365),month(1),day(0){
    while(d<yearStart(year))--year;
    d-=yearStart(year);
    while(month<12 && d>=daysIn(year,month)){d-=daysIn(year,month);++month;}
    day=d+1;
  }
  int shift(int delta) const {
    int m=month+delta,y=year;
    if(m>12){m-=12;++y;}else if(m<1){m+=12;--y;}
    const int last=daysIn(y,m);
    return number(y,m,day<last?day:last);
  }
  int first() const {return number(year,month,1);}
};
inline int localDay(time_t stamp){
  tm t{};
  if(!localtime_r(&stamp,&t))return 0;
  return yearStart(t.tm_year+1900)+t.tm_yday;
}
static_assert(number(1970,1,1)==0 && weekday(least)==0 && number(2024,3,1)-number(2024,2,28)==2);
}
