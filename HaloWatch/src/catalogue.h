#pragma once
#include "catalogue_index.h"
#include "studio.h"
#include "device.h"
#include <Arduino.h>

namespace Mica::Catalogue {
struct Sources {
  Source saved[maxSources];
  uint8_t count;
  int find(const char *url)const{
    if(!strcmp(builtin.url,url))return -2;
    for(unsigned i=0;i<count;++i)if(!strcmp(saved[i].url,url))return int(i);
    return -1;
  }
  const char *change(const Source &entry,bool erase){
    const int slot=find(entry.url);
    if(erase){
      if(slot<0)return "!stale";
      for(unsigned j=unsigned(slot)+1;j<count;++j)saved[j-1]=saved[j];
      saved[--count]={};return nullptr;
    }
    if(slot!=-1)return "!repoexists";
    if(count==maxSources)return "!repofull";
    saved[count++]=entry;
    return nullptr;
  }
};
enum class Phase:uint8_t {
  Idle,Fetching,Ready,Downloading,Prepared,Review,Done,Adding,Removing,Saving,Cancelled,
  Busy,Wifi,Clock,Unreachable,Invalid,Changed,Storage,Space,Full,Duplicate,Old,Active,Demo
};
struct View {
  Phase phase=Phase::Idle;
  uint8_t percent=0;
};
// Both the hardware and the simulator use the same local transaction. Only
// Studio can select, replace or delete an object after physical confirmation.
inline Phase problem(const char *s){
  if(!s || *s=='+')return Phase::Done;
  if(!strcmp(s,"!declined")||!strcmp(s,"!timeout"))return Phase::Cancelled;
  if(!strcmp(s,"!busy"))return Phase::Busy;
  if(!strcmp(s,"!storage")||!strcmp(s,"!ram"))return Phase::Storage;
  if(!strcmp(s,"!stale")||!strcmp(s,"!crc"))return Phase::Changed;
  if(!strcmp(s,"!space"))return Phase::Space;
  if(!strcmp(s,"!faces")||!strcmp(s,"!slots")||!strcmp(s,"!repofull"))return Phase::Full;
  if(!strcmp(s,"!same")||!strcmp(s,"!repoexists"))return Phase::Duplicate;
  if(!strcmp(s,"!version"))return Phase::Old;
  if(!strcmp(s,"!active"))return Phase::Active;
  return Phase::Invalid;
}
struct Review {
  uint32_t token=0,stamp=0;
  uint32_t start(){
    if(!++token)++token;
    stamp=millis();
    return token;
  }
  Phase manage(unsigned slot,uint32_t crc,bool select){
    if(slot>=Studio::storageSlots || slot==Studio::menuSlot || (select&&!Studio::isFace(slot)))return Phase::Invalid;
    char frame[20];
    snprintf(frame,sizeof(frame),"@%c%08lx%x%08lx",select?'S':'-',(unsigned long)start(),slot,(unsigned long)crc);
    return Studio::input(Studio::Link::Catalogue,frame,19)?Phase::Review:Phase::Busy;
  }
  Phase poll()const{
    if(locked || closing || otaPending || millis()-stamp>60000){
      Studio::cancel(Studio::Link::Catalogue);
      return Phase::Cancelled;
    }
    char reply[Studio::replySize];
    if(Studio::response(Studio::Link::Catalogue,reply)){
      char prefix[10];
      snprintf(prefix,sizeof(prefix),"@%08lx",(unsigned long)token);
      if(strncmp(reply,prefix,9))return Phase::Changed;
      if(reply[9]!='?')return problem(reply+9);
    }
    return Phase::Review;
  }
};
#ifdef ARDUINO_ARCH_ESP32
View view();
bool running();
unsigned sourceCount();
bool readSource(unsigned n,Source &out);
const char *registerSource(const Source &entry,bool commit);
void removeSource(const Source &entry);
void request(const Source &entry,bool add,const Item *item=nullptr,unsigned petSlot=Studio::petSlot);
bool copyIndex(Index &out);
void manage(unsigned slot,uint32_t crc,bool select);
void cancel();
void poll();
#else
// The simulator never connects to a repository or a physical watch.
inline Sources simulated{};
inline Review review{};
inline View simulatedView{};
inline View view(){return simulatedView;}
inline bool running(){return view().phase==Phase::Review;}
inline unsigned sourceCount(){return simulated.count+1;}
inline bool readSource(unsigned n,Source &out){
  if(n>simulated.count)return false;
  out=n?simulated.saved[n-1]:builtin;
  return true;
}
inline const char *registerSource(const Source &entry,bool commit){
  auto copy=simulated;
  const char *result=copy.change(entry,false);
  if(!result && commit)simulated=copy;
  return result;
}
inline void removeSource(const Source &s){simulatedView={problem(simulated.change(s,true))};}
inline void request(const Source &,bool,const Item * =nullptr,unsigned=Studio::petSlot){simulatedView={Phase::Demo};}
inline bool copyIndex(Index &){return false;}
inline void manage(unsigned slot,uint32_t crc,bool select){simulatedView={review.manage(slot,crc,select)};}
inline void cancel(){Studio::cancel(Studio::Link::Catalogue);simulatedView={};}
inline void poll(){if(running())simulatedView={review.poll()};}
#endif
} // namespace Mica::Catalogue
